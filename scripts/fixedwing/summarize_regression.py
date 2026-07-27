#!/usr/bin/env python3
"""Aggregate repeatable fixed-wing Scenario A acceptance runs."""

from __future__ import annotations

import argparse
import hashlib
import json
import math
import statistics
import time
from pathlib import Path
from typing import Any


METRICS = (
    "mission_duration_wall_s",
    "observation_duration_s",
    "maximum_relative_altitude_m",
    "maximum_airspeed_mps",
    "minimum_normal_airspeed_mps",
    "maximum_bank_deg",
    "touchdown_vertical_speed_down_mps",
    "touchdown_along_runway_m",
    "touchdown_cross_track_m",
    "final_groundspeed_mps",
    "final_along_runway_m",
    "final_cross_track_m",
)

CONSISTENCY_FILES = (
    "mission.waypoints",
    "parameters-overlay.parm",
)


class RegressionError(RuntimeError):
    pass


def sha256_file(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as source:
        for chunk in iter(lambda: source.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def finite_number(value: Any, *, field: str, run_id: str) -> float:
    if isinstance(value, bool):
        raise RegressionError(f"{run_id}: {field} is not numeric")
    try:
        number = float(value)
    except (TypeError, ValueError) as error:
        raise RegressionError(f"{run_id}: {field} is not numeric") from error
    if not math.isfinite(number):
        raise RegressionError(f"{run_id}: {field} is not finite")
    return number


def load_run(run_dir: Path) -> dict[str, Any]:
    summary_path = run_dir / "summary.json"
    if not summary_path.is_file():
        raise RegressionError(f"Missing summary: {summary_path}")
    try:
        summary = json.loads(summary_path.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as error:
        raise RegressionError(f"Invalid summary: {summary_path}") from error

    run_id = str(summary.get("runtime", {}).get("run_id") or run_dir.name)
    if summary.get("status") != "PASS":
        raise RegressionError(f"{run_id}: status is not PASS")
    if summary.get("scope") != "scenario-a":
        raise RegressionError(f"{run_id}: scope is not scenario-a")
    if summary.get("failure_reasons"):
        raise RegressionError(f"{run_id}: failure_reasons is not empty")

    hashes: dict[str, str] = {}
    for filename in CONSISTENCY_FILES:
        path = run_dir / filename
        if not path.is_file():
            raise RegressionError(f"{run_id}: missing {filename}")
        hashes[filename] = sha256_file(path)

    metrics = {
        field: finite_number(summary.get(field), field=field, run_id=run_id)
        for field in METRICS
    }
    return {
        "run_id": run_id,
        "path": str(run_dir.resolve()),
        "hashes": hashes,
        "runtime": summary.get("runtime", {}),
        "metrics": metrics,
    }


def aggregate_runs(run_dirs: list[Path], minimum_runs: int = 3) -> dict[str, Any]:
    if len(run_dirs) < minimum_runs:
        raise RegressionError(
            f"At least {minimum_runs} runs are required; received {len(run_dirs)}"
        )
    runs = [load_run(path) for path in run_dirs]

    consistency: dict[str, dict[str, Any]] = {}
    failures: list[str] = []
    for filename in CONSISTENCY_FILES:
        values = {run["hashes"][filename] for run in runs}
        consistent = len(values) == 1
        consistency[filename] = {
            "consistent": consistent,
            "sha256": next(iter(values)) if consistent else None,
            "observed_sha256": sorted(values),
        }
        if not consistent:
            failures.append(f"{filename} differs between runs")

    metric_summary: dict[str, dict[str, float]] = {}
    for field in METRICS:
        values = [run["metrics"][field] for run in runs]
        metric_summary[field] = {
            "minimum": min(values),
            "maximum": max(values),
            "mean": statistics.fmean(values),
            "population_stddev": statistics.pstdev(values),
            "range": max(values) - min(values),
        }

    commits_by_component: dict[str, list[str]] = {}
    for component in ("airsim", "ardupilot", "jsbsim"):
        values = sorted(
            {
                str(run["runtime"].get("commits", {}).get(component, "unknown"))
                for run in runs
            }
        )
        commits_by_component[component] = values
        if len(values) != 1 or values == ["unknown"]:
            failures.append(f"{component} commit is not identical and known")

    return {
        "status": "PASS" if not failures else "FAIL",
        "scope": "scenario-a-three-run-regression",
        "run_count": len(runs),
        "minimum_required_runs": minimum_runs,
        "runs": runs,
        "input_consistency": consistency,
        "commits": commits_by_component,
        "metrics": metric_summary,
        "failure_reasons": failures,
    }


def format_number(value: float) -> str:
    return f"{value:.3f}"


def markdown_report(result: dict[str, Any]) -> str:
    lines = [
        "# Fixed-Wing Scenario A Regression Report",
        "",
        f"- Status: **{result['status']}**",
        f"- Run count: {result['run_count']}",
        f"- Required minimum: {result['minimum_required_runs']}",
        "",
        "## Runs",
        "",
        "| Run ID | Mission SHA-256 | Parameter overlay SHA-256 |",
        "| --- | --- | --- |",
    ]
    for run in result["runs"]:
        lines.append(
            f"| {run['run_id']} | "
            f"`{run['hashes']['mission.waypoints']}` | "
            f"`{run['hashes']['parameters-overlay.parm']}` |"
        )

    lines.extend(
        [
            "",
            "## Metric variance",
            "",
            "| Metric | Minimum | Maximum | Mean | Population stddev | Range |",
            "| --- | ---: | ---: | ---: | ---: | ---: |",
        ]
    )
    for field, values in result["metrics"].items():
        lines.append(
            f"| `{field}` | {format_number(values['minimum'])} | "
            f"{format_number(values['maximum'])} | "
            f"{format_number(values['mean'])} | "
            f"{format_number(values['population_stddev'])} | "
            f"{format_number(values['range'])} |"
        )

    lines.extend(["", "## Input and version consistency", ""])
    for filename, state in result["input_consistency"].items():
        marker = "PASS" if state["consistent"] else "FAIL"
        lines.append(f"- {filename}: **{marker}**")
    for component, commits in result["commits"].items():
        marker = "PASS" if len(commits) == 1 and commits != ["unknown"] else "FAIL"
        lines.append(f"- {component} commit: **{marker}** — `{', '.join(commits)}`")

    if result["failure_reasons"]:
        lines.extend(["", "## Failure reasons", ""])
        lines.extend(f"- {reason}" for reason in result["failure_reasons"])
    return "\n".join(lines) + "\n"


def main() -> int:
    repository_root = Path(__file__).resolve().parents[2]
    parser = argparse.ArgumentParser()
    parser.add_argument("run_dirs", nargs="+", type=Path)
    parser.add_argument("--minimum-runs", type=int, default=3)
    parser.add_argument(
        "--output-dir",
        type=Path,
        default=repository_root
        / "artifacts"
        / "regression"
        / time.strftime("%Y%m%dT%H%M%SZ", time.gmtime()),
    )
    args = parser.parse_args()

    try:
        result = aggregate_runs(args.run_dirs, args.minimum_runs)
    except RegressionError as error:
        parser.error(str(error))

    args.output_dir.mkdir(parents=True, exist_ok=True)
    (args.output_dir / "summary.json").write_text(
        json.dumps(result, indent=2) + "\n",
        encoding="utf-8",
    )
    (args.output_dir / "acceptance-report.md").write_text(
        markdown_report(result),
        encoding="utf-8",
    )
    print(json.dumps(result, indent=2))
    return 0 if result["status"] == "PASS" else 2


if __name__ == "__main__":
    raise SystemExit(main())
