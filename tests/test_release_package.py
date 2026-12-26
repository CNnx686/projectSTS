"""Windows fixture test. All changes are under a private temporary directory."""
import argparse
from contextlib import contextmanager
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile
import zlib

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import package_release as release


def png(pixel):
    # One synthetic RGBA pixel. With an empty scanline the CRC still passes,
    # but a decoder that actually inflates pixels must fail.
    def chunk(kind, data):
        return struct.pack("!I", len(data)) + kind + data + struct.pack("!I", zlib.crc32(kind + data))
    return (b"\x89PNG\r\n\x1a\n" +
            chunk(b"IHDR", struct.pack("!IIBBBBB", 1, 1, 8, 6, 0, 0, 0)) +
            chunk(b"IDAT", zlib.compress(pixel)) + chunk(b"IEND", b""))


@contextmanager
def rejects(expected):
    try:
        yield
    except ValueError as exc:
        if expected not in str(exc):
            raise
        print("PASS expected rejection:", exc)
    else:
        raise RuntimeError(f"expected failure containing {expected!r}")


def test_package(work, win32, uv_dir):
    src = work / "Resources"
    src.mkdir()
    for path in (release.ROOT / "Resources").glob("*.json"):
        shutil.copyfile(path, src / path.name)
    for name in release.CORE:
        (src / name).parent.mkdir(parents=True, exist_ok=True)
        (src / name).write_bytes(png(b"\0\0\0\0\0"))
    (src / "credits").mkdir()
    (src / release.CREDITS).write_text("Fixture only", encoding="utf-8")

    def copy_output(output):
        # Exercise the actual projectSTS.vcxproj copy flags in a fresh output.
        output.mkdir()
        for path in win32.iterdir():
            if path.suffix.lower() in (".dll", ".exe"):
                shutil.copyfile(path, output / path.name)
        subprocess.run(["xcopy", str(src), str(output / "Resources"), "/D", "/E", "/I", "/F", "/Y"],
                       check=True, stdout=subprocess.DEVNULL)

    first = work / "first"
    first_package = work / "first-candidate"
    copy_output(first)
    release.package(src, first, first_package, uv_dir)
    untouched = release.inventory(first_package)
    with rejects("already exists"):
        release.package(src, first, first_package, uv_dir)
    extra = "art/ai/icons/sub/new.png"
    credit = "credits/nested/source.txt"
    for name in (extra, credit):
        (src / name).parent.mkdir(parents=True, exist_ok=True)
    (src / extra).write_bytes(png(b"\0\1\1\1\1"))
    (src / credit).write_text("added", encoding="utf-8")
    (src / release.CORE[0]).write_bytes(png(b"\0\2\2\2\2"))
    with rejects("missing=['art/ai/icons/sub/new.png', 'credits/nested/source.txt']"):
        release.package(src, first, work / "failed", uv_dir)

    second = work / "second"
    second_package = work / "second-candidate"
    copy_output(second)
    release.package(src, second, second_package, uv_dir)
    # Verify independently of packaging. Check each direction and both trees.
    for name in (extra, credit):
        path = second_package / "Resources" / name
        original = path.read_bytes()
        path.unlink()
        with rejects(f"missing=['Resources/{name}']"):
            release.package(src, second, second_package, verify_only=True)
        path.write_bytes(b"corrupt")
        with rejects(f"SHA256 mismatch=['Resources/{name}']"):
            release.package(src, second, second_package, verify_only=True)
        path.write_bytes(original)
    for name in (extra, credit):
        (src / name).unlink()
    with rejects("extra=['art/ai/icons/sub/new.png', 'credits/nested/source.txt']"):
        release.package(src, second, work / "failed", uv_dir)

    third = work / "third"
    final = work / "Release-candidate"
    copy_output(third)
    with rejects("extra=['Resources/art/ai/icons/sub/new.png', 'Resources/credits/nested/source.txt']"):
        release.package(src, third, second_package, verify_only=True)
    release.package(src, third, final, uv_dir)
    release.package(src, third, final, verify_only=True)
    release.compare("old package untouched", untouched, release.inventory(first_package))

    broken_uv = work / "broken-uv"
    broken_uv.mkdir()
    for name in ("uv.dll", "libuv-LICENSE.txt"):
        (broken_uv / name).write_bytes(b"wrong")
    with rejects("SHA256 mismatch=['libuv-LICENSE.txt', 'uv.dll']"):
        release.package(src, third, work / "failed", broken_uv)

    with rejects("SHA256 mismatch=['credits/ART_CREDITS.md']"):
        (third / "Resources" / release.CREDITS).write_bytes(b"wrong")
        release.package(src, third, work / "failed", uv_dir)
    path = src / release.CORE[1]
    path.write_bytes(png(b""))
    with rejects("PNG decode failed"):
        release.package(src, third, work / "failed", uv_dir)
    path.unlink()
    with rejects("missing=['art/ai/characters/lainly.png']"):
        release.package(src, third, work / "failed", uv_dir)
    if (work / "failed").exists() or list(work.glob(".sts-stage-*")):
        raise RuntimeError("unexpected failed package or staging residue")
    print("PASS isolated add/update/delete, stale files, damaged copies, PNG decode, missing core, old package intact")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--win32", type=Path, required=True)
    parser.add_argument("--uv-dir", type=Path, required=True)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="sts-package-test-") as directory:
        test_package(Path(directory), **vars(args))
