"""Check the actual Geode archive produced by the Windows SDK build."""
import argparse
import hashlib
import json
import struct
import zipfile
from pathlib import Path


def verify(path, version="v4.12.0"):
    with zipfile.ZipFile(path) as package:
        assert package.testzip() is None, "A package entry fails its ZIP CRC"
        names = package.namelist()
        assert len(names) == len(set(names)), "Duplicate entries in package"
        data = json.loads(package.read("mod.json"))
        assert (data["id"], data["version"], data["geode"], data["gd"]["win"]) == (
            "basu.input-buffer", version, "6.0.0", "2.2091"
        ), "Wrong package identity, version or Windows compatibility"
        if version == "v4.0.3":
            assert not any(name.endswith(("/assist-on.ogg", "/assist-off.ogg")) for name in names), "Old toggle cues bundled"
        dll = package.read("basu.input-buffer.dll")
        assert dll[:2] == b"MZ" and len(dll) > 64
        pe = struct.unpack_from("<I", dll, 0x3C)[0]
        assert dll[pe:pe + 4] == b"PE\0\0"
        assert struct.unpack_from("<H", dll, pe + 4)[0] == 0x8664, "DLL is not AMD64"
        assert struct.unpack_from("<H", dll, pe + 24)[0] == 0x20B, "DLL is not PE32+"
        assert struct.unpack_from("<H", dll, pe + 22)[0] & 0x2000, "PE is not a DLL"
    print(f"PASS {path.name}: {version}, Windows x64, GD 2.2091, Geode 6.0.0")
    print(f"SHA-256 {hashlib.sha256(path.read_bytes()).hexdigest()}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("package", type=Path)
    parser.add_argument("--version", default="v4.12.0")
    args = parser.parse_args()
    verify(args.package, args.version)
