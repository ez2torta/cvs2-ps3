// Node check of web/rombuild.js: node tools/test_rombuild.mjs FILE... [-o OUT.BIN]  (the CHD and the PIC or the set's zip)
import { openSync, readSync, fstatSync, writeFileSync } from "node:fs";
import { basename } from "node:path";
import { build, desDecrypt } from "../web/rombuild.js";

// DES test vector (FIPS 46 example): key 133457799BBCDFF1, plain 0123456789ABCDEF -> 85E813540F0AB405
const kv = Buffer.from("133457799BBCDFF1", "hex"), cv = new Uint8Array(Buffer.from("85E813540F0AB405", "hex"));
desDecrypt(kv, cv, false);
if (Buffer.from(cv).toString("hex") !== "0123456789abcdef") { console.error("DES test vector FAILED:", Buffer.from(cv).toString("hex")); process.exit(1); }
console.log("DES test vector ok");

const args = process.argv.slice(2), oi = args.indexOf("-o"), out = oi >= 0 ? args.splice(oi, 2)[1] : null;
const src = (p) => { const fd = openSync(p); const size = fstatSync(fd).size;
    return { size, name: basename(p), read: async (o, n) => { n = Math.max(0, Math.min(n, size - o)); const b = new Uint8Array(n); readSync(fd, b, 0, n, o); return b; } }; };
const t0 = Date.now(); let last = "";
const r = await build(args.map(src), (stage, f) => { const s = `${stage} ${Math.floor(f * 10) * 10}%`; if (s !== last) { last = s; console.log(((Date.now() - t0) / 1000).toFixed(1) + "s", s); } });
console.log(`${r.image.length} bytes, SHA-1 ${r.sha1}${r.already ? " (already decrypted)" : ""}, ${((Date.now() - t0) / 1000).toFixed(1)} s`);
if (out) writeFileSync(out, r.image);
