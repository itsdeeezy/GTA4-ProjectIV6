"""Build the mod shop tables into a new VIMinimap using the public IV6D layout."""
from hashlib import sha256
from pathlib import Path
import re
import struct
import sys
from zipfile import ZipFile

SIZE = 86_289_336
HASH = "3b45658e35c8710b94594c194e423299aefab1301f5ddd38a4315e32351d7ce5"


def tables(path):
    if path.suffix.lower() == ".zip":
        with ZipFile(path) as package:
            item = package.getinfo("payload/VIMinimap.asi")
            if item.file_size != SIZE:
                raise ValueError("Expected Project IV6 1.5")
            source = package.read(item)
    else:
        if path.stat().st_size != SIZE:
            raise ValueError("Expected the original 1.5 VIMinimap.asi")
        source = path.read_bytes()
    if sha256(source).hexdigest() != HASH:
        raise ValueError("Use the unchanged VIMinimap.asi from Project IV6 1.5")
    rc = Path(__file__).with_name("WheelOpening.rc").read_text(encoding="ascii")
    ids = [int(i) for i in re.findall(r"^\s*(\d+)\s+RCDATA", rc, re.M)]
    count, magic = struct.unpack_from("<I4s", source, SIZE - 8)
    start = SIZE - 8 - count * 12
    records = list(struct.iter_unpack("<III", source[start:-8]))
    if magic != b"IV6D" or [r[0] for r in records] != ids:
        raise ValueError("Table manifest does not match the released plugin")
    return [(i, memoryview(source)[offset:offset + length]) for i, offset, length in records]


def main():
    if len(sys.argv) not in (2, 4):
        raise SystemExit("Usage: packdata.py RELEASE [COMPILED_PLUGIN OUTPUT]")
    release = Path(sys.argv[1])
    data = tables(release)
    print("Verified", len(data), "IV6 tables")
    if len(sys.argv) == 2:
        return
    code, output = map(Path, sys.argv[2:])
    if output.resolve() in (code.resolve(), release.resolve()):
        raise ValueError("Choose a separate output file")
    image = code.read_bytes()
    if not image.startswith(b"MZ") or image.endswith(b"IV6D"):
        raise ValueError("Expected a newly compiled, unpacked plugin")
    rows = []
    temp = output.with_suffix(".building")
    with temp.open("wb") as out:
        out.write(image)
        for idx, block in data:
            out.write(bytes(-out.tell() % 65536))
            rows.append((idx, out.tell(), len(block)))
            out.write(block)
        out.write(bytes(-out.tell() % 4))
        for row in rows:
            out.write(struct.pack("<III", *row))
        out.write(struct.pack("<I4s", len(rows), b"IV6D"))
    temp.replace(output)


if __name__ == "__main__":
    main()
