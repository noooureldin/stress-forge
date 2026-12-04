"""Demo validator: exit 0 only for 1 <= n <= 8 and exactly n values in [-5, 5].

Update these checks to match your problem's legal input constraints. The validator
keeps the shrinker from changing a failing input into an invalid test.
"""
import sys

tok = sys.stdin.read().split()
try:
    n = int(tok[0])
    a = list(map(int, tok[1:]))
    ok = 1 <= n <= 8 and len(a) == n and all(-5 <= x <= 5 for x in a)
except (ValueError, IndexError):
    ok = False
sys.exit(0 if ok else 1)
