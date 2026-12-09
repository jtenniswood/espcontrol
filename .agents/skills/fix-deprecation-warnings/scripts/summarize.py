#!/usr/bin/env python3
"""Count deprecation diagnostics in each supplied firmware build log."""

import argparse
from collections import Counter
from pathlib import Path
import re

ANSI = re.compile(r"(?:\x1b|\\033|\\x1[bB])\[[0-?]*[ -/]*[@-~]")
DEPRECATION = re.compile(r"\bdeprecat\w*", re.IGNORECASE)
WARNING = re.compile(
    r"^(?:(?P<location>.+?:\d+(?::\d+)?):\s*)?"
    r"(?P<kind>warning\b[: ]|(?:pending)?deprecationwarning:|futurewarning:)"
    r"\s*(?P<message>.*)$",
    re.IGNORECASE,
)
CMAKE_WARNING = re.compile(
    r"^CMake Deprecation Warning(?: at (?P<location>.+?))?:$",
)


def summarize(log):
    counts = Counter()
    cmake_location = None
    for raw_line in log.splitlines():
        line = ANSI.sub("", raw_line).rstrip()
        if cmake_location is not None:
            if not line:
                continue
            if line.startswith((" ", "\t")):
                counts[cmake_location, line.strip()] += 1
                cmake_location = None
                continue
            cmake_location = None

        cmake = CMAKE_WARNING.match(line)
        if cmake:
            cmake_location = cmake["location"] or "CMake"
            continue

        warning = WARNING.match(line)
        if not warning:
            continue
        is_category = warning["kind"].lower().strip(": ") != "warning"
        if is_category or DEPRECATION.search(warning["message"]):
            location = warning["location"] or "build output"
            counts[location, warning["message"]] += 1
    return counts


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("logs", type=Path, nargs="+")
    parser.add_argument("--fail-on-warnings", action="store_true")
    args = parser.parse_args()

    found = False
    for path in args.logs:
        try:
            log = path.read_text(encoding="utf-8", errors="replace")
        except OSError as error:
            parser.exit(2, f"{error}\n")
        counts = summarize(log)
        found |= bool(counts)
        print(f"{path}: {sum(counts.values())} deprecation warning(s)")
        for (location, message), count in sorted(counts.items()):
            print(f"  {count:>3}  {location}: {message}")
    return int(args.fail_on_warnings and found)


if __name__ == "__main__":
    raise SystemExit(main())
