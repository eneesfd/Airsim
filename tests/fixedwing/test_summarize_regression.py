#!/usr/bin/env python3

import importlib.util
import json
import sys
import tempfile
import unittest
from pathlib import Path


REPOSITORY_ROOT = Path(__file__).resolve().parents[2]
MODULE_PATH = REPOSITORY_ROOT / "scripts" / "fixedwing" / "summarize_regression.py"
SPEC = importlib.util.spec_from_file_location("fixedwing_summarize_regression", MODULE_PATH)
REGRESSION = importlib.util.module_from_spec(SPEC)
assert SPEC.loader is not None
sys.modules[SPEC.name] = REGRESSION
SPEC.loader.exec_module(REGRESSION)


def make_run(root: Path, run_id: str, *, status: str = "PASS", suffix: str = "") -> Path:
    run_dir = root / run_id
    run_dir.mkdir()
    (run_dir / "mission.waypoints").write_text(f"mission{suffix}\n", encoding="utf-8")
    (run_dir / "parameters-overlay.parm").write_text(
        f"parameters{suffix}\n",
        encoding="utf-8",
    )
    summary = {
        "status": status,
        "scope": "scenario-a",
        "failure_reasons": [],
        "runtime": {
            "run_id": run_id,
            "commits": {
                "airsim": "a" * 40,
                "ardupilot": "b" * 40,
                "jsbsim": "c" * 40,
            },
        },
    }
    for index, field in enumerate(REGRESSION.METRICS):
        summary[field] = float(index + 1)
    (run_dir / "summary.json").write_text(
        json.dumps(summary),
        encoding="utf-8",
    )
    return run_dir


class RegressionAggregationTests(unittest.TestCase):
    def test_three_identical_passes_are_aggregated(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            runs = [make_run(root, f"run-{index}") for index in range(3)]
            result = REGRESSION.aggregate_runs(runs)
        self.assertEqual(result["status"], "PASS")
        self.assertEqual(result["run_count"], 3)
        self.assertEqual(
            result["metrics"]["maximum_bank_deg"]["population_stddev"],
            0.0,
        )
        report = REGRESSION.markdown_report(result)
        self.assertIn("# Fixed-Wing Scenario A Regression Report", report)
        self.assertIn("Run count: 3", report)

    def test_input_drift_fails_regression(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            runs = [
                make_run(root, "run-0"),
                make_run(root, "run-1"),
                make_run(root, "run-2", suffix="-drift"),
            ]
            result = REGRESSION.aggregate_runs(runs)
        self.assertEqual(result["status"], "FAIL")
        self.assertIn(
            "mission.waypoints differs between runs",
            result["failure_reasons"],
        )

    def test_failed_run_is_rejected(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            runs = [
                make_run(root, "run-0"),
                make_run(root, "run-1"),
                make_run(root, "run-2", status="FAIL"),
            ]
            with self.assertRaises(REGRESSION.RegressionError):
                REGRESSION.aggregate_runs(runs)

    def test_fewer_than_three_runs_are_rejected(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            runs = [make_run(root, "run-0"), make_run(root, "run-1")]
            with self.assertRaises(REGRESSION.RegressionError):
                REGRESSION.aggregate_runs(runs)


if __name__ == "__main__":
    unittest.main()
