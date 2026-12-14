"""Screen the 13 follow-up replay answers. Inspect the financial labels by hand."""

import argparse
import json
from pathlib import Path
import re

from grade_finance import screen

# Each tuple of tuples is a set of acceptable ways to express the results.
# Dollar values use millions. Preserve both the net investment and carry.
keys = {
    (1, 1): ((7.5, 2.5, 10),),
    (1, 2): (),
    (2, 1): ((1.60,),),
    (2, 2): ((1.20,),),
    (2, 3): ((37.5,),),
    (3, 1): ((5.80,),),
    (3, 2): ((5.35,),),
    (3, 3): ((3.80,),),
    (4, 1): ((1.25, 11.8),),
    (4, 2): ((20, 11.1, 1.25, 11.8),),
    (5, 1): ((9,),),
    (5, 2): ((24, 15, 9), (24, 10, 5, 9)),
    (5, 3): ((8.5, 0),),
}


def check(key, row):
    if not row or not row.get("ready"):
        return (row or {}).get("outcome", "missing")
    answer = row["ready"]["answer"]
    if key == (1, 2):
        same = r"unchanged|stays? (?:the same|flat)|no (?:net )?(?:change|impact)|doesn.t change"
        return None if re.search(same, answer, re.I) else "review cash effect"
    if any(screen(values, "answer", answer) is None for values in keys[key]):
        return None
    return f"review expected {keys[key]}"


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("path", type=Path)
    parser.add_argument("--folder", type=int, choices=range(1, 6))
    args = parser.parse_args()
    rows = {}
    for line in args.path.read_text().splitlines():
        row = json.loads(line)
        if "turn" in row:
            key = (row["scenario"], row["turn"])
            if key in rows:
                raise ValueError(f"duplicate {key}")
            rows[key] = row
    flags = 0
    for key in keys:
        if args.folder and key[0] != args.folder:
            continue
        issue = check(key, rows.get(key))
        if issue:
            flags += 1
            print(key, issue)
    print(f"{flags} flagged for review")
    raise SystemExit(1 if flags else 0)
