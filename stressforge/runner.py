"""Compile and run programs under time / memory limits."""
from __future__ import annotations

import hashlib
import os
import subprocess
import sys
import time
from dataclasses import dataclass, field
from pathlib import Path

CPP_EXT = {".cpp", ".cc", ".cxx"}


class CompileError(RuntimeError):
    pass


@dataclass
class Run:
    status: str  # OK | RE | TLE | MLE
    out: str = ""
    err: str = ""
    time: float = 0.0
    rc: int = 0


@dataclass
class Program:
    """Something runnable: a C++ source (compiled), a .py script, or a binary."""

    path: Path
    cmd: list[str] = field(default_factory=list)

    @classmethod
    def prepare(cls, src: str, build_dir: Path, std: str = "c++17",
                flags: str = "-O2") -> "Program":
        p = Path(src)
        if not p.exists():
            raise FileNotFoundError(src)
        if p.suffix in CPP_EXT:
            return cls(p, [str(_compile(p, build_dir, std, flags))])
        if p.suffix == ".py":
            return cls(p, [sys.executable, str(p)])
        return cls(p, [str(p.resolve())])

    def run(self, stdin: str = "", args: list[str] | None = None,
            tl: float = 2.0, ml_mb: int = 0) -> Run:
        preexec = _limits(ml_mb) if ml_mb and os.name == "posix" else None
        t0 = time.perf_counter()
        try:
            cp = subprocess.run(self.cmd + (args or []), input=stdin,
                                capture_output=True, text=True, timeout=tl,
                                preexec_fn=preexec)
        except subprocess.TimeoutExpired:
            return Run("TLE", time=tl, rc=-9)
        dt = time.perf_counter() - t0
        if cp.returncode != 0:
            mle = "bad_alloc" in cp.stderr or "Cannot allocate" in cp.stderr
            return Run("MLE" if mle else "RE", cp.stdout, cp.stderr, dt, cp.returncode)
        return Run("OK", cp.stdout, cp.stderr, dt, 0)


def _limits(ml_mb: int):
    def apply():
        import resource
        lim = ml_mb * 1024 * 1024
        resource.setrlimit(resource.RLIMIT_AS, (lim, lim))
    return apply


def _compile(src: Path, build_dir: Path, std: str, flags: str) -> Path:
    build_dir.mkdir(parents=True, exist_ok=True)
    key = hashlib.sha1(src.read_bytes() + f"{std}{flags}".encode()).hexdigest()[:12]
    exe = build_dir / f"{src.stem}.{key}"
    if exe.exists():  # content-addressed cache
        return exe
    cmd = ["g++", f"-std={std}", *flags.split(), "-o", str(exe), str(src)]
    cp = subprocess.run(cmd, capture_output=True, text=True)
    if cp.returncode != 0:
        raise CompileError(f"{src} failed to compile:\n{cp.stderr}")
    return exe
