import json
import shutil
import subprocess
import sys
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
EXAMPLES = ROOT / "examples"


def run_stress(*args):
    return subprocess.run(
        [sys.executable, "-m", "stressforge", *map(str, args)],
        capture_output=True,
        text=True,
        cwd=ROOT,
    )


@pytest.mark.skipif(shutil.which("g++") is None, reason="needs g++")
def test_regression_only_runs_without_generator(tmp_path):
    regression_dir = tmp_path / "regression"
    regression_dir.mkdir()
    (regression_dir / "a.in").write_text("3\n-1 2 -1\n")
    (regression_dir / "b.in").write_text("1\n-4\n")

    result = run_stress(
        EXAMPLES / "sol_ok.cpp",
        EXAMPLES / "brute.cpp",
        "--regression-dir",
        regression_dir,
    )

    assert result.returncode == 0
    assert "PASS: 2 tests passed" in result.stdout


@pytest.mark.skipif(shutil.which("g++") is None, reason="needs g++")
def test_regression_failure_names_input_and_saves_shrunk_case(tmp_path):
    regression_dir = tmp_path / "regression"
    regression_dir.mkdir()
    (regression_dir / "negative.in").write_text("1\n-4\n")
    output_dir = tmp_path / "output"

    result = run_stress(
        EXAMPLES / "sol_buggy.cpp",
        EXAMPLES / "brute.cpp",
        "--regression-dir",
        regression_dir,
        "--validator",
        EXAMPLES / "validator.py",
        "--out",
        output_dir,
    )

    assert result.returncode == 1
    assert "FAIL: WA in negative.in" in result.stdout
    report = json.loads((output_dir / "report.json").read_text())
    assert report["input_file"] == "negative.in"
    assert report["seed"] is None
    assert (output_dir / "min.in").read_text().split() == ["1", "-1"]


@pytest.mark.skipif(shutil.which("g++") is None, reason="needs g++")
def test_regression_inputs_run_before_generated_tests(tmp_path):
    regression_dir = tmp_path / "regression"
    regression_dir.mkdir()
    (regression_dir / "first.in").write_text("1\n-1\n")
    output_dir = tmp_path / "output"

    result = run_stress(
        EXAMPLES / "sol_buggy.cpp",
        EXAMPLES / "brute.cpp",
        EXAMPLES / "gen.cpp",
        "--regression-dir",
        regression_dir,
        "--validator",
        EXAMPLES / "validator.py",
        "--seed",
        "10",
        "--out",
        output_dir,
    )

    assert result.returncode == 1
    assert "FAIL: WA in first.in" in result.stdout
    report = json.loads((output_dir / "report.json").read_text())
    assert report["tests_run"] == 1
    assert report["input_file"] == "first.in"


@pytest.mark.skipif(shutil.which("g++") is None, reason="needs g++")
def test_regression_inputs_combine_with_generated_tests(tmp_path):
    regression_dir = tmp_path / "regression"
    regression_dir.mkdir()
    (regression_dir / "fixed.in").write_text("1\n-4\n")

    result = run_stress(
        EXAMPLES / "sol_ok.cpp",
        EXAMPLES / "brute.cpp",
        EXAMPLES / "gen.cpp",
        "--regression-dir",
        regression_dir,
        "-n",
        "5",
    )

    assert result.returncode == 0
    assert "PASS: 6 tests passed" in result.stdout


def test_regression_directory_must_contain_input_files(tmp_path):
    regression_dir = tmp_path / "empty"
    regression_dir.mkdir()

    result = run_stress(
        "missing-solution.cpp",
        "missing-brute.cpp",
        "--regression-dir",
        regression_dir,
    )

    assert result.returncode == 2
    assert "no .in files found" in result.stderr
