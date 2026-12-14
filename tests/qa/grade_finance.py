"""Screen a Superday JSONL replay for missing decisions and numeric results.

Input fields: id (group.turn), outcome (answer, wait, context or timeout),
and state.answer containing the final answer. Check labels, units and
conditions separately. Number presence cannot establish semantic correctness.
"""

import json
import re
import argparse
from pathlib import Path

from finance_cases import cases
from precision_cases import cases as precision_cases


def screen(expected, outcome, text, *, precision=False):
    if expected in ("wait", "context"):
        return None if outcome == expected else f"expected {expected}, received {outcome}"
    if outcome != "answer":
        return f"expected answer, received {outcome}"
    if expected == "missing time":
        return None if re.search(r"holding period|how long|timing|time horizon", text, re.I) else "review missing time"
    # Allow rounding to the precision actually printed, up to 0.05 for
    # nonintegral outputs. Never accept a different integer for a result.
    amounts = re.findall(r"(?<![\d.])-?\d+(?:\.\d+)?", text.replace("−", "-").replace("‑", " "))
    if re.search(r"\bzero\b|\bno carry\b", text, re.I):
        amounts.append("0")
    for x in expected:
        for amount in amounts:
            places = len(amount.partition(".")[2])
            tolerance = 0 if precision else min(.05, .5 * 10 ** -places)
            if abs(float(amount) - x) <= tolerance + 1e-8:
                amounts.remove(amount)
                break
        else:
            return f"review {x:g}"
    return None


def grade(path, *, precision=False):
    rows = {}
    for line in Path(path).read_text().splitlines():
        row = json.loads(line)
        if "id" in row:
            if row["id"] in rows:
                raise ValueError(f"duplicate {row['id']}")
            rows[row["id"]] = row
    for i, group in enumerate(precision_cases if precision else cases, 1):
        for j, (prompt, key) in enumerate(group, 1):
            identifier = f"{i}.{j}"
            row = rows.get(identifier, {})
            if row.get("prompt", prompt) != prompt:
                raise ValueError(f"prompt mismatch for {identifier}")
            issue = screen(key, row.get("outcome", "missing"),
                           row.get("state", {}).get("answer", ""), precision=precision)
            yield identifier, key, row, issue


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--precision", action="store_true", help="Use the separate two-decimal stress key")
    parser.add_argument("paths", type=Path, nargs="+")
    args = parser.parse_args()
    failed = False
    for path in args.paths:
        results = list(grade(path, precision=args.precision))
        flags = [(identifier, issue) for identifier, _, _, issue in results if issue]
        print(path, len(results) - len(flags), "of", len(results), "passed screening")
        failed |= bool(flags)
        for identifier, issue in flags:
            print(identifier, issue)
    raise SystemExit(1 if failed else 0)
