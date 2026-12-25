"""Collect notices from the exact pinned Zig dependency archives used by a Mac build."""
import argparse
from pathlib import Path, PurePosixPath
import re
import shutil
import tarfile


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--cache", type=Path, required=True)
    parser.add_argument("--arch", choices=("arm64", "x86_64"), required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    repo = Path(__file__).resolve().parent.parent
    manifest = (repo / "build.zig.zon").read_text(encoding="utf-8")
    dependencies = ["spdlog", "tomlplusplus", "nlohmann_json", "protobuf", "abseil", "cpr", "zlib",
                    "inifile_cpp", "librsync"]
    dependencies += ["capstone"] if args.arch == "arm64" else ["zydis", "zycore"]
    args.output.mkdir(parents=True, exist_ok=True)
    for dependency in dependencies:
        match = re.search(r"\." + re.escape(dependency) + r"\s*=\s*\.\{.*?\.hash\s*=\s*\"([^\"]+)\"", manifest, re.S)
        if not match:
            raise ValueError("Missing dependency pin: " + dependency)
        archive_path = args.cache / "p" / (match[1] + ".tar.gz")
        count = 0
        with tarfile.open(archive_path, "r:gz") as archive:
            for member in archive.getmembers():
                path = PurePosixPath(member.name)
                name = path.name.upper()
                if not member.isfile() or path.is_absolute() or ".." in path.parts:
                    continue
                notice = name.startswith(("LICENSE", "COPYING")) or name in {"NOTICE", "NOTICE.TXT", "NOTICE.MD"}
                if not notice and not (dependency == "zlib" and path.name == "zlib.h"):
                    continue
                source = archive.extractfile(member)
                if source is None:
                    continue
                destination = args.output / dependency / Path(*path.parts)
                destination.parent.mkdir(parents=True, exist_ok=True)
                with destination.open("wb") as output:
                    shutil.copyfileobj(source, output)
                count += 1
        if not count:
            raise ValueError("No notices found for " + dependency)
    shutil.copy2(repo / "LICENSE", args.output / "MOD-LICENSE.txt")
    shutil.copy2(repo / "docs/THIRD_PARTY.md", args.output / "THIRD_PARTY.md")
    shutil.copy2(repo / "third_party/spud/LICENSE", args.output / "SPUD-LICENSE.txt")
    print("Collected pinned dependency notices for " + args.arch)


if __name__ == "__main__":
    main()
