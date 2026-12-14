"""Run after the formatters. Only unchanged, pre-existing C++ drift is advisory."""
import argparse
import os
from pathlib import Path
import subprocess
import sys


def paths(*refs):
    data = subprocess.check_output(["git", "diff", "--no-renames", "--name-only", "-z", *refs, "--"])
    return set(data.split(b"\0")) - {b""}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("base", help="PR base commit")
    parser.add_argument("--suggestions", type=Path)
    args = parser.parse_args()
    changed = paths(args.base, "HEAD")
    formatted = paths("HEAD")
    # Never exempt a new/edited file, a JSON change or a new formatter policy.
    inherited = set()
    if b".astylerc" not in changed:
        inherited = {p for p in formatted - changed if p.endswith((b".cpp", b".h", b".c"))}
    if inherited:
        print(f"::warning::{len(inherited)} unchanged files need AStyle cleanup on the base branch.")
        for path in sorted(inherited):
            print("Inherited:", repr(os.fsdecode(path)))
    failures = formatted - inherited
    if not failures:
        return 0
    print(f"::error::{len(failures)} files need formatting.")
    for path in sorted(failures):
        print("Needs formatting:", repr(os.fsdecode(path)))
    if args.suggestions:
        # Keep suggestions on the PR itself; never stage arbitrary paths.
        relevant = sorted(failures & changed)
        if relevant:
            args.suggestions.parent.mkdir(parents=True, exist_ok=True)
            with args.suggestions.open("wb") as out:
                subprocess.run(["git", "--literal-pathspecs", "diff", "-U1", "HEAD", "--", *relevant],
                               check=True, stdout=out)
    return 1


if __name__ == "__main__":
    sys.exit(main())
