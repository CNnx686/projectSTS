"""检查仓库中文本、C++ 命名和 VS 文件清单。默认只读，不遍历引擎联接。"""

import argparse
import collections
from pathlib import Path
import re
import subprocess
import sys
import xml.etree.ElementTree as ET


ROOT = Path(__file__).resolve().parents[1]
PROJECT = ROOT / "proj.win32/projectSTS.vcxproj"
TEXT = {".h", ".cpp", ".py", ".ps1", ".cmd", ".md", ".json", ".rc", ".sln", ".vcxproj", ".filters"}
BAD_TEXT = re.compile(r"\ufffd|\x00|\u951f\u65a4\u62f7|\u00ef\u00bb\u00bf")
GROUPS = {"Scenes", "Views", "Audio", "adapters", "adventure", "net", "content"}


def sources():
    # 同时检查待添加的源文件，避开 Debug.win32、Release.win32 与外部 SDK。
    for folder in ("Classes", "proj.win32", "tests"):
        root = ROOT / folder
        paths = root.rglob("*") if folder != "proj.win32" else root.iterdir()
        for path in paths:
            if path.suffix.lower() in {".cpp", ".h"} and path.is_file():
                yield path.relative_to(ROOT)


def text_errors():
    names = subprocess.check_output(["git", "ls-files", "--cached", "--others", "--exclude-standard", "-z"],
                                    cwd=ROOT).decode("utf-8").split("\0")
    for name in sorted(set(names) - {""}):
        path = ROOT / name
        if path.suffix not in TEXT and name not in {".editorconfig", ".clang-format", ".gitattributes"}:
            continue
        if not path.is_file():
            yield f"{name}: missing"
            continue
        try:
            text = path.read_bytes().decode("utf-8")
        except UnicodeDecodeError as exc:
            yield f"{name}: invalid UTF-8 at byte {exc.start}"
            continue
        if text.startswith("\ufeff") != (path.suffix in {".ps1", ".sln"}):
            yield f"{name}: unexpected or missing BOM"
        for number, line in enumerate(text.splitlines(), 1):
            if BAD_TEXT.search(line):
                yield f"{name}:{number}: possible encoding damage"
            if path.suffix in {".cpp", ".h"} and ("\t" in line or line != line.rstrip()):
                yield f"{name}:{number}: tab or trailing whitespace"


def project_errors(files):
    expected = {}
    for path in files:
        if path.parts[0] == "tests":
            if not re.fullmatch(r"(?:[A-Z][A-Za-z0-9]*|test_[a-z0-9_]+)", path.stem):
                yield f"{path}: use PascalCase or test_snake_case"
            continue
        if path.parts[0] == "Classes":
            if len(path.parts) > 2 and path.parts[1] not in GROUPS:
                yield f"{path}: unregistered module"
            if not re.fullmatch("[A-Z][A-Za-z0-9]*", path.stem):
                yield f"{path}: expected PascalCase"
        rel = path if path.parts[0] == "proj.win32" else Path("..") / path
        key = rel.name if path.parts[0] == "proj.win32" else rel.as_posix()
        expected[key] = "ClCompile" if path.suffix == ".cpp" else "ClInclude"

    for suffix in ("", ".filters"):
        project = Path(str(PROJECT) + suffix)
        tree = ET.parse(project)
        found = collections.Counter()
        for tag in ("ClCompile", "ClInclude"):
            for node in tree.findall(f".//{{*}}{tag}[@Include]"):
                name = node.get("Include").replace("\\", "/")
                found[name] += 1
                if expected.get(name) != tag:
                    yield f"{project.name}: unexpected {tag} {name} (check spelling and case)"
        for name in sorted(expected):
            if found[name] != 1:
                yield f"{project.name}: {name} listed {found[name]} times"
        if not suffix:
            for key, value, count in (("PlatformToolset", "v143", 2), ("LanguageStandard", "stdcpp17", 2),
                                      ("WindowsTargetPlatformVersion", "10.0.26100.0", 1)):
                if [n.text for n in tree.findall(f".//{{*}}{key}")] != [value] * count:
                    yield f"{project.name}: expected {key}={value}"
            for cfg in ("Debug", "Release"):
                group = next((g for g in tree.findall("{*}ItemDefinitionGroup")
                              if f"'{cfg}|Win32'" in g.get("Condition", "")), None)
                if group is None or "/utf-8" not in group.findtext("{*}ClCompile/{*}AdditionalOptions", "").split():
                    yield f"{project.name}: {cfg} missing /utf-8"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--clang-format", metavar="EXE", help="also check C++ formatting with clang-format 19")
    parser.add_argument("--write", action="store_true", help="format C++ files in place (requires --clang-format)")
    args = parser.parse_args()
    files = sorted(sources())
    if args.write and not args.clang_format:
        parser.error("--write requires --clang-format")
    if args.clang_format:
        version = subprocess.check_output([args.clang_format, "--version"], text=True)
        if "version 19." not in version:
            parser.error(f"expected clang-format 19, found {version.strip()}")
        options = ["-i"] if args.write else ["--dry-run", "-Werror"]
        subprocess.run([args.clang_format, *options, *map(str, files)], cwd=ROOT, check=True)
    errors = [*text_errors(), *project_errors(files)]
    for error in errors:
        print(error, file=sys.stderr)
    print(f"{len(files)} C++ files, {len(errors)} source check errors")
    return int(bool(errors))


if __name__ == "__main__":
    sys.exit(main())
