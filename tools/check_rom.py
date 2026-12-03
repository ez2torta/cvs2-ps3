#!/usr/bin/env python3
"""Tells which file you have: the SNKGD_SL.BIN the PS3 needs, or the inputs it is made from.

usage: python3 tools/check_rom.py FILE [FILE...]

Python 3 only, no extra packages (works on Windows, macOS and Linux). For a zip it checks the PIC inside it.
The hashes are the ones in README.md, "Where SNKGD_SL.BIN comes from".
"""
import hashlib
import sys
import zipfile
from pathlib import Path

GOOD = "27186663ebae9e8c7206327ba012296b63c29568"
KNOWN = {
    GOOD: "SNKGD_SL.BIN, GDL-0007A, decrypted: OK, this is the file the PS3 needs",
    "0c2b935ae3cfb6c85410a209fec4eab497066d84":
        "SNKGD_SL.BIN, GDL-0007A, still ENCRYPTED: the PS3 can't play it. Decrypt it with "
        "tools/make_image.py (put it next to 317-5078-com.pic)",
    "1258fc29838da2b7d1202474df2e71be9615350f": "SNKGD_SL.BIN of GDL-0008 (US disc), decrypted: NOT supported, use GDL-0007A",
    "ce1af4eaf9add2cacfc9a0c728263d9e9c12c631": "SNKGD_SL.BIN of GDL-0008 (US disc), encrypted: NOT supported, use GDL-0007A",
    "96b7719b463f27b4b4386c1c802127d77c006b35": "gdl-0007a.chd: OK, the right disc (input of tools/make_image.py)",
    "640bf6ccbcc35664e90f8d3b2be416867c5ceebe": "gdl-0008.chd (US disc): NOT supported, use gdl-0007a.chd",
    "0882d0e12ca4fb81dda2268cd12724a10278c220": "317-5078-com.pic: OK, the PIC with the key (input of tools/make_image.py)",
}
SIZE = 159383552
PIC = "317-5078-com.pic"
PIC_SHA1 = "0882d0e12ca4fb81dda2268cd12724a10278c220"


def sha1(read):
    h = hashlib.sha1()
    for block in iter(lambda: read(1 << 20), b""):
        h.update(block)
    return h.hexdigest()


def check(path):
    path = Path(path)
    if not path.is_file():
        return f"{path}: not found"
    size = path.stat().st_size
    if path.suffix.lower() == ".zip":
        with zipfile.ZipFile(path) as z:
            if PIC not in z.namelist():
                return f"{path}: zip without {PIC}: not the set's zip"
            with z.open(PIC) as f:
                d = sha1(f.read)
            return f"{path}: holds {PIC}, " + ("OK" if d == PIC_SHA1 else f"but its SHA-1 is {d}, not the expected one")
    with open(path, "rb") as f:
        head = f.read(0x50)
        f.seek(0)
        d = sha1(f.read)
    what = KNOWN.get(d)
    if what:
        return f"{path}: {what}"
    lines = [f"{path}: unknown file, {size} bytes, SHA-1 {d}"]
    if path.name.upper() == "SNKGD_SL.BIN" or size == SIZE:
        if size != SIZE:
            lines.append(f"  wrong size: it should be {SIZE} bytes (cut transfer, or FTP in ASCII mode?)")
        elif head.startswith(b"NAOMI"):
            lines.append("  right size and a Naomi header, but not a known build: corrupted copy?")
        else:
            lines.append("  right size but no Naomi header: probably still encrypted, or another disc")
    elif path.suffix.lower() == ".chd":
        lines.append("  not gdl-0007a.chd: a Dreamcast dump or another disc won't work")
    return "\n".join(lines)


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    for p in sys.argv[1:]:
        print(check(p), flush=True)


if __name__ == "__main__":
    main()
