// SNKGD_SL.BIN (the decrypted image the PS3 app plays) from the user's own MAME set: the GD-ROM's CHD
// (gdl-0007a.chd) and the board's PIC (317-5078-com.pic, alone or inside the set's zip).
// The same steps as tools/make_image.py, in plain JavaScript with no libraries: read the CHD (v5, hunks
// compressed with LZMA or deflate), take SNKGD_SL.BIN out of the data track's ISO9660, decrypt it with
// DES and the PIC's key, and check the SHA-1. Runs in a browser (a worker) or in Node; nothing leaves the machine.

export const OUT_NAME = "SNKGD_SL.BIN";
export const IMAGE_SIZE = 159383552;
export const SHA1_DECRYPTED = "27186663ebae9e8c7206327ba012296b63c29568";
export const SHA1_DISC = "0c2b935ae3cfb6c85410a209fec4eab497066d84";            // SNKGD_SL.BIN as the disc has it (encrypted)
export const SHA1_US_DECRYPTED = "1258fc29838da2b7d1202474df2e71be9615350f";     // GDL-0008 (the US disc): not this one
export const SHA1_US_DISC = "ce1af4eaf9add2cacfc9a0c728263d9e9c12c631";
export const CHD_SHA1 = "2c7969edc7ce9af1101d4803b47b321dc05503e8";             // gdl-0007a.chd's own (header) SHA-1
export const CHD_US_SHA1 = "a45c7df4ca6692ff0d1a34f8269e17760fbd3a04";          // gdl-0008.chd
export const PIC_NAME = "317-5078-com.pic";
export const PIC_SHA1 = "0882d0e12ca4fb81dda2268cd12724a10278c220";

// A problem the page explains to the user: code is a key of the page's messages, arg goes into the text.
export class BuildError extends Error {
    constructor(code, arg) { super(code + (arg !== undefined ? ": " + arg : "")); this.code = code; this.arg = arg; }
}

// ---------------------------------------------------------------- SHA-1
export class Sha1 {
    constructor() {
        this.h = new Uint32Array([0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476, 0xc3d2e1f0]);
        this.w = new Uint32Array(80); this.buf = new Uint8Array(64); this.n = 0; this.len = 0;
    }
    block(b, o) {
        const w = this.w;
        for (let i = 0; i < 16; i++) w[i] = (b[o + 4 * i] << 24) | (b[o + 4 * i + 1] << 16) | (b[o + 4 * i + 2] << 8) | b[o + 4 * i + 3];
        for (let i = 16; i < 80; i++) { const x = w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16]; w[i] = (x << 1) | (x >>> 31); }
        let [a, bb, c, d, e] = this.h;
        for (let i = 0; i < 80; i++) {
            let f, k;
            if (i < 20) { f = (bb & c) | (~bb & d); k = 0x5a827999; }
            else if (i < 40) { f = bb ^ c ^ d; k = 0x6ed9eba1; }
            else if (i < 60) { f = (bb & c) | (bb & d) | (c & d); k = 0x8f1bbcdc; }
            else { f = bb ^ c ^ d; k = 0xca62c1d6; }
            const t = (((a << 5) | (a >>> 27)) + f + e + k + w[i]) | 0;
            e = d; d = c; c = (bb << 30) | (bb >>> 2); bb = a; a = t;
        }
        const h = this.h; h[0] += a; h[1] += bb; h[2] += c; h[3] += d; h[4] += e;
    }
    update(data) {
        let i = 0; const n = data.length; this.len += n;
        if (this.n) { while (i < n && this.n < 64) this.buf[this.n++] = data[i++]; if (this.n === 64) { this.block(this.buf, 0); this.n = 0; } }
        for (; i + 64 <= n; i += 64) this.block(data, i);
        while (i < n) this.buf[this.n++] = data[i++];
        return this;
    }
    hex() {
        const bits = this.len * 8, pad = new Uint8Array(((this.n < 56 ? 56 : 120) - this.n) + 8);
        pad[0] = 0x80;
        const hi = Math.floor(bits / 4294967296), lo = bits >>> 0, e = pad.length;
        pad[e - 8] = hi >>> 24; pad[e - 7] = hi >>> 16; pad[e - 6] = hi >>> 8; pad[e - 5] = hi;
        pad[e - 4] = lo >>> 24; pad[e - 3] = lo >>> 16; pad[e - 2] = lo >>> 8; pad[e - 1] = lo;
        this.update(pad);
        return Array.from(this.h, (x) => x.toString(16).padStart(8, "0")).join("");
    }
}
export const sha1 = (data) => new Sha1().update(data).hex();

// ---------------------------------------------------------------- DES (decrypt, ECB)
const IP = [58, 50, 42, 34, 26, 18, 10, 2, 60, 52, 44, 36, 28, 20, 12, 4, 62, 54, 46, 38, 30, 22, 14, 6, 64, 56, 48, 40, 32, 24, 16, 8,
    57, 49, 41, 33, 25, 17, 9, 1, 59, 51, 43, 35, 27, 19, 11, 3, 61, 53, 45, 37, 29, 21, 13, 5, 63, 55, 47, 39, 31, 23, 15, 7];
const PC1 = [57, 49, 41, 33, 25, 17, 9, 1, 58, 50, 42, 34, 26, 18, 10, 2, 59, 51, 43, 35, 27, 19, 11, 3, 60, 52, 44, 36,
    63, 55, 47, 39, 31, 23, 15, 7, 62, 54, 46, 38, 30, 22, 14, 6, 61, 53, 45, 37, 29, 21, 13, 5, 28, 20, 12, 4];
const PC2 = [14, 17, 11, 24, 1, 5, 3, 28, 15, 6, 21, 10, 23, 19, 12, 4, 26, 8, 16, 7, 27, 20, 13, 2,
    41, 52, 31, 37, 47, 55, 30, 40, 51, 45, 33, 48, 44, 49, 39, 56, 34, 53, 46, 42, 50, 36, 29, 32];
const SHIFTS = [1, 1, 2, 2, 2, 2, 2, 2, 1, 2, 2, 2, 2, 2, 2, 1];
const P = [16, 7, 20, 21, 29, 12, 28, 17, 1, 15, 23, 26, 5, 18, 31, 10, 2, 8, 24, 14, 32, 27, 3, 9, 19, 13, 30, 6, 22, 11, 4, 25];
const S = [
    [14, 4, 13, 1, 2, 15, 11, 8, 3, 10, 6, 12, 5, 9, 0, 7, 0, 15, 7, 4, 14, 2, 13, 1, 10, 6, 12, 11, 9, 5, 3, 8,
        4, 1, 14, 8, 13, 6, 2, 11, 15, 12, 9, 7, 3, 10, 5, 0, 15, 12, 8, 2, 4, 9, 1, 7, 5, 11, 3, 14, 10, 0, 6, 13],
    [15, 1, 8, 14, 6, 11, 3, 4, 9, 7, 2, 13, 12, 0, 5, 10, 3, 13, 4, 7, 15, 2, 8, 14, 12, 0, 1, 10, 6, 9, 11, 5,
        0, 14, 7, 11, 10, 4, 13, 1, 5, 8, 12, 6, 9, 3, 2, 15, 13, 8, 10, 1, 3, 15, 4, 2, 11, 6, 7, 12, 0, 5, 14, 9],
    [10, 0, 9, 14, 6, 3, 15, 5, 1, 13, 12, 7, 11, 4, 2, 8, 13, 7, 0, 9, 3, 4, 6, 10, 2, 8, 5, 14, 12, 11, 15, 1,
        13, 6, 4, 9, 8, 15, 3, 0, 11, 1, 2, 12, 5, 10, 14, 7, 1, 10, 13, 0, 6, 9, 8, 7, 4, 15, 14, 3, 11, 5, 2, 12],
    [7, 13, 14, 3, 0, 6, 9, 10, 1, 2, 8, 5, 11, 12, 4, 15, 13, 8, 11, 5, 6, 15, 0, 3, 4, 7, 2, 12, 1, 10, 14, 9,
        10, 6, 9, 0, 12, 11, 7, 13, 15, 1, 3, 14, 5, 2, 8, 4, 3, 15, 0, 6, 10, 1, 13, 8, 9, 4, 5, 11, 12, 7, 2, 14],
    [2, 12, 4, 1, 7, 10, 11, 6, 8, 5, 3, 15, 13, 0, 14, 9, 14, 11, 2, 12, 4, 7, 13, 1, 5, 0, 15, 10, 3, 9, 8, 6,
        4, 2, 1, 11, 10, 13, 7, 8, 15, 9, 12, 5, 6, 3, 0, 14, 11, 8, 12, 7, 1, 14, 2, 13, 6, 15, 0, 9, 10, 4, 5, 3],
    [12, 1, 10, 15, 9, 2, 6, 8, 0, 13, 3, 4, 14, 7, 5, 11, 10, 15, 4, 2, 7, 12, 9, 5, 6, 1, 13, 14, 0, 11, 3, 8,
        9, 14, 15, 5, 2, 8, 12, 3, 7, 0, 4, 10, 1, 13, 11, 6, 4, 3, 2, 12, 9, 5, 15, 10, 11, 14, 1, 7, 6, 0, 8, 13],
    [4, 11, 2, 14, 15, 0, 8, 13, 3, 12, 9, 7, 5, 10, 6, 1, 13, 0, 11, 7, 4, 9, 1, 10, 14, 3, 5, 12, 2, 15, 8, 6,
        1, 4, 11, 13, 12, 3, 7, 14, 10, 15, 6, 8, 0, 5, 9, 2, 6, 11, 13, 8, 1, 4, 10, 7, 9, 5, 0, 15, 14, 2, 3, 12],
    [13, 2, 8, 4, 6, 15, 11, 1, 10, 9, 3, 14, 5, 0, 12, 7, 1, 15, 13, 8, 10, 3, 7, 4, 12, 5, 6, 11, 0, 14, 9, 2,
        7, 11, 4, 1, 9, 12, 14, 2, 0, 6, 10, 13, 15, 3, 5, 8, 2, 1, 14, 7, 4, 10, 8, 13, 15, 12, 9, 0, 3, 5, 6, 11],
];

// Tables built from the standard's: a permutation of 64 bits (byte by byte), and each S-box with P after it.
function permTables(perm) {   // perm[i] = the input bit (1-based, MSB first) that goes to output bit i+1
    const t = new Int32Array(8 * 256 * 2);
    for (let byte = 0; byte < 8; byte++)
        for (let v = 0; v < 256; v++) {
            let hi = 0, lo = 0;
            for (let o = 0; o < 64; o++) {
                const src = perm[o] - 1;
                if ((src >> 3) !== byte || !((v >> (7 - (src & 7))) & 1)) continue;
                if (o < 32) hi |= 1 << (31 - o); else lo |= 1 << (63 - o);
            }
            t[(byte * 256 + v) * 2] = hi; t[(byte * 256 + v) * 2 + 1] = lo;
        }
    return t;
}
const FP = new Array(64);
IP.forEach((src, o) => { FP[src - 1] = o + 1; });
const IPT = permTables(IP), FPT = permTables(FP);
const SP = Array.from({ length: 8 }, (_, i) => {
    const t = new Int32Array(64);
    for (let x = 0; x < 64; x++) {
        const s = S[i][(((x >> 4) & 2) | (x & 1)) * 16 + ((x >> 1) & 15)];
        const pre = s << (28 - 4 * i);           // the 4 bits at S-box i's place, MSB first
        let out = 0;
        for (let o = 0; o < 32; o++) if ((pre >>> (32 - P[o])) & 1) out |= 1 << (31 - o);
        t[x] = out;
    }
    return t;
});

// The 16 round keys, each as its 8 six-bit pieces (one per S-box).
function roundKeys(key) {
    const bit = (n) => (key[(n - 1) >> 3] >> (7 - ((n - 1) & 7))) & 1;
    let c = PC1.slice(0, 28).map(bit), d = PC1.slice(28).map(bit);
    const keys = new Int32Array(16 * 8);
    for (let r = 0; r < 16; r++) {
        for (let s = 0; s < SHIFTS[r]; s++) { c.push(c.shift()); d.push(d.shift()); }
        const cd = c.concat(d), k = PC2.map((n) => cd[n - 1]);
        for (let i = 0; i < 8; i++) keys[r * 8 + i] = k.slice(6 * i, 6 * i + 6).reduce((a, b) => (a << 1) | b, 0);
    }
    return keys;
}

// Decrypts buf in place, 8-byte block by block (ECB). reversed: each block's bytes are taken, and put back, in
// reverse order (the Naomi's DES: MAME's naomigd reverses the whole buffer around the cipher).
export function desDecrypt(key, buf, reversed, onProgress) {
    const K = roundKeys(key), n = buf.length & ~7;
    const s0 = SP[0], s1 = SP[1], s2 = SP[2], s3 = SP[3], s4 = SP[4], s5 = SP[5], s6 = SP[6], s7 = SP[7];
    const step = 1 << 20;
    for (let base = 0; base < n; base += step) {
        const end = Math.min(n, base + step);
        for (let o = base; o < end; o += 8) {
            let l = 0, r = 0;
            for (let j = 0; j < 8; j++) {
                const v = buf[reversed ? o + 7 - j : o + j], t = (j * 256 + v) * 2;
                l |= IPT[t]; r |= IPT[t + 1];
            }
            for (let round = 15; round >= 0; round--) {
                const k = round * 8;
                const f = s0[(((r >>> 27) | (r << 5)) & 63) ^ K[k]] ^ s1[((r >>> 23) & 63) ^ K[k + 1]] ^ s2[((r >>> 19) & 63) ^ K[k + 2]] ^
                    s3[((r >>> 15) & 63) ^ K[k + 3]] ^ s4[((r >>> 11) & 63) ^ K[k + 4]] ^ s5[((r >>> 7) & 63) ^ K[k + 5]] ^
                    s6[((r >>> 3) & 63) ^ K[k + 6]] ^ s7[(((r << 1) | (r >>> 31)) & 63) ^ K[k + 7]];
                const t = l ^ f; l = r; r = t;
            }
            // after the 16th round the halves are not swapped: the output is R16 L16
            let hi = 0, lo = 0;
            const b = [r >>> 24, (r >>> 16) & 255, (r >>> 8) & 255, r & 255, l >>> 24, (l >>> 16) & 255, (l >>> 8) & 255, l & 255];
            for (let j = 0; j < 8; j++) { const t = (j * 256 + b[j]) * 2; hi |= FPT[t]; lo |= FPT[t + 1]; }
            const out = [hi >>> 24, (hi >>> 16) & 255, (hi >>> 8) & 255, hi & 255, lo >>> 24, (lo >>> 16) & 255, (lo >>> 8) & 255, lo & 255];
            for (let j = 0; j < 8; j++) buf[reversed ? o + 7 - j : o + j] = out[j];
        }
        if (onProgress) onProgress(end / n);
    }
}

// The PIC's DES key: 7 bytes at even addresses from 0x780, and one at 0x7A0, in reverse order.
export function picKey(pic) {
    const k = [];
    for (let i = 0; i < 7; i++) k.push(pic[0x780 + 2 * i]);
    k.push(pic[0x7a0]);
    return Uint8Array.from(k.reverse());
}

// ---------------------------------------------------------------- LZMA (raw LZMA1, lc=3 lp=0 pb=2: CHD's cdlz)
const LC = 3, PB_MASK = 3;
class Lzma {
    constructor() {
        this.lit = new Uint16Array(0x300 << LC);
        this.isMatch = new Uint16Array(192); this.isRep = new Uint16Array(12); this.isRepG0 = new Uint16Array(12);
        this.isRepG1 = new Uint16Array(12); this.isRepG2 = new Uint16Array(12); this.isRep0Long = new Uint16Array(192);
        this.posSlot = new Uint16Array(4 << 6); this.posDec = new Uint16Array(115); this.align = new Uint16Array(16);
        this.len = new Uint16Array(2 + 16 * 8 + 16 * 8 + 256); this.repLen = new Uint16Array(this.len.length);
    }
    reset() {
        for (const a of [this.lit, this.isMatch, this.isRep, this.isRepG0, this.isRepG1, this.isRepG2, this.isRep0Long,
            this.posSlot, this.posDec, this.align, this.len, this.repLen]) a.fill(1024);
    }
    bit(p, i) {
        const v = p[i], bound = (this.range >>> 11) * v;
        let b;
        if (this.code < bound) { p[i] = v + ((2048 - v) >>> 5); this.range = bound; b = 0; }
        else { p[i] = v - (v >>> 5); this.code -= bound; this.range -= bound; b = 1; }
        if (this.range < 0x1000000) { this.range = this.range * 256; this.code = this.code * 256 + this.src[this.sp++]; }
        return b;
    }
    tree(p, base, bits) { let m = 1; for (let i = 0; i < bits; i++) m = (m << 1) | this.bit(p, base + m); return m - (1 << bits); }
    reverse(p, base, bits) { let m = 1, s = 0; for (let i = 0; i < bits; i++) { const b = this.bit(p, base + m); m = (m << 1) | b; s |= b << i; } return s; }
    direct(bits) {
        let res = 0;
        for (let i = 0; i < bits; i++) {
            this.range = this.range >>> 1;
            let b = 0;
            if (this.code >= this.range) { this.code -= this.range; b = 1; }
            if (this.range < 0x1000000) { this.range = this.range * 256; this.code = this.code * 256 + this.src[this.sp++]; }
            res = (res << 1) | b;
        }
        return res >>> 0;
    }
    lenDecode(p, posState) {   // choice, choice2, low[16][8], mid[16][8], high[256]
        if (!this.bit(p, 0)) return this.tree(p, 2 + posState * 8, 3);
        if (!this.bit(p, 1)) return 8 + this.tree(p, 2 + 128 + posState * 8, 3);
        return 16 + this.tree(p, 2 + 256, 8);
    }
    decode(src, sp, out) {
        this.reset();
        this.src = src; this.sp = sp + 1;          // the range coder's first byte is always 0
        this.code = 0; this.range = 0xffffffff;
        for (let i = 0; i < 4; i++) this.code = this.code * 256 + src[this.sp++];
        let state = 0, rep0 = 0, rep1 = 0, rep2 = 0, rep3 = 0, pos = 0;
        const size = out.length;
        while (pos < size) {
            const posState = pos & PB_MASK;
            if (!this.bit(this.isMatch, (state << 4) + posState)) {
                const prev = pos ? out[pos - 1] : 0, base = 0x300 * (prev >> (8 - LC));
                let sym = 1;
                if (state >= 7) {
                    let match = out[pos - rep0 - 1];
                    do {
                        const mb = (match >> 7) & 1; match <<= 1;
                        const b = this.bit(this.lit, base + ((1 + mb) << 8) + sym);
                        sym = (sym << 1) | b;
                        if (mb !== b) break;
                    } while (sym < 0x100);
                }
                while (sym < 0x100) sym = (sym << 1) | this.bit(this.lit, base + sym);
                out[pos++] = sym - 0x100;
                state = state < 4 ? 0 : state < 10 ? state - 3 : state - 6;
                continue;
            }
            let len;
            if (this.bit(this.isRep, state)) {
                if (!pos) throw new BuildError("chd_bad", "lzma");
                if (!this.bit(this.isRepG0, state)) {
                    if (!this.bit(this.isRep0Long, (state << 4) + posState)) {
                        state = state < 7 ? 9 : 11;
                        out[pos] = out[pos - rep0 - 1]; pos++;
                        continue;
                    }
                } else {
                    let dist;
                    if (!this.bit(this.isRepG1, state)) dist = rep1;
                    else {
                        if (!this.bit(this.isRepG2, state)) dist = rep2; else { dist = rep3; rep3 = rep2; }
                        rep2 = rep1;
                    }
                    rep1 = rep0; rep0 = dist;
                }
                len = this.lenDecode(this.repLen, posState);
                state = state < 7 ? 8 : 11;
            } else {
                rep3 = rep2; rep2 = rep1; rep1 = rep0;
                len = this.lenDecode(this.len, posState);
                state = state < 7 ? 7 : 10;
                const lenState = len < 3 ? len : 3, slot = this.tree(this.posSlot, lenState << 6, 6);
                if (slot < 4) rep0 = slot;
                else {
                    const nd = (slot >> 1) - 1;
                    let dist = (2 | (slot & 1)) << nd;
                    if (slot < 14) dist += this.reverse(this.posDec, dist - slot, nd);
                    else { dist += this.direct(nd - 4) * 16; dist += this.reverse(this.align, 0, 4); }
                    rep0 = dist >>> 0;
                }
                if (rep0 === 0xffffffff) break;      // end marker
                if (rep0 >= pos) throw new BuildError("chd_bad", "lzma distance");
            }
            len += 2;
            for (let from = pos - rep0 - 1; len > 0 && pos < size; len--) out[pos++] = out[from++];
        }
        return out;
    }
}

// ---------------------------------------------------------------- deflate (the browser's, or Node's: both have DecompressionStream)
export async function inflateRaw(data) {
    const stream = new Blob([data]).stream().pipeThrough(new DecompressionStream("deflate-raw"));
    return new Uint8Array(await new Response(stream).arrayBuffer());
}

// ---------------------------------------------------------------- a file read in big pieces
// src: { size, read(offset, length) -> Promise<Uint8Array> } (a browser File or a Node file, see fileSource)
export function fileSource(file) {
    return { size: file.size, name: file.name, read: async (o, n) => new Uint8Array(await file.slice(o, o + n).arrayBuffer()) };
}
class Window {
    constructor(src, size = 16 << 20) { this.src = src; this.size = size; this.at = 0; this.buf = new Uint8Array(0); }
    async read(o, n) {
        if (o < this.at || o + n > this.at + this.buf.length) {
            this.at = o;
            this.buf = await this.src.read(o, Math.max(n, Math.min(this.size, this.src.size - o)));
        }
        return this.buf.subarray(o - this.at, o - this.at + n);
    }
}

// ---------------------------------------------------------------- CHD v5 (CD/GD-ROM)
const FRAME = 2448, SECTOR = 2352;
const u32be = (b, o) => ((b[o] << 24) | (b[o + 1] << 16) | (b[o + 2] << 8) | b[o + 3]) >>> 0;
const u64be = (b, o) => u32be(b, o) * 4294967296 + u32be(b, o + 4);
const hex = (b) => Array.from(b, (x) => x.toString(16).padStart(2, "0")).join("");

class Bits {
    constructor(b) { this.b = b; this.pos = 0; }
    read(k) {
        let v = 0;
        for (let i = 0; i < k; i++, this.pos++) v = v * 2 + ((this.b[this.pos >> 3] >> (7 - (this.pos & 7))) & 1);
        return v;
    }
}
function huffman(bits, count = 16) {
    const lens = [];
    while (lens.length < count) {
        let v = bits.read(4);
        if (v !== 1) lens.push(v);
        else if ((v = bits.read(4)) === 1) lens.push(1);
        else { const n = bits.read(4) + 3; for (let i = 0; i < n; i++) lens.push(v); }
    }
    const histo = new Array(33).fill(0);
    for (const n of lens.slice(0, count)) histo[n]++;
    let cur = 0;
    for (let n = 32; n > 0; n--) { const h = histo[n]; histo[n] = cur; cur = (cur + h) >> 1; }
    const table = new Map();
    lens.slice(0, count).forEach((n, sym) => { if (n) { table.set(n * 4294967296 + histo[n], sym); histo[n]++; } });
    return table;
}
function decodeHuff(bits, table) {
    let code = 0;
    for (let n = 1; n <= 32; n++) {
        code = code * 2 + bits.read(1);
        const s = table.get(n * 4294967296 + code);
        if (s !== undefined) return s;
    }
    throw new BuildError("chd_bad", "huffman");
}

export class CHD {
    static async open(src) {
        const c = new CHD();
        c.src = src; c.win = new Window(src);
        const h = await src.read(0, 124);
        const magic = String.fromCharCode(...h.subarray(0, 8));
        if (magic !== "MComprHD") throw new BuildError("not_chd");
        if (u32be(h, 12) !== 5) throw new BuildError("chd_version", u32be(h, 12));
        c.codecs = [0, 1, 2, 3].map((i) => String.fromCharCode(...h.subarray(16 + 4 * i, 20 + 4 * i)));
        c.logical = u64be(h, 32); const mapoff = u64be(h, 40); c.metaoff = u64be(h, 48);
        c.hunkbytes = u32be(h, 56);
        c.sha1 = hex(h.subarray(84, 104));
        c.count = Math.ceil(c.logical / c.hunkbytes);
        c.frames = c.hunkbytes / FRAME;
        await c.readMap(mapoff);
        c.lzma = new Lzma();
        return c;
    }
    async readMap(off) {
        const raw = await this.src.read(off, 16);
        const size = u32be(raw, 0), first = u32be(raw, 4) * 65536 + ((raw[8] << 8) | raw[9]);
        const lenbits = raw[12], selfbits = raw[13];
        const bits = new Bits(await this.src.read(off + 16, size));
        const table = huffman(bits), kinds = [];
        let last = 0, rep = 0;
        while (kinds.length < this.count) {
            if (rep) { kinds.push(last); rep--; continue; }
            const v = decodeHuff(bits, table);
            if (v === 7) { kinds.push(last); rep = 2 + decodeHuff(bits, table); }
            else if (v === 8) { kinds.push(last); rep = 2 + 16 + (decodeHuff(bits, table) << 4) + decodeHuff(bits, table); }
            else kinds.push(last = v);
        }
        this.map = [];
        let cur = first, lastSelf = 0;
        for (const kind of kinds) {
            if (kind <= 4) {
                const n = kind < 4 ? bits.read(lenbits) : this.hunkbytes;
                this.map.push([kind, cur, n]); cur += n;
                bits.read(16);   // CRC
            } else if (kind === 5 || kind === 9 || kind === 10) {
                lastSelf = kind === 5 ? bits.read(selfbits) : lastSelf + (kind === 10 ? 1 : 0);
                this.map.push([5, lastSelf, 0]);
            } else throw new BuildError("chd_parent");
        }
    }
    async tracks() {
        const out = [];
        let at = 0, off = this.metaoff;
        while (off) {
            const hdr = await this.src.read(off, 16);
            const len = (hdr[5] << 16) | (hdr[6] << 8) | hdr[7];
            const tag = String.fromCharCode(...hdr.subarray(0, 4));
            const next = u64be(hdr, 8);
            if (tag === "CHGD" || tag === "CHT2" || tag === "CHTR") {
                const text = new TextDecoder().decode(await this.src.read(off + 16, len)).replace(/\0+$/, "");
                const m = Object.fromEntries([...text.matchAll(/(\w+):(\S+)/g)].map((x) => [x[1], x[2]]));
                const frames = parseInt(m.FRAMES, 10);
                out.push({ num: parseInt(m.TRACK, 10), type: m.TYPE, first: at, frames });
                at += Math.ceil(frames / 4) * 4;
            }
            off = next;
        }
        return out;
    }
    async hunk(n) {
        const [kind, off, size] = this.map[n];
        if (kind === 5) return this.hunk(off);
        const src = await this.win.read(off, size);
        if (kind === 4) return src;
        const codec = this.codecs[kind];
        if (codec !== "cdlz" && codec !== "cdzl") throw new BuildError("chd_codec", codec);
        const ecc = (this.frames + 7) >> 3, lenbytes = this.hunkbytes < 65536 ? 2 : 3;
        let at = ecc + lenbytes, base = 0;
        for (let i = ecc; i < at; i++) base = base * 256 + src[i];
        const want = this.frames * SECTOR;
        let sectors;
        if (codec === "cdzl") sectors = await inflateRaw(src.subarray(at, at + base));
        else sectors = this.lzma.decode(src.subarray(at, at + base), 0, new Uint8Array(want));
        if (sectors.length < want) throw new BuildError("chd_bad", `hunk ${n} short`);
        return sectors;
    }
    // count MODE1 sectors' 2048 bytes of user data from CHD frame `frame` on, into out at outAt
    async userData(frame, count, out = new Uint8Array(count * 2048), outAt = 0, onProgress) {
        const f = this.frames, h0 = Math.floor(frame / f), h1 = Math.floor((frame + count - 1) / f);
        for (let h = h0; h <= h1; h++) {
            const data = await this.hunk(h);
            for (let i = 0; i < f; i++) {
                const fr = h * f + i;
                if (fr < frame || fr >= frame + count) continue;
                out.set(data.subarray(i * SECTOR + 16, i * SECTOR + 16 + 2048), outAt + (fr - frame) * 2048);
            }
            if (onProgress && (h - h0) % 64 === 0) onProgress((h - h0 + 1) / (h1 - h0 + 1));
        }
        return out;
    }
}

// ---------------------------------------------------------------- the GD-ROM's file system (ISO9660 on track 3)
const HIGH = 45000;    // the high-density area's first LBA
export async function readDiscFile(disc, name, onProgress) {
    const tracks = await disc.tracks();
    const t3 = tracks.find((t) => t.num === 3);
    if (!t3) throw new BuildError("chd_not_gd");
    const sector = (lba, n = 1) => disc.userData(t3.first + lba - HIGH, n);
    const pvd = await sector(HIGH + 16);
    if (String.fromCharCode(...pvd.subarray(1, 6)) !== "CD001") throw new BuildError("chd_not_gd");
    const le32 = (b, o) => (b[o] | (b[o + 1] << 8) | (b[o + 2] << 16) | (b[o + 3] << 24)) >>> 0;
    const dirLba = le32(pvd, 158), dirSize = le32(pvd, 166);
    const dir = await sector(dirLba, Math.ceil(dirSize / 2048));
    let o = 0;
    while (o < dir.length) {
        if (!dir[o]) { o = (Math.floor(o / 2048) + 1) * 2048; continue; }
        const rec = dir.subarray(o, o + dir[o]);
        const fname = String.fromCharCode(...rec.subarray(33, 33 + rec[32])).split(";")[0];
        if (fname === name && !(rec[25] & 2)) {
            const lba = le32(rec, 2), size = le32(rec, 10), n = Math.ceil(size / 2048);
            const out = new Uint8Array(n * 2048);
            await disc.userData(t3.first + lba - HIGH, n, out, 0, onProgress);
            return out.subarray(0, size);
        }
        o += rec.length;
    }
    throw new BuildError("chd_no_file", name);
}

// ---------------------------------------------------------------- the PIC, alone or in a zip
export async function readZipEntry(src, wanted, list) {
    const tailLen = Math.min(src.size, 65536 + 22), tail = await src.read(src.size - tailLen, tailLen);
    let e = -1;
    for (let i = tail.length - 22; i >= 0; i--) if (tail[i] === 0x50 && tail[i + 1] === 0x4b && tail[i + 2] === 5 && tail[i + 3] === 6) { e = i; break; }
    if (e < 0) throw new BuildError("zip_bad");
    const le16 = (b, o) => b[o] | (b[o + 1] << 8), le32 = (b, o) => (b[o] | (b[o + 1] << 8) | (b[o + 2] << 16) | (b[o + 3] << 24)) >>> 0;
    const cdSize = le32(tail, e + 12), cdOff = le32(tail, e + 16);
    const cd = await src.read(cdOff, cdSize);
    for (let o = 0; o + 46 <= cd.length && le32(cd, o) === 0x02014b50;) {
        const method = le16(cd, o + 10), csize = le32(cd, o + 20), nlen = le16(cd, o + 28), xlen = le16(cd, o + 30), clen = le16(cd, o + 32);
        const local = le32(cd, o + 42), name = new TextDecoder().decode(cd.subarray(o + 46, o + 46 + nlen));
        if (list) list.push(name);
        if (name.toLowerCase().split("/").pop() === wanted) {
            const lh = await src.read(local, 30);
            const data = await src.read(local + 30 + le16(lh, 26) + le16(lh, 28), csize);
            if (method === 0) return data;
            if (method === 8) return inflateRaw(data);
            throw new BuildError("zip_method", method);
        }
        o += 46 + nlen + xlen + clen;
    }
    return null;
}

// ---------------------------------------------------------------- what each file the user gave is
// -> { kind: "chd" | "chd_us" | "chd_other" | "pic" | "pic_other" | "zip_pic" | "zip_nopic" | "bin" | "unknown", ... }
export async function identify(src) {
    const head = await src.read(0, Math.min(src.size, 124));
    if (String.fromCharCode(...head.subarray(0, 8)) === "MComprHD") {
        const sha = head.length >= 104 ? hex(head.subarray(84, 104)) : "";
        return { kind: sha === CHD_SHA1 ? "chd" : sha === CHD_US_SHA1 ? "chd_us" : "chd_other", src };
    }
    if (head[0] === 0x50 && head[1] === 0x4b) {
        const names = [], pic = await readZipEntry(src, PIC_NAME, names);
        if (pic) return { kind: "zip_pic", pic, picOk: sha1(pic) === PIC_SHA1, src };
        return { kind: names.some((n) => /\.chd$/i.test(n)) ? "zip_chd" : "zip_nopic", src };
    }
    if (src.size === 16384) {
        const pic = await src.read(0, 16384);
        return { kind: sha1(pic) === PIC_SHA1 ? "pic" : "pic_other", pic, src };
    }
    if (src.size === IMAGE_SIZE) return { kind: "bin", src };
    return { kind: "unknown", src };
}

// ---------------------------------------------------------------- the whole job
// sources: the files the user gave (fileSource each). progress(stage, fraction): stage is "read" | "decrypt" | "check".
// -> { image: Uint8Array (the decrypted SNKGD_SL.BIN), sha1, steps: [codes of what was done] }
export async function build(sources, progress = () => {}) {
    const found = [];
    for (const s of sources) found.push(await identify(s));
    const pick = (...kinds) => found.find((f) => kinds.includes(f.kind));
    let image;
    const chd = pick("chd", "chd_other"), bin = pick("bin"), p = pick("pic", "zip_pic", "pic_other");
    const noPic = () => new BuildError(pick("zip_nopic") ? "zip_nopic" : "no_pic");
    if (chd && !p) throw noPic();     // the CHD's copy is always encrypted: say so before the long read
    if (chd) {
        const disc = await CHD.open(chd.src);
        image = await readDiscFile(disc, OUT_NAME, (f) => progress("read", f));
    } else if (bin) {
        image = await bin.src.read(0, bin.src.size);
        progress("read", 1);
    } else if (pick("chd_us")) throw new BuildError("chd_us");
    else throw new BuildError(pick("zip_chd") ? "zip_chd" : "no_chd");

    progress("check", 0);
    let sha = sha1(image);
    if (sha === SHA1_DECRYPTED) return { image, sha1: sha, already: true };
    if (sha === SHA1_US_DISC || sha === SHA1_US_DECRYPTED) throw new BuildError("chd_us");
    if (sha !== SHA1_DISC) throw new BuildError("disc_unknown", sha);

    if (!p) throw noPic();
    desDecrypt(picKey(p.pic), image, true, (f) => progress("decrypt", f));
    progress("check", 0);
    sha = sha1(image);
    if (sha !== SHA1_DECRYPTED) throw new BuildError(p.kind === "pic_other" || p.picOk === false ? "wrong_pic" : "bad_result", sha);
    progress("check", 1);
    return { image, sha1: sha, already: false };
}
