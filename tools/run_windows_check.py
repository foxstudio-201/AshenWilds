"""Build one optional native check, run it, and remove its test executable."""
import argparse
import re
import subprocess
from pathlib import Path


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build-dir", type=Path, default=Path("out/win64-058"))
    parser.add_argument("target")
    parser.add_argument("arguments", nargs=argparse.REMAINDER)
    args = parser.parse_args()
    if not re.fullmatch(r"check_[a-z0-9_]+", args.target):
        parser.error("Expected a check_ target")
    build = args.build_dir.resolve()
    cache = (build / "CMakeCache.txt").read_text(encoding="utf-8")
    cmake = next(line.split("=", 1)[1] for line in cache.splitlines()
                 if line.startswith("CMAKE_COMMAND:INTERNAL="))
    executable = build / "tests" / "Release" / (args.target + ".exe")
    try:
        subprocess.run([cmake, "--build", build, "--config", "Release", "--target", args.target], check=True)
        return subprocess.run([executable, *args.arguments]).returncode
    finally:
        executable.unlink(missing_ok=True)


if __name__ == "__main__":
    raise SystemExit(main())
