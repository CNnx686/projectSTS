"""检查试玩包中的 ABI、ELF 对齐和原始资产。无需连接设备。"""

import argparse
from pathlib import Path
import struct
import zipfile


def check(apk, abi):
    resources = Path(__file__).resolve().parents[1] / "Resources"
    files = {"assets/" + p.relative_to(resources).as_posix(): p
             for p in resources.rglob("*") if p.is_file()
             and not (p.name == ".gitkeep" and p.stat().st_size == 0)}
    lib = "lib/" + abi + "/libprojectsts.so"
    with zipfile.ZipFile(apk) as bundle:
        names = bundle.namelist()
        if len(set(names)) != len(names) or bundle.testzip():
            raise ValueError("Duplicate or unreadable ZIP entries")
        if not {"classes.dex", "AndroidManifest.xml", lib} <= set(names):
            raise ValueError("Missing Java, manifest or native library")
        if [n for n in names if n.startswith("lib/") and n.endswith(".so")] != [lib]:
            raise ValueError("Unexpected native library or ABI")
        if set(files) != {n for n in names if n.startswith("assets/") and not n.endswith("/")}:
            raise ValueError("Asset inventory differs from Resources")
        for name, path in files.items():
            if bundle.read(name) != path.read_bytes():
                raise ValueError("Changed asset: " + name)
        elf = bundle.read(lib)
        is64 = abi == "arm64-v8a"
        if (elf[:4] != b"\x7fELF" or elf[4] != (2 if is64 else 1)
                or struct.unpack_from("<H", elf, 18)[0] != (183 if is64 else 3)):
            raise ValueError("ELF architecture mismatch")
        if is64:
            offset = struct.unpack_from("<Q", elf, 32)[0]
            size, count = struct.unpack_from("<HH", elf, 54)
            loads = []
            for i in range(count):
                entry = offset + i * size
                if struct.unpack_from("<I", elf, entry)[0] == 1:
                    loads.append(struct.unpack_from("<Q", elf, entry + 48)[0])
            if not loads or min(loads) < 16384:
                raise ValueError("ARM64 ELF alignment below 16 KiB")
    print(f"PASS {abi}, {len(files)} identical assets, ELF, manifest and DEX")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("apk", type=Path)
    parser.add_argument("abi", choices=["arm64-v8a", "x86"])
    args = parser.parse_args()
    check(args.apk, args.abi)
