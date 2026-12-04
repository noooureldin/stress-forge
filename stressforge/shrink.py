"""Counterexample minimisation via delta debugging (ddmin) plus integer simplification."""
from __future__ import annotations

import re
from typing import Callable

Pred = Callable[[str], bool]  # True  <=>  the input still triggers the failure


class BudgetExceeded(Exception):
    pass


def ddmin(items: list, test: Callable[[list], bool]) -> list:
    """Zeller's ddmin: smallest sublist (1-minimal) for which `test` stays True."""
    n = 2
    while len(items) >= 2:
        chunk = -(-len(items) // n)
        reduced = False
        for i in range(0, len(items), chunk):
            complement = items[:i] + items[i + chunk:]
            if complement and test(complement):
                items, n, reduced = complement, max(n - 1, 2), True
                break
        if not reduced:
            if n >= len(items):
                break
            n = min(len(items), n * 2)
    return items


_INT = re.compile(r"^-?\d+$")


def _simplify_ints(rows: list[list[str]], test: Callable[[list[list[str]]], bool]):
    """Push every integer toward 0 (try 0, 1, halving, v-1) until a fixpoint."""
    changed = True
    while changed:
        changed = False
        for r, row in enumerate(rows):
            for c, tok in enumerate(row):
                if not _INT.match(tok):
                    continue
                v = int(tok)
                for cand in dict.fromkeys([0, 1, v // 2, v - (1 if v > 0 else -1)]):
                    if abs(cand) >= abs(v):
                        continue
                    old, rows[r][c] = rows[r][c], str(cand)
                    if test(rows):
                        changed = True
                        break
                    rows[r][c] = old
    return rows


def _count_aware(rows: list[list[str]], test: Callable[[list[list[str]]], bool]):
    """Handle length-prefixed formats: if an integer v equals the size of a later
    group (tokens in a line, tokens after it on its line, or the rows after it),
    decrement v *and* delete one element of that group in a single step."""
    import copy

    def candidates(rows):
        for r, row in enumerate(rows):
            for c, tok in enumerate(row):
                if not _INT.match(tok) or int(tok) < 2:
                    continue
                v = int(tok)
                for r2, other in enumerate(rows):  # a line holding exactly v tokens
                    if r2 != r and len(other) == v:
                        for j in reversed(range(v)):
                            yield r, c, ("tok", r2, j)
                if len(row) - c - 1 == v:  # v tokens trailing on the same line
                    for j in reversed(range(c + 1, len(row))):
                        yield r, c, ("tok", r, j)
                if len(rows) - r - 1 == v:  # v rows following
                    for j in reversed(range(r + 1, len(rows))):
                        yield r, c, ("row", j, 0)

    progress = True
    while progress:
        progress = False
        for r, c, (kind, r2, j) in candidates(rows):
            cand = copy.deepcopy(rows)
            cand[r][c] = str(int(rows[r][c]) - 1)
            if kind == "tok":
                del cand[r2][j]
            else:
                del cand[r2]
            if test(cand):
                rows[:] = cand
                progress = True
                break
    return rows


def _render(rows: list[list[str]]) -> str:
    return "\n".join(" ".join(r) for r in rows if r) + "\n"


def shrink(text: str, still_fails: Pred, max_tests: int = 2000) -> tuple[str, int]:
    """Minimise `text`. Returns (minimal_input, predicate_evaluations)."""
    cache: dict[str, bool] = {}
    calls = 0

    def check(candidate: str) -> bool:
        nonlocal calls
        if candidate not in cache:
            if calls >= max_tests:
                raise BudgetExceeded
            calls += 1
            cache[candidate] = still_fails(candidate)
        return cache[candidate]

    try:
        # 1) drop whole lines
        lines = ddmin(text.splitlines(), lambda ls: check("\n".join(ls) + "\n"))
        # 2) drop individual tokens (keeps line structure)
        flat = [(r, tok) for r, ln in enumerate(lines) for tok in ln.split()]

        def rebuild(sel: list) -> list[list[str]]:
            rows: dict[int, list[str]] = {}
            for r, tok in sel:
                rows.setdefault(r, []).append(tok)
            return [rows[k] for k in sorted(rows)]

        flat = ddmin(flat, lambda s: check(_render(rebuild(s))))
        # 3) structure-aware reduction + number simplification, to a fixpoint
        rows = rebuild(flat)
        t = lambda rs: check(_render(rs))  # noqa: E731
        while True:
            before = _render(rows)
            _count_aware(rows, t)
            _simplify_ints(rows, t)
            if _render(rows) == before:
                break
    except BudgetExceeded:
        pass
    # return the smallest candidate that was actually verified to fail
    verified = [k for k, v in cache.items() if v] + [text]
    return min(verified, key=lambda s: (len(s), s)), calls
