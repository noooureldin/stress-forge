import shutil
import subprocess
import sys
from pathlib import Path

import pytest

from stressforge.checker import tokens_match
from stressforge.shrink import ddmin, shrink

ROOT = Path(__file__).resolve().parent.parent


def test_ddmin_finds_two_required_elements():
    items = list(range(50))
    assert sorted(ddmin(items, lambda s: 7 in s and 31 in s)) == [7, 31]


def test_ddmin_single_element():
    assert ddmin(list(range(100)), lambda s: 42 in s) == [42]


def test_shrink_numbers_and_lines():
    # failure <=> some line contains a number >= 10
    def fails(text):
        return any(int(t) >= 10 for t in text.split())
    small, _ = shrink("1 2 3\n4 55 6\n7 8 9\n", fails)
    assert small.split() == ["10"]


def test_shrink_length_prefixed_input():
    # "n then n numbers"; failing <=> a 7 is present and the format stays valid
    def fails(text):
        tok = text.split()
        return (len(tok) >= 2 and tok[0].isdigit() and int(tok[0]) == len(tok) - 1
                and "7" in tok[1:])
    small, _ = shrink("5\n1 7 3 9 2\n", fails)
    assert small.split() == ["1", "7"]


def test_shrink_respects_budget():
    _, calls = shrink("\n".join(map(str, range(200))) + "\n", lambda s: "150" in s, max_tests=25)
    assert calls <= 25


def test_tokens_match_eps():
    assert tokens_match("1.0000001\n", "1", eps=1e-6)
    assert not tokens_match("1.1", "1", eps=1e-6)
    assert tokens_match("a  b\n", "a b")


@pytest.mark.skipif(shutil.which("g++") is None, reason="needs g++")
def test_end_to_end(tmp_path):
    ex = ROOT / "examples"
    base = [sys.executable, "-m", "stressforge", str(ex / "brute.cpp"), str(ex / "gen.cpp")]
    bad = subprocess.run([sys.executable, "-m", "stressforge", str(ex / "sol_buggy.cpp"),
                          str(ex / "brute.cpp"), str(ex / "gen.cpp"), "-n", "300",
                          "--validator", str(ex / "validator.py"),
                          "-o", str(tmp_path / "bad")], capture_output=True, text=True, cwd=ROOT)
    assert bad.returncode == 1
    assert (tmp_path / "bad" / "min.in").read_text().split() == ["1", "-1"]
    good = subprocess.run([sys.executable, "-m", "stressforge", str(ex / "sol_ok.cpp"),
                           str(ex / "brute.cpp"), str(ex / "gen.cpp"), "-n", "200",
                           "-o", str(tmp_path / "good")], capture_output=True, text=True, cwd=ROOT)
    assert good.returncode == 0
