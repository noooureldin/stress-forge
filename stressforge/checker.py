"""Output comparison: token-wise (with optional float tolerance) or a custom checker."""
from __future__ import annotations

import tempfile
from pathlib import Path

from .runner import Program


def _tok_equal(a: str, b: str, eps: float) -> bool:
    if a == b:
        return True
    if eps <= 0:
        return False
    try:
        x, y = float(a), float(b)
    except ValueError:
        return False
    return abs(x - y) <= eps * max(1.0, abs(y))


def tokens_match(got: str, want: str, eps: float = 0.0) -> bool:
    g, w = got.split(), want.split()
    return len(g) == len(w) and all(_tok_equal(a, b, eps) for a, b in zip(g, w))


class Checker:
    """Default: whitespace-insensitive compare.
    Custom: executable called as `chk <input> <sol_output> <brute_output>`,
    exit code 0 means accepted (use this when several answers are valid)."""

    def __init__(self, program: Program | None = None, eps: float = 0.0):
        self.program, self.eps = program, eps

    def ok(self, inp: str, got: str, want: str) -> bool:
        if self.program is None:
            return tokens_match(got, want, self.eps)
        with tempfile.TemporaryDirectory() as d:
            files = []
            for name, text in (("in", inp), ("got", got), ("want", want)):
                p = Path(d) / name
                p.write_text(text)
                files.append(str(p))
            return self.program.run(args=files, tl=10).status == "OK"
