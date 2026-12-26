"""Create or independently verify a Win32 Release-candidate. Python 3.12+, Pillow, pefile."""
import argparse
import hashlib
from pathlib import Path
import re
import shutil
import tempfile

import pefile
from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
CORE = (
    "art/ai/characters/hayek.png", "art/ai/characters/lainly.png",
    "art/ai/enemies/slime.png", "art/ai/enemies/skeleton_mage.png",
    "art/ai/enemies/rock_beast.png", "art/ai/enemies/gatekeeper.png",
)
CREDITS = "credits/ART_CREDITS.md"
# Same reviewed x86 libuv 1.23.1 replacement and license as the W3 candidate.
STOCK_UV = "40cdbc029afb3a4026a1aadbebde6d1e8f97153034d23d8277dd6256e4955a0e"
RELEASE_UV = "01f55d8c9b08c416b79b3bb02a1da1ac262d01556672939f76db5f1b329e6698"
LICENSE = "6d20216ae022fbeed23916f48508fd807ece3d8464992330643b0e64e5c0c24b"
DEBUG_CRT = re.compile(r"(ucrtbased|(?:vcruntime|msvcp|msvcr|concrt|vcomp|mfc)\d+(?:_\d+)?u?d)\.dll", re.I)


def sha(path):
    with path.open("rb") as f:
        return hashlib.file_digest(f, "sha256").hexdigest()


def inventory(root):
    # Fail on inaccessible directories and links instead of skipping/following them.
    result = {}

    def visit(path):
        if path.is_symlink() or path.is_junction():
            raise ValueError(f"unexpected link: {path}")
        if path.is_dir():
            for child in path.iterdir():
                visit(child)
        elif path.is_file():
            result[path.relative_to(root).as_posix()] = sha(path)
        else:
            raise ValueError(f"missing or unsupported path: {path}")

    visit(root)
    return result


def compare(label, expected, actual):
    if expected != actual:
        missing = sorted(expected.keys() - actual.keys())
        extra = sorted(actual.keys() - expected.keys())
        changed = sorted(k for k in expected.keys() & actual.keys() if expected[k] != actual[k])
        raise ValueError(f"{label}: missing={missing}, extra={extra}, SHA256 mismatch={changed}")


def resources(root):
    files = inventory(root)
    required = {CREDITS, *CORE}
    for stem in ("cards", "characters", "enemies", "relics"):
        required.update({stem + ".json", stem + ".schema.json"})
    if required - files.keys():
        raise ValueError(f"{root}: missing={sorted(required - files.keys())}")
    for name in CORE:
        path = root / name
        try:
            with Image.open(path, formats=["PNG"]) as image:
                image.verify()
            with Image.open(path, formats=["PNG"]) as image:
                image.load()  # force pixel decode, including compressed image data
        except (OSError, ValueError, SyntaxError, Image.DecompressionBombError) as exc:
            raise ValueError(f"PNG decode failed: {path}: {exc}") from exc
    print(f"decoded {len(CORE)}/{len(CORE)} PNG, {len(files)} resources: {root}")
    return files


def inspect_runtime(candidate):
    # Check the final bytes, including delay-load dependencies. The pinned uv
    # digest identifies the previously reviewed 263-export release build.
    for path in candidate.iterdir():
        if path.suffix.lower() not in (".dll", ".exe"):
            continue
        with pefile.PE(str(path), fast_load=True) as pe:
            if pe.FILE_HEADER.Machine != 0x14C:
                raise ValueError(f"expected x86: {path}")
            pe.parse_data_directories(directories=[1, 13])
            for kind in ("DIRECTORY_ENTRY_IMPORT", "DIRECTORY_ENTRY_DELAY_IMPORT"):
                for lib in getattr(pe, kind, []):
                    dll = lib.dll.decode("ascii").lower()
                    if DEBUG_CRT.fullmatch(dll):
                        raise ValueError(f"{path}: debug CRT {dll}")


def expected_files(source, win32):
    src = resources(source)
    compare("Win32 Resources", src, resources(win32 / "Resources"))
    files = {"Resources/" + name: digest for name, digest in src.items()}
    for name in ("projectSTS.exe", "libcocos2d.dll", "websockets.dll", "uv.dll"):
        if not (win32 / name).is_file():
            raise ValueError(f"missing Win32 runtime: {name}")
    for path in win32.iterdir():
        if path.suffix.lower() in (".dll", ".exe"):
            if path.suffix.lower() == ".exe" and path.name != "projectSTS.exe":
                raise ValueError(f"unexpected executable: {path}")
            if path.is_symlink() or not path.is_file():
                raise ValueError(f"unexpected Win32 runtime path: {path}")
            files[path.name] = sha(path)
    if files.get("uv.dll") != STOCK_UV:
        raise ValueError("expected stock SDK uv.dll in the Win32 output")
    files["uv.dll"] = RELEASE_UV
    files["libuv-LICENSE.txt"] = LICENSE
    return files


def verify(candidate, expected):
    compare("candidate", expected, inventory(candidate))
    resources(candidate / "Resources")
    inspect_runtime(candidate)
    for name, digest in sorted(expected.items()):
        if name.startswith(("Resources/art/", "Resources/credits/")):
            print(digest, name)


def package(source, win32, candidate, uv_dir=None, verify_only=False):
    if candidate.is_symlink() or candidate.is_junction():
        raise ValueError(f"refusing linked candidate path: {candidate}")
    source, win32, candidate = (p.resolve() for p in (source, win32, candidate))
    inputs = [source, win32]
    if uv_dir is not None:
        inputs.append(uv_dir.resolve())
    for root in inputs:
        if candidate.is_relative_to(root) or root.is_relative_to(candidate):
            raise ValueError(f"candidate overlaps input: {root}")
    if not verify_only and candidate.exists():
        raise ValueError(f"destination already exists: {candidate}")
    expected = expected_files(source, win32)
    if verify_only:
        verify(candidate, expected)
    else:
        if uv_dir is None:
            raise ValueError("supply --uv-dir with reviewed uv.dll and libuv-LICENSE.txt")
        # No merge or recursive removal of caller paths. Only our unique work
        # directory is cleaned on failure. Rename on the same Win32 volume.
        with tempfile.TemporaryDirectory(prefix=".sts-stage-", dir=candidate.parent) as tmp:
            stage = Path(tmp) / "Release-candidate"
            stage.mkdir()
            for name in expected:
                origin = uv_dir if name in ("uv.dll", "libuv-LICENSE.txt") else win32
                dest = stage / name
                dest.parent.mkdir(parents=True, exist_ok=True)
                shutil.copyfile(origin / name, dest)
            verify(stage, expected)
            stage.rename(candidate)
    print(f"PASS {len(expected)} files, x86, no debug CRT: {candidate}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source", type=Path, default=ROOT / "Resources")
    parser.add_argument("--win32", type=Path, default=ROOT / "proj.win32/Release.win32")
    parser.add_argument("--candidate", type=Path, required=True)
    parser.add_argument("--uv-dir", type=Path)
    parser.add_argument("--verify-only", action="store_true")
    args = parser.parse_args()
    try:
        package(**vars(args))
    except (OSError, ValueError, pefile.PEFormatError) as exc:
        parser.exit(1, f"FAIL: {exc}\n")


if __name__ == "__main__":
    main()
