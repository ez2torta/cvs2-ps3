#!/usr/bin/env python3
"""SNKGD_SL.BIN (the decrypted image the PS3 app plays) from your own MAME set's CHD and PIC.

usage: tools/make_image.py ROMDIR OUT.BIN

ROMDIR holds gdl-0007a.chd (also accepted in a cvs2*/ folder inside it) and the set's PIC: 317-5078-com.pic, or a zip of
the set that has it (cvs2.zip, cvs2gd.zip). It reads the disc's SNKGD_SL.BIN out of the CHD's data track, decrypts it with
the PIC's key and checks the result against the known SHA-1 (27186663ebae9e8c7206327ba012296b63c29568).

It uses tools/cvs2rom.py and tools/chd.py of gibletto's source (scripts/setup_naomi.sh clones it into build/gib/repo;
UPSTREAM_TOOLS names another folder). Needs Python 3 and pycryptodome (pip install pycryptodome).
"""
import hashlib
import os
import sys
from pathlib import Path

here = Path(__file__).resolve().parent
tools = Path(os.environ.get("UPSTREAM_TOOLS", here.parent / "build" / "gib" / "repo" / "tools"))
if not (tools / "cvs2rom.py").is_file():
    sys.exit(f"{tools}/cvs2rom.py not found: run scripts/setup_naomi.sh first, or set UPSTREAM_TOOLS")
sys.path.insert(0, str(tools))
import cvs2rom  # noqa: E402


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    folder, out = Path(sys.argv[1]), Path(sys.argv[2])
    image = cvs2rom.read_image(folder)
    sha = hashlib.sha1(image).hexdigest()
    if sha != cvs2rom.SHA1:
        sys.exit(f"the image's SHA-1 is {sha}, not {cvs2rom.SHA1}: is the PIC the set's (317-5078-com.pic)?")
    out.write_bytes(image)
    print(f"{out}: {len(image)} bytes, SHA-1 {sha}")


if __name__ == "__main__":
    main()
