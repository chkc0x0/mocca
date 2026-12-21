#!/usr/bin/env python3

from __future__ import annotations

import argparse
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
from collections import Counter
from pathlib import Path

CHECK = "readability-function-cognitive-complexity"

NAMED = re.compile(
    r"^(?P<file>.+?):(?P<line>\d+):(?P<col>\d+): warning: "
    r"(?:function|method) '(?P<func>[^']*)' has cognitive complexity of "
    r"(?P<score>\d+)"
)
LAMBDA = re.compile(
    r"^(?P<file>.+?):(?P<line>\d+):(?P<col>\d+): warning: "
    r"lambda has cognitive complexity of (?P<score>\d+)"
)

DROPPED_FLAGS = {"-MD", "-MMD", "-MP", "-c"}
DROPPED_PREFIXES = (
    "-o",
    "-MQ",
    "-MF",
    "-MT",
    "-include-pch",
    "-fpch-instantiate-templates",
    "-fdiagnostics-color",
)

LIBRARY_DIRS = ("src", "mocca")


def repo_root() -> Path:
    return Path(__file__).resolve().parent.parent


def is_library_file(relative: Path) -> bool:
    return bool(relative.parts) and relative.parts[0] in LIBRARY_DIRS


def load_database(build_dir: Path) -> list[dict]:
    database = build_dir / "compile_commands.json"
    if not database.is_file():
        raise SystemExit(
            f"error: {database} is missing; configure the build first "
            f"(meson setup {build_dir})"
        )

    with database.open(encoding="utf-8") as handle:
        return json.load(handle)


def entry_args(entry: dict) -> list[str]:
    if "arguments" in entry:
        args = list(entry["arguments"])
    else:
        import shlex

        args = shlex.split(entry["command"])

    kept: list[str] = []
    skip_next = False

    for arg in args:
        if skip_next:
            skip_next = False
            continue

        if arg in DROPPED_FLAGS:
            skip_next = arg == "-o"
            continue

        if arg.startswith(DROPPED_PREFIXES):
            if arg == "-o" or arg.startswith(("-MQ", "-MF", "-MT")):
                skip_next = True
            continue

        kept.append(arg)

    return kept


def entry_source(entry: dict) -> Path:
    path = Path(entry["file"])
    if not path.is_absolute():
        path = Path(entry["directory"]) / path
    return path.resolve()


def select_entries(entries: list[dict], wanted: list[Path]) -> list[dict]:
    if not wanted:
        return entries

    by_source = {entry_source(entry): entry for entry in entries}
    selected: list[dict] = []
    seen: set[Path] = set()

    for path in wanted:
        source = path.resolve()
        if source in by_source:
            if source not in seen:
                seen.add(source)
                selected.append(by_source[source])
            continue

        includers = includers_of(path)
        for source in includers:
            entry = by_source.get(source)
            if entry is not None and source not in seen:
                seen.add(source)
                selected.append(entry)

    return selected


def includers_of(header: Path) -> list[Path]:
    root = repo_root()
    relative = header.resolve().relative_to(root)
    name = relative.name

    hits: list[Path] = []
    for source in sorted((root / "src").rglob("*.cpp")):
        text = source.read_text(encoding="utf-8", errors="replace")
        if name in text:
            hits.append(source.resolve())

    return hits


def run_tidy(entries: list[dict], build_dir: Path) -> str:
    if not entries:
        return ""

    workdir = Path(tempfile.mkdtemp(prefix="mocca-complexity-"))
    try:
        database = []
        sources = []

        for entry in entries:
            source = entry_source(entry)
            database.append(
                {
                    "directory": entry["directory"],
                    "file": str(source),
                    "arguments": entry_args(entry),
                }
            )
            sources.append(str(source))

        (workdir / "compile_commands.json").write_text(
            json.dumps(database), encoding="utf-8"
        )

        command = [
            tidy_binary(),
            f"-p={workdir}",
            f"--checks=-*,{CHECK}",
            "--header-filter=.*",
            "--quiet",
            *sources,
        ]

        result = subprocess.run(
            command,
            capture_output=True,
            text=True,
            cwd=build_dir,
            check=False,
        )

        return result.stdout + result.stderr
    finally:
        shutil.rmtree(workdir, ignore_errors=True)


def tidy_binary() -> str:
    for name in ("clang-tidy", "clang-tidy-20", "clang-tidy-19", "clang-tidy-18"):
        found = shutil.which(name)
        if found:
            return found

    raise SystemExit("error: clang-tidy is not installed")


def parse(output: str, build_dir: Path) -> Counter:
    root = repo_root()
    found: Counter = Counter()

    for line in output.splitlines():
        match = NAMED.match(line) or LAMBDA.match(line)
        if match is None:
            continue

        path = Path(match.group("file")).resolve()
        if not path.is_relative_to(root):
            path = (build_dir / match.group("file")).resolve()

        try:
            relative = path.relative_to(root)
        except ValueError:
            relative = Path(os.path.relpath(path, root))

        if not is_library_file(relative):
            continue

        name = match.groupdict().get("func") or "lambda"
        found[(relative.as_posix(), name, int(match.group("score")))] += 1

    return found


def read_baseline(path: Path) -> Counter:
    allowed: Counter = Counter()
    if not path.is_file():
        return allowed

    for line in path.read_text(encoding="utf-8").splitlines():
        line = line.strip()
        if not line or line.startswith("#"):
            continue

        parts = line.split("\t")
        if len(parts) != 3:
            continue

        allowed[(parts[0], parts[1], int(parts[2]))] += 1

    return allowed


def write_baseline(path: Path, found: Counter) -> None:
    lines = [
        "# Regenerate with tools/cognitive-complexity.py --update.",
        "# path<tab>function<tab>score",
    ]

    for (source, name, score), count in sorted(found.items()):
        lines.extend(f"{source}\t{name}\t{score}" for _ in range(count))

    path.write_text("\n".join(lines) + "\n", encoding="utf-8")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--build-dir",
        default=os.environ.get("MOCCA_BUILD_DIR", "build/debug"),
        help="build directory holding compile_commands.json",
    )
    parser.add_argument(
        "--baseline",
        default="tools/cognitive-complexity.baseline",
        help="baseline file relative to the repository root",
    )
    parser.add_argument(
        "--update",
        action="store_true",
        help="rewrite baseline from the current numbers",
    )
    parser.add_argument(
        "files",
        nargs="*",
        help="only check the translation units of these sources/headers",
    )
    args = parser.parse_args()

    root = repo_root()
    build_dir = (root / args.build_dir).resolve()
    baseline_path = root / args.baseline

    entries = load_database(build_dir)
    entries = [
        e for e in entries if is_library_file(relative_to(entry_source(e), root))
    ]

    if args.update and args.files:
        raise SystemExit("error: --update rewrites the whole baseline")

    wanted = [(root / name) for name in args.files]
    entries = select_entries(entries, wanted)

    found = parse(run_tidy(entries, build_dir), build_dir)

    if args.update:
        write_baseline(baseline_path, found)
        print(f"baseline updated: {sum(found.values())} function(s)")
        return 0

    allowed = read_baseline(baseline_path)
    regressions = found - allowed
    paid_down = allowed - found

    if not regressions:
        print(
            f"ok: {sum(found.values())} function(s) above threshold, none new or worse"
        )
        if paid_down and not args.files:
            print(
                f"note: {sum(paid_down.values())} baseline entries fixed;run --update"
            )
        return 0

    print("cognitive complexity regressions:", file=sys.stderr)
    for (source, name, score), count in sorted(regressions.items()):
        suffix = "" if count == 1 else f" (x{count})"
        print(f"  {source}: {name} scores {score}{suffix}", file=sys.stderr)

    print(
        "\nSplit the function, or accept the new numbers with --update.",
        file=sys.stderr,
    )
    return 1


def relative_to(path: Path, root: Path) -> Path:
    try:
        return path.relative_to(root)
    except ValueError:
        return path


if __name__ == "__main__":
    sys.exit(main())
