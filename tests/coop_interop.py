"""Build two independent CoopSession versions and exercise their actual TCP readers."""
import argparse
import io
import os
from pathlib import Path
import socket
import struct
import subprocess
import tarfile
import tempfile

ROOT = Path(__file__).resolve().parents[1]
BASELINE = "fccf8d9fb1bb8a980b7c94054ba166b26987b44f"


def build(tree, out, legacy, compiler, sdk):
    out.mkdir()
    exe = out / "peer.exe"
    sources = [ROOT / "tests/CoopInteropPeer.cpp", tree / "Classes/content/CardLibrary.cpp",
               tree / "Classes/adapters/DefaultContentSource.cpp"]
    sources += [tree / "Classes/net" / (s + ".cpp")
                for s in ("CoopSession", "TcpClient", "TcpServer", "NetProtocol")]
    if compiler == "cl":
        options = ["/nologo", "/EHsc", "/std:c++17", "/utf-8", "/UNDEBUG",
                   "/I" + str(tree / "Classes"), "/I" + str(sdk / "external")]
        link = ["/Fe" + str(exe), "/link", "Ws2_32.lib"]
    else:
        options = ["-std=c++17", "-UNDEBUG", "-I" + str(tree / "Classes"), "-I" + str(sdk / "external")]
        link = ["-o", exe, "-lws2_32"]
    if legacy:
        options.append("-DLEGACY_PEER")
    subprocess.run([compiler, *options, *sources, *link], cwd=out, check=True)
    return exe


def run_pair(host, guest, seed):
    print(f"{host.parent.name} host / {guest.parent.name} guest, seed={seed}", flush=True)
    mode = "ids" if host.parent.name == "new" else "legacy"
    guest_mode = "legacy" if guest.parent.name == "old" else ("ids" if mode == "ids" else "empty")
    with subprocess.Popen([host, "host", mode, str(seed)], stdout=subprocess.PIPE, text=True) as p:
        try:
            port = int(p.stdout.readline())
            subprocess.run([guest, str(port), guest_mode, str(seed)], timeout=20, check=True)
            print(p.communicate(timeout=15)[0], end="")
            if p.returncode:
                raise RuntimeError(f"host exit={p.returncode}")
        finally:
            if p.poll() is None:
                p.kill()


# Independent framing, without production pack/unpack. A legacy one-enemy
# snapshot has no count suffix. An extra field must not silently disappear.
def frame(kind, fields):
    body = struct.pack("!BH", kind, len(fields))
    for value in fields:
        field = str(value).encode()
        body += struct.pack("!I", len(field)) + field
    return struct.pack("!I", len(body)) + body


def rejected(guest, suffix):
    with socket.socket() as server:
        server.bind(("127.0.0.1", 0))
        server.listen()
        server.settimeout(10)
        with subprocess.Popen([guest, str(server.getsockname()[1]), "reject", "1"]) as p:
            try:
                conn, _ = server.accept()
                with conn:
                    conn.settimeout(10)
                    stream = conn.makefile("rb")
                    size, = struct.unpack("!I", stream.read(4))
                    hello = stream.read(size)
                    if hello[:3] != b"\0\0\1" or not 1 <= len(hello[7:]) <= 256:
                        raise RuntimeError("incompatible Hello")
                    fields = [99, 1, 1, 1, 0, -1]
                    for slot in (0, 1):
                        fields.extend(["hayek", slot, "P", 80, 80, 0, 0, 0, 3, 0, 0, 0, 0, 0])
                    fields.extend([2, "E", 31, 31, 0, 0, 0, 0, 3, 2, 0, 0, ""])
                    conn.sendall(frame(12, ["hayek", "hayek", 1, 1]) +
                                 frame(3, fields + suffix) + frame(8, [99, 1, 0]))
                    if p.wait(timeout=15):
                        raise RuntimeError("invalid frame accepted")
            finally:
                if p.poll() is None:
                    p.kill()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--compiler", choices=["cl", "g++"], default="cl")
    ap.add_argument("--sdk", type=Path, default=os.environ.get("COCOS2DX_ROOT", ROOT / "cocos2d"))
    args = ap.parse_args()
    with tempfile.TemporaryDirectory(prefix="sts-interop-") as tmp:
        work = Path(tmp)
        old = work / "baseline"
        raw = subprocess.check_output(["git", "archive", BASELINE, "Classes", "Resources"], cwd=ROOT)
        with tarfile.open(fileobj=io.BytesIO(raw)) as archive:
            archive.extractall(old, filter="data")
        a = build(old, work / "old", True, args.compiler, args.sdk.resolve())
        b = build(ROOT, work / "new", False, args.compiler, args.sdk.resolve())
        os.environ["PROJECTSTS_CONTENT_DIR"] = str(ROOT / "Resources")
        for host, guest in ((b, a), (a, b), (b, b), (a, a)):
            for seed in (0, 1):
                run_pair(host, guest, seed)
        tag = "enemyContentId/1"
        rejected(a, [tag, "slime"])
        for tail in ([tag], [tag, "x" * 257], [tag, "slime", "extra"], ["unknown"]):
            rejected(b, tail)
        print("PASS 8 pairs, 5 malformed/unsupported extensions", flush=True)


if __name__ == "__main__":
    main()
