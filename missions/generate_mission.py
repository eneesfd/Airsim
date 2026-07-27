#!/usr/bin/env python3
"""Generate and validate Mission Planner QGC WPL 110 missions from local runway geometry."""

from __future__ import annotations

import argparse
import json
import math
from pathlib import Path
from typing import Any

import yaml


WGS84_A_M = 6378137.0
WGS84_E2 = 6.69437999014e-3

MAV_FRAME_GLOBAL = 0
MAV_FRAME_GLOBAL_RELATIVE_ALT = 3

COMMANDS = {
    "WAYPOINT": 16,
    "LOITER_TIME": 19,
    "LAND": 21,
    "TAKEOFF": 22,
    "DO_LAND_START": 189,
}


def runway_to_ned(forward_m: float, right_m: float, heading_deg: float) -> tuple[float, float]:
    """Return north/east offsets for runway-forward/right coordinates."""
    heading_rad = math.radians(heading_deg)
    north_m = forward_m * math.cos(heading_rad) - right_m * math.sin(heading_rad)
    east_m = forward_m * math.sin(heading_rad) + right_m * math.cos(heading_rad)
    return north_m, east_m


def offset_geodetic(
    latitude_deg: float,
    longitude_deg: float,
    north_m: float,
    east_m: float,
) -> tuple[float, float]:
    """Apply a local NED offset using WGS84 meridian and prime-vertical radii."""
    latitude_rad = math.radians(latitude_deg)
    sin_latitude = math.sin(latitude_rad)
    denominator = math.sqrt(1.0 - WGS84_E2 * sin_latitude * sin_latitude)
    prime_vertical_radius_m = WGS84_A_M / denominator
    meridian_radius_m = WGS84_A_M * (1.0 - WGS84_E2) / (denominator**3)

    result_latitude = latitude_rad + north_m / meridian_radius_m
    result_longitude = math.radians(longitude_deg) + east_m / (
        prime_vertical_radius_m * math.cos(latitude_rad)
    )
    return math.degrees(result_latitude), math.degrees(result_longitude)


def _params(item: dict[str, Any], heading_deg: float) -> tuple[float, float, float, float]:
    command = item["command"]
    if command == "TAKEOFF":
        return float(item.get("pitch_deg", 10.0)), 0.0, 0.0, heading_deg
    if command == "LOITER_TIME":
        return float(item["duration_s"]), 0.0, float(item["radius_m"]), 0.0
    return 0.0, 0.0, 0.0, 0.0


def generate_rows(spec: dict[str, Any]) -> list[dict[str, Any]]:
    home = spec["home"]
    runway = spec["runway"]
    latitude = float(home["latitude_deg"])
    longitude = float(home["longitude_deg"])
    altitude_msl = float(home["altitude_msl_m"])
    heading_deg = float(runway["heading_deg"])

    rows: list[dict[str, Any]] = [
        {
            "sequence": 0,
            "current": 1,
            "frame": MAV_FRAME_GLOBAL,
            "command": COMMANDS["WAYPOINT"],
            "params": (0.0, 0.0, 0.0, 0.0),
            "latitude_deg": latitude,
            "longitude_deg": longitude,
            "altitude_m": altitude_msl,
            "autocontinue": 1,
            "name": "HOME",
            "north_m": 0.0,
            "east_m": 0.0,
        }
    ]

    for sequence, item in enumerate(spec["mission"], start=1):
        command_name = str(item["command"]).upper()
        if command_name not in COMMANDS:
            raise ValueError(f"Unsupported mission command: {command_name}")
        north_m, east_m = runway_to_ned(
            float(item["forward_m"]),
            float(item["right_m"]),
            heading_deg,
        )
        item_latitude, item_longitude = offset_geodetic(latitude, longitude, north_m, east_m)
        rows.append(
            {
                "sequence": sequence,
                "current": 0,
                "frame": MAV_FRAME_GLOBAL_RELATIVE_ALT,
                "command": COMMANDS[command_name],
                "params": _params(item, heading_deg),
                "latitude_deg": item_latitude,
                "longitude_deg": item_longitude,
                "altitude_m": float(item["altitude_m"]),
                "autocontinue": 1,
                "name": item["name"],
                "north_m": north_m,
                "east_m": east_m,
            }
        )
    return rows


def validate(spec: dict[str, Any], rows: list[dict[str, Any]]) -> None:
    if [row["sequence"] for row in rows] != list(range(len(rows))):
        raise ValueError("Mission sequence numbers are not contiguous")

    commands = [row["command"] for row in rows]
    required = [
        COMMANDS["TAKEOFF"],
        COMMANDS["LOITER_TIME"],
        COMMANDS["DO_LAND_START"],
        COMMANDS["LAND"],
    ]
    for command in required:
        if command not in commands:
            raise ValueError(f"Required MAVLink command {command} is missing")
    if commands.index(COMMANDS["DO_LAND_START"]) > commands.index(COMMANDS["LAND"]):
        raise ValueError("DO_LAND_START must precede LAND")

    observation = next(item for item in spec["mission"] if item["command"] == "LOITER_TIME")
    acceptance_duration = float(spec["acceptance"]["observation_minimum_s"])
    if float(observation["duration_s"]) < acceptance_duration:
        raise ValueError("Observation loiter is shorter than the acceptance duration")

    final = next(item for item in spec["mission"] if item["name"] == "final_intercept")
    land = next(item for item in spec["mission"] if item["command"] == "LAND")
    lateral_error = abs(float(final["right_m"]) - float(land["right_m"]))
    if lateral_error > 1.0:
        raise ValueError("Final intercept and LAND are not aligned with the runway centreline")
    if float(final["forward_m"]) >= float(land["forward_m"]):
        raise ValueError("Final intercept must be behind the touchdown point")

    envelope = spec["flight_envelope_seed"]
    speed_mps = float(envelope["cruise_speed_mps"])
    bank_rad = math.radians(float(envelope["maximum_bank_deg"]))
    minimum_turn_radius_m = speed_mps**2 / (9.80665 * math.tan(bank_rad))
    if float(observation["radius_m"]) < minimum_turn_radius_m:
        raise ValueError(
            f"Loiter radius {observation['radius_m']} m is smaller than "
            f"the {minimum_turn_radius_m:.1f} m seed minimum turn radius"
        )


def write_waypoints(rows: list[dict[str, Any]], output_path: Path) -> None:
    output_path.parent.mkdir(parents=True, exist_ok=True)
    lines = ["QGC WPL 110"]
    for row in rows:
        param1, param2, param3, param4 = row["params"]
        lines.append(
            "\t".join(
                [
                    str(row["sequence"]),
                    str(row["current"]),
                    str(row["frame"]),
                    str(row["command"]),
                    f"{param1:.6f}",
                    f"{param2:.6f}",
                    f"{param3:.6f}",
                    f"{param4:.6f}",
                    f"{row['latitude_deg']:.8f}",
                    f"{row['longitude_deg']:.8f}",
                    f"{row['altitude_m']:.3f}",
                    str(row["autocontinue"]),
                ]
            )
        )
    output_path.write_text("\n".join(lines) + "\n", encoding="utf-8")


def write_metadata(spec: dict[str, Any], rows: list[dict[str, Any]], output_path: Path) -> None:
    metadata_path = output_path.with_suffix(".metadata.json")
    metadata = {
        "name": spec["name"],
        "home": spec["home"],
        "runway": spec["runway"],
        "aircraft": spec["aircraft"],
        "flight_envelope_seed": spec["flight_envelope_seed"],
        "acceptance": spec["acceptance"],
        "items": rows,
    }
    metadata_path.write_text(json.dumps(metadata, indent=2) + "\n", encoding="utf-8")


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("spec", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--validate-only", action="store_true")
    args = parser.parse_args()

    spec = yaml.safe_load(args.spec.read_text(encoding="utf-8"))
    rows = generate_rows(spec)
    validate(spec, rows)
    if not args.validate_only:
        write_waypoints(rows, args.output)
        write_metadata(spec, rows, args.output)
        print(f"Generated {len(rows)} mission rows: {args.output}")
    else:
        print(f"Mission validation passed: {args.spec}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
