#!/usr/bin/env python3
"""Upload/read back the canonical mission and optionally run Scenario A acceptance."""

from __future__ import annotations

import argparse
import csv
import json
import math
import os
import platform
import re
import signal
import shutil
import sys
import time
from dataclasses import dataclass, field
from pathlib import Path
from typing import Any, Iterable

import yaml
from pymavlink import mavutil, mavwp


MAV_MISSION_ACCEPTED = 0
MAV_CMD_NAV_LOITER_TIME = 19
MAV_CMD_NAV_LAND = 21
WGS84_A_M = 6378137.0
WGS84_E2 = 6.69437999014e-3
REQUIRED_TELEMETRY_SAMPLE_COUNTS = {
    "HEARTBEAT": 2,
    "GLOBAL_POSITION_INT": 10,
    "VFR_HUD": 10,
    "ATTITUDE": 10,
}
GEAR_CONTACT_PATTERN = re.compile(
    r"GEAR_CONTACT:\s*"
    r"(?P<time>[+-]?(?:\d+(?:\.\d*)?|\.\d+))\s+seconds:\s*"
    r"(?P<gear>[A-Za-z0-9_-]+)\s+(?P<contact>[01])"
)


class MissionError(RuntimeError):
    pass


def monotonic() -> float:
    return time.monotonic()


def message_is_from_target(message, target_system: int) -> bool:
    try:
        return int(message.get_srcSystem()) == int(target_system)
    except (AttributeError, TypeError, ValueError):
        return False


def is_fixed_wing_autopilot_heartbeat(message) -> bool:
    try:
        return (
            message.get_type() == "HEARTBEAT"
            and int(message.autopilot)
            != mavutil.mavlink.MAV_AUTOPILOT_INVALID
            and int(message.type) == mavutil.mavlink.MAV_TYPE_FIXED_WING
        )
    except (AttributeError, TypeError, ValueError):
        return False


def normalize_statustext(value: Any) -> str:
    if isinstance(value, bytes):
        value = value.decode("utf-8", errors="replace")
    return str(value).rstrip("\x00").strip().casefold()


def is_loiter_completion_status(value: Any) -> bool:
    return normalize_statustext(value) == "loiter time complete"


def wait_message(master, message_types, timeout_s: float):
    deadline = monotonic() + timeout_s
    while monotonic() < deadline:
        message = master.recv_match(type=message_types, blocking=True, timeout=0.5)
        if message is not None and message_is_from_target(
            message,
            master.target_system,
        ):
            return message
    expected = ", ".join(message_types) if isinstance(message_types, list) else str(message_types)
    raise MissionError(f"Timed out waiting for {expected}")


def drain(master, duration_s: float = 0.25) -> None:
    deadline = monotonic() + duration_s
    while monotonic() < deadline:
        if master.recv_match(blocking=False) is None:
            time.sleep(0.01)


def load_waypoints(path: Path) -> mavwp.MAVWPLoader:
    loader = mavwp.MAVWPLoader()
    if not loader.load(str(path)):
        raise MissionError(f"Could not load mission: {path}")
    if loader.count() < 2:
        raise MissionError("Mission contains fewer than two items")
    return loader


def send_requested_item(master, item) -> None:
    target_system = master.target_system
    target_component = master.target_component
    # ArduPilot's MissionItemProtocol currently emits MISSION_REQUEST but its
    # own source warns that the GCS should answer with MISSION_ITEM_INT. Using
    # the integer form prevents float32 longitude quantization at ~149 degrees.
    master.mav.mission_item_int_send(
        target_system,
        target_component,
        item.seq,
        item.frame,
        item.command,
        item.current,
        item.autocontinue,
        item.param1,
        item.param2,
        item.param3,
        item.param4,
        int(round(item.x * 1.0e7)),
        int(round(item.y * 1.0e7)),
        item.z,
    )


def upload_mission(master, loader: mavwp.MAVWPLoader, timeout_s: float = 30.0) -> None:
    drain(master)
    master.mav.mission_clear_all_send(master.target_system, master.target_component)
    try:
        wait_message(master, "MISSION_ACK", 3.0)
    except MissionError:
        pass
    drain(master)

    master.mav.mission_count_send(master.target_system, master.target_component, loader.count())
    deadline = monotonic() + timeout_s
    sent_sequences: set[int] = set()
    while monotonic() < deadline:
        message = master.recv_match(
            type=["MISSION_REQUEST", "MISSION_REQUEST_INT", "MISSION_ACK"],
            blocking=True,
            timeout=1.0,
        )
        if message is None:
            master.mav.mission_count_send(
                master.target_system,
                master.target_component,
                loader.count(),
            )
            continue
        if not message_is_from_target(message, master.target_system):
            continue
        if message.get_type() == "MISSION_ACK":
            if int(message.type) != MAV_MISSION_ACCEPTED:
                raise MissionError(f"Mission upload rejected with ACK type {message.type}")
            if len(sent_sequences) != loader.count():
                raise MissionError(
                    f"Mission ACK arrived after {len(sent_sequences)}/{loader.count()} requests"
                )
            return

        sequence = int(message.seq)
        if sequence < 0 or sequence >= loader.count():
            raise MissionError(f"Autopilot requested invalid mission sequence {sequence}")
        send_requested_item(master, loader.wp(sequence))
        sent_sequences.add(sequence)
    raise MissionError("Mission upload did not receive an accepted ACK")


def request_item(master, sequence: int, timeout_s: float = 5.0):
    for _ in range(3):
        master.mav.mission_request_int_send(
            master.target_system,
            master.target_component,
            sequence,
        )
        deadline = monotonic() + timeout_s
        while monotonic() < deadline:
            message = master.recv_match(
                type=["MISSION_ITEM", "MISSION_ITEM_INT"],
                blocking=True,
                timeout=0.5,
            )
            if (
                message is not None
                and message_is_from_target(message, master.target_system)
                and int(message.seq) == sequence
            ):
                return message
    raise MissionError(f"Mission readback timed out at sequence {sequence}")


def normalized_item(message) -> dict[str, Any]:
    is_int = message.get_type() == "MISSION_ITEM_INT"
    return {
        "sequence": int(message.seq),
        "frame": int(message.frame),
        "command": int(message.command),
        "current": int(message.current),
        "autocontinue": int(message.autocontinue),
        "param1": float(message.param1),
        "param2": float(message.param2),
        "param3": float(message.param3),
        "param4": float(message.param4),
        "latitude_deg": float(message.x) * (1.0e-7 if is_int else 1.0),
        "longitude_deg": float(message.y) * (1.0e-7 if is_int else 1.0),
        "altitude_m": float(message.z),
    }


def readback_mission(master, timeout_s: float = 10.0) -> list[dict[str, Any]]:
    drain(master)
    master.mav.mission_request_list_send(master.target_system, master.target_component)
    count_message = wait_message(master, "MISSION_COUNT", timeout_s)
    count = int(count_message.count)
    if count <= 0:
        raise MissionError("Autopilot returned an empty mission")
    return [normalized_item(request_item(master, sequence)) for sequence in range(count)]


def source_items(loader: mavwp.MAVWPLoader) -> list[dict[str, Any]]:
    result = []
    for sequence in range(loader.count()):
        item = loader.wp(sequence)
        result.append(
            {
                "sequence": int(item.seq),
                "frame": int(item.frame),
                "command": int(item.command),
                "current": int(item.current),
                "autocontinue": int(item.autocontinue),
                "param1": float(item.param1),
                "param2": float(item.param2),
                "param3": float(item.param3),
                "param4": float(item.param4),
                "latitude_deg": float(item.x),
                "longitude_deg": float(item.y),
                "altitude_m": float(item.z),
            }
        )
    return result


def expected_readback_items(loader: mavwp.MAVWPLoader) -> list[dict[str, Any]]:
    """Return source items after ArduPilot's documented storage normalization."""
    result = source_items(loader)
    for item in result:
        command = item["command"]
        if command == MAV_CMD_NAV_LOITER_TIME:
            # AP_Mission stores the full 16-bit loiter duration and only the
            # radius direction. ArduPlane uses WP_LOITER_RAD for the magnitude.
            item["param3"] = -1.0 if item["param3"] < 0.0 else 1.0
            item["param4"] = 1.0 if item["param4"] > 0.0 else 0.0
        elif command == MAV_CMD_NAV_LAND:
            # LAND param4 is restored from the stored clockwise/CCW flag.
            item["param4"] = -1.0 if item["param4"] < 0.0 else 1.0
    return result


def compare_missions(
    expected: list[dict[str, Any]],
    actual: list[dict[str, Any]],
) -> list[str]:
    failures: list[str] = []
    if len(expected) != len(actual):
        return [f"Mission count mismatch: expected {len(expected)}, read {len(actual)}"]

    exact_fields = ("sequence", "frame", "command", "autocontinue")
    tolerance_fields = {
        "param1": 1.0e-3,
        "param2": 1.0e-3,
        "param3": 1.0e-3,
        "param4": 1.0e-3,
        # Both transfer directions use MISSION_ITEM_INT. The tolerance covers
        # QGC WPL decimal rounding and geodetic integer conversion.
        "latitude_deg": 5.0e-6,
        "longitude_deg": 5.0e-6,
        "altitude_m": 0.05,
    }
    for expected_item, actual_item in zip(expected, actual):
        sequence = expected_item["sequence"]
        for field_name in exact_fields:
            if expected_item[field_name] != actual_item[field_name]:
                failures.append(
                    f"seq {sequence} {field_name}: "
                    f"{expected_item[field_name]} != {actual_item[field_name]}"
                )
        for field_name, tolerance in tolerance_fields.items():
            if sequence == 0 and field_name == "altitude_m":
                # Sequence zero is the live EKF home, including the JSBSim
                # ground-contact trim offset, rather than an EEPROM mission row.
                tolerance = 1.0
            if abs(expected_item[field_name] - actual_item[field_name]) > tolerance:
                failures.append(
                    f"seq {sequence} {field_name}: "
                    f"{expected_item[field_name]} != {actual_item[field_name]}"
                )
    return failures


def write_readback(path: Path, items: list[dict[str, Any]]) -> None:
    lines = ["QGC WPL 110"]
    for item in items:
        lines.append(
            "\t".join(
                [
                    str(item["sequence"]),
                    str(1 if item["sequence"] == 0 else 0),
                    str(item["frame"]),
                    str(item["command"]),
                    f"{item['param1']:.6f}",
                    f"{item['param2']:.6f}",
                    f"{item['param3']:.6f}",
                    f"{item['param4']:.6f}",
                    f"{item['latitude_deg']:.8f}",
                    f"{item['longitude_deg']:.8f}",
                    f"{item['altitude_m']:.3f}",
                    str(item["autocontinue"]),
                ]
            )
        )
    path.write_text("\n".join(lines) + "\n", encoding="utf-8")


def request_telemetry(master) -> None:
    master.mav.request_data_stream_send(
        master.target_system,
        master.target_component,
        mavutil.mavlink.MAV_DATA_STREAM_ALL,
        10,
        1,
    )


def home_position_matches(
    message,
    expected_latitude_deg: float,
    expected_longitude_deg: float,
    expected_altitude_msl_m: float,
) -> bool:
    try:
        latitude_deg = float(message.latitude) * 1.0e-7
        longitude_deg = float(message.longitude) * 1.0e-7
        altitude_msl_m = float(message.altitude) * 0.001
    except (AttributeError, TypeError, ValueError):
        return False
    return (
        all(
            math.isfinite(value)
            for value in (latitude_deg, longitude_deg, altitude_msl_m)
        )
        and abs(latitude_deg - expected_latitude_deg) <= 5.0e-5
        and abs(longitude_deg - expected_longitude_deg) <= 5.0e-5
        and abs(altitude_msl_m - expected_altitude_msl_m) <= 5.0
    )


def wait_for_home_position(
    master,
    spec: dict[str, Any],
    timeout_s: float = 30.0,
) -> None:
    home = spec["home"]
    deadline = monotonic() + timeout_s
    while monotonic() < deadline:
        message = master.recv_match(
            type="HOME_POSITION",
            blocking=True,
            timeout=0.5,
        )
        if (
            message is not None
            and message_is_from_target(message, master.target_system)
            and home_position_matches(
                message,
                float(home["latitude_deg"]),
                float(home["longitude_deg"]),
                float(home["altitude_msl_m"]),
            )
        ):
            return
    raise MissionError(
        "ArduPlane HOME_POSITION was not ready or did not match the mission home"
    )


def set_mode(master, mode_name: str, timeout_s: float = 10.0) -> None:
    mapping = master.mode_mapping()
    if not mapping or mode_name not in mapping:
        raise MissionError(f"Flight mode {mode_name} is unavailable")
    mode_id = mapping[mode_name]
    master.mav.set_mode_send(
        master.target_system,
        mavutil.mavlink.MAV_MODE_FLAG_CUSTOM_MODE_ENABLED,
        mode_id,
    )
    deadline = monotonic() + timeout_s
    while monotonic() < deadline:
        heartbeat = master.recv_match(type="HEARTBEAT", blocking=True, timeout=0.5)
        if (
            heartbeat is not None
            and message_is_from_target(heartbeat, master.target_system)
            and int(heartbeat.custom_mode) == int(mode_id)
        ):
            return
    raise MissionError(f"Autopilot did not enter {mode_name}")


def arm(master, settle_seconds: float, timeout_s: float = 30.0) -> None:
    settle_deadline = monotonic() + settle_seconds
    while monotonic() < settle_deadline:
        master.recv_match(blocking=True, timeout=0.5)

    deadline = monotonic() + timeout_s
    last_status = ""
    next_request = 0.0
    while monotonic() < deadline:
        now = monotonic()
        if now >= next_request:
            master.mav.command_long_send(
                master.target_system,
                master.target_component,
                mavutil.mavlink.MAV_CMD_COMPONENT_ARM_DISARM,
                0,
                1,
                0,
                0,
                0,
                0,
                0,
                0,
            )
            next_request = now + 5.0
        message = master.recv_match(
            type=["HEARTBEAT", "STATUSTEXT"],
            blocking=True,
            timeout=0.5,
        )
        if message is None:
            continue
        if not message_is_from_target(message, master.target_system):
            continue
        if message.get_type() == "STATUSTEXT":
            last_status = str(message.text)
        else:
            armed_flag = mavutil.mavlink.MAV_MODE_FLAG_SAFETY_ARMED
            if int(message.base_mode) & armed_flag:
                return
    raise MissionError(f"Arming timed out; last status: {last_status or 'none'}")


def local_runway_offsets(
    latitude_deg: float,
    longitude_deg: float,
    home_latitude_deg: float,
    home_longitude_deg: float,
    runway_heading_deg: float,
) -> tuple[float, float]:
    home_latitude_rad = math.radians(home_latitude_deg)
    sin_latitude = math.sin(home_latitude_rad)
    denominator = math.sqrt(1.0 - WGS84_E2 * sin_latitude * sin_latitude)
    prime_vertical_radius_m = WGS84_A_M / denominator
    meridian_radius_m = (
        WGS84_A_M * (1.0 - WGS84_E2) / denominator**3
    )
    north_m = (
        math.radians(latitude_deg - home_latitude_deg) * meridian_radius_m
    )
    east_m = (
        math.radians(longitude_deg - home_longitude_deg)
        * prime_vertical_radius_m
        * math.cos(home_latitude_rad)
    )
    heading = math.radians(runway_heading_deg)
    forward_m = north_m * math.cos(heading) + east_m * math.sin(heading)
    right_m = -north_m * math.sin(heading) + east_m * math.cos(heading)
    return forward_m, right_m


@dataclass(frozen=True)
class MissionProfile:
    loiter_sequence: int
    loiter_duration_s: float
    land_sequence: int


def discover_mission_profile(items: list[dict[str, Any]]) -> MissionProfile:
    loiter_items = [
        item for item in items if int(item["command"]) == MAV_CMD_NAV_LOITER_TIME
    ]
    land_items = [item for item in items if int(item["command"]) == MAV_CMD_NAV_LAND]
    if len(loiter_items) != 1:
        raise MissionError(
            "Scenario A requires exactly one LOITER_TIME item; "
            f"found {len(loiter_items)}"
        )
    if len(land_items) != 1:
        raise MissionError(
            f"Scenario A requires exactly one LAND item; found {len(land_items)}"
        )
    loiter_duration_s = float(loiter_items[0]["param1"])
    if not math.isfinite(loiter_duration_s) or loiter_duration_s <= 0.0:
        raise MissionError("LOITER_TIME duration must be finite and positive")
    loiter_sequence = int(loiter_items[0]["sequence"])
    land_sequence = int(land_items[0]["sequence"])
    if loiter_sequence >= land_sequence:
        raise MissionError("LOITER_TIME must precede LAND")
    return MissionProfile(
        loiter_sequence=loiter_sequence,
        loiter_duration_s=loiter_duration_s,
        land_sequence=land_sequence,
    )


@dataclass(frozen=True)
class PositionSample:
    simulation_time_s: float
    received_wall_time: float
    latitude_deg: float
    longitude_deg: float
    relative_altitude_m: float
    vertical_speed_down_mps: float


@dataclass(frozen=True)
class GearContactEvent:
    simulation_time_s: float
    gear_name: str
    in_contact: bool


@dataclass
class GearContactEvidence:
    log_found: bool = False
    events: list[GearContactEvent] = field(default_factory=list)
    expected_gears: tuple[str, ...] = ()
    main_gears: tuple[str, ...] = ()
    airborne_all_gears_time_s: float | None = None
    post_airborne_contact_times_s: dict[str, float] = field(default_factory=dict)
    first_main_gear_contact_time_s: float | None = None
    all_main_gears_contact_time_s: float | None = None
    all_gears_contact_time_s: float | None = None

    @property
    def airborne_all_gears_seen(self) -> bool:
        return self.airborne_all_gears_time_s is not None

    @property
    def all_main_gears_contact_seen(self) -> bool:
        return (
            bool(self.main_gears)
            and self.all_main_gears_contact_time_s is not None
        )

    @property
    def all_gears_contact_seen(self) -> bool:
        return (
            bool(self.expected_gears)
            and self.all_gears_contact_time_s is not None
        )


def _main_gear_names(gear_names: Iterable[str]) -> tuple[str, ...]:
    names = tuple(sorted(set(gear_names)))
    explicit = tuple(
        name
        for name in names
        if "MLG" in name.upper() or "MAIN" in name.upper()
    )
    if explicit:
        return explicit
    return tuple(
        name
        for name in names
        if "TAIL" not in name.upper() and "NOSE" not in name.upper()
    )


def parse_gear_contact_lines(
    lines: Iterable[str],
    *,
    log_found: bool = True,
    touchdown_not_before_s: float | None = None,
) -> GearContactEvidence:
    events: list[GearContactEvent] = []
    for line in lines:
        match = GEAR_CONTACT_PATTERN.search(line)
        if match is None:
            continue
        simulation_time_s = float(match.group("time"))
        if not math.isfinite(simulation_time_s) or simulation_time_s < 0.0:
            continue
        events.append(
            GearContactEvent(
                simulation_time_s=simulation_time_s,
                gear_name=match.group("gear"),
                in_contact=match.group("contact") == "1",
            )
        )

    evidence = GearContactEvidence(log_found=log_found, events=events)
    initial_contact_gears: set[str] = set()
    gear_state: dict[str, bool] = {}
    airborne = False

    for event in events:
        gear_state[event.gear_name] = event.in_contact
        if not airborne:
            if event.in_contact:
                initial_contact_gears.add(event.gear_name)
            if (
                len(initial_contact_gears) >= 2
                and all(not gear_state.get(name, False) for name in initial_contact_gears)
            ):
                airborne = True
                evidence.expected_gears = tuple(sorted(initial_contact_gears))
                evidence.main_gears = _main_gear_names(initial_contact_gears)
                evidence.airborne_all_gears_time_s = event.simulation_time_s
            continue

        contact_is_in_landing_window = (
            touchdown_not_before_s is None
            or event.simulation_time_s >= touchdown_not_before_s
        )
        if event.in_contact and contact_is_in_landing_window:
            evidence.post_airborne_contact_times_s.setdefault(
                event.gear_name,
                event.simulation_time_s,
            )
            if (
                event.gear_name in evidence.main_gears
                and evidence.first_main_gear_contact_time_s is None
            ):
                evidence.first_main_gear_contact_time_s = event.simulation_time_s
            if (
                evidence.main_gears
                and evidence.all_main_gears_contact_time_s is None
                and all(
                    name in evidence.post_airborne_contact_times_s
                    for name in evidence.main_gears
                )
            ):
                evidence.all_main_gears_contact_time_s = max(
                    evidence.post_airborne_contact_times_s[name]
                    for name in evidence.main_gears
                )
            if (
                evidence.expected_gears
                and evidence.all_gears_contact_time_s is None
                and all(gear_state.get(name, False) for name in evidence.expected_gears)
            ):
                evidence.all_gears_contact_time_s = event.simulation_time_s
    return evidence


def parse_gear_contact_log(
    path: Path,
    *,
    touchdown_not_before_s: float | None = None,
) -> GearContactEvidence:
    if not path.is_file():
        return GearContactEvidence(log_found=False)
    with path.open(encoding="utf-8", errors="replace") as input_file:
        return parse_gear_contact_lines(
            input_file,
            touchdown_not_before_s=touchdown_not_before_s,
        )


def nearest_position_sample(
    samples: list[PositionSample],
    simulation_time_s: float,
) -> PositionSample | None:
    if not math.isfinite(simulation_time_s):
        return None
    eligible = [
        sample
        for sample in samples
        if all(
            math.isfinite(value)
            for value in (
                sample.simulation_time_s,
                sample.received_wall_time,
                sample.latitude_deg,
                sample.longitude_deg,
                sample.relative_altitude_m,
                sample.vertical_speed_down_mps,
            )
        )
    ]
    if not eligible:
        return None
    return min(
        eligible,
        key=lambda sample: (
            abs(sample.simulation_time_s - simulation_time_s),
            0 if sample.simulation_time_s <= simulation_time_s else 1,
            sample.simulation_time_s,
        ),
    )


@dataclass
class FlightMetrics:
    started_wall_time: float = field(default_factory=monotonic)
    finished_wall_time: float | None = None
    loiter_sequence: int | None = None
    land_sequence: int | None = None
    configured_loiter_duration_s: float = 0.0
    armed_seen: bool = False
    disarmed_after_arm_seen: bool = False
    disarmed_wall_time: float | None = None
    takeoff_seen: bool = False
    landing_seen: bool = False
    loiter_time_complete_seen: bool = False
    latest_boot_s: float = 0.0
    land_sequence_start_boot_s: float | None = None
    current_sequence: int = 0
    seen_sequences: set[int] = field(default_factory=set)
    maximum_relative_altitude_m: float = float("-inf")
    maximum_airspeed_mps: float = float("-inf")
    minimum_normal_airspeed_mps: float = float("inf")
    maximum_groundspeed_mps: float = float("-inf")
    maximum_bank_deg: float = float("-inf")
    touchdown_vertical_speed_mps: float | None = None
    touchdown_simulation_time_s: float | None = None
    touchdown_telemetry_delta_s: float | None = None
    touchdown_along_runway_m: float | None = None
    final_groundspeed_mps: float | None = None
    touchdown_cross_track_m: float | None = None
    final_along_runway_m: float | None = None
    final_cross_track_m: float | None = None
    final_position_after_disarm: bool = False
    gear_contact_evidence: GearContactEvidence | None = None
    position_samples: list[PositionSample] = field(default_factory=list)
    valid_sample_counts: dict[str, int] = field(default_factory=dict)
    invalid_sample_counts: dict[str, int] = field(default_factory=dict)
    last_valid_wall_times: dict[str, float] = field(default_factory=dict)
    telemetry_stale_types: set[str] = field(default_factory=set)
    ignored_source_messages: int = 0
    unexpected_modes: list[str] = field(default_factory=list)
    sustained_stop_seen: bool = False
    stop_hold_started_simulation_time_s: float | None = None
    stop_hold_duration_s: float = 0.0
    last_groundspeed_simulation_time_s: float | None = None
    termination_reason: str = "not_started"
    latest: dict[str, Any] = field(default_factory=dict)
    rows: list[dict[str, Any]] = field(default_factory=list)
    status_text: list[str] = field(default_factory=list)
    stop_requested: bool = False

    @property
    def observation_duration_s(self) -> float:
        if not self.loiter_time_complete_seen:
            return 0.0
        return self.configured_loiter_duration_s


def record_valid_sample(
    metrics: FlightMetrics,
    message_type: str,
    wall_time: float,
) -> None:
    metrics.valid_sample_counts[message_type] = (
        metrics.valid_sample_counts.get(message_type, 0) + 1
    )
    metrics.last_valid_wall_times[message_type] = wall_time


def record_invalid_sample(metrics: FlightMetrics, message_type: str) -> None:
    metrics.invalid_sample_counts[message_type] = (
        metrics.invalid_sample_counts.get(message_type, 0) + 1
    )


def update_stop_hold(
    metrics: FlightMetrics,
    groundspeed_mps: float,
    simulation_time_s: float,
    *,
    threshold_mps: float,
    hold_s: float,
    maximum_sample_gap_s: float,
) -> None:
    previous_sample_time_s = metrics.last_groundspeed_simulation_time_s
    metrics.final_groundspeed_mps = groundspeed_mps
    if groundspeed_mps > threshold_mps:
        metrics.last_groundspeed_simulation_time_s = simulation_time_s
        metrics.stop_hold_started_simulation_time_s = None
        metrics.stop_hold_duration_s = 0.0
        metrics.sustained_stop_seen = False
        return
    if (
        previous_sample_time_s is not None
        and simulation_time_s <= previous_sample_time_s
    ):
        return
    metrics.last_groundspeed_simulation_time_s = simulation_time_s
    if (
        metrics.stop_hold_started_simulation_time_s is None
        or (
            previous_sample_time_s is not None
            and simulation_time_s - previous_sample_time_s > maximum_sample_gap_s
        )
    ):
        metrics.stop_hold_started_simulation_time_s = simulation_time_s
    metrics.stop_hold_duration_s = max(
        0.0,
        simulation_time_s - metrics.stop_hold_started_simulation_time_s,
    )
    metrics.sustained_stop_seen = metrics.stop_hold_duration_s >= hold_s


def update_telemetry_staleness(
    metrics: FlightMetrics,
    wall_time: float,
    stale_timeout_s: float,
) -> None:
    if not metrics.armed_seen:
        return
    for message_type in REQUIRED_TELEMETRY_SAMPLE_COUNTS:
        last_valid = metrics.last_valid_wall_times.get(
            message_type,
            metrics.started_wall_time,
        )
        if wall_time - last_valid > stale_timeout_s:
            metrics.telemetry_stale_types.add(message_type)


def apply_landing_evidence(
    metrics: FlightMetrics,
    evidence: GearContactEvidence,
    spec: dict[str, Any],
) -> None:
    metrics.gear_contact_evidence = evidence
    metrics.landing_seen = (
        evidence.airborne_all_gears_seen
        and evidence.all_main_gears_contact_seen
        and evidence.all_gears_contact_seen
    )
    touchdown_time_s = evidence.first_main_gear_contact_time_s
    if touchdown_time_s is not None:
        metrics.touchdown_simulation_time_s = touchdown_time_s
        sample = nearest_position_sample(metrics.position_samples, touchdown_time_s)
        if sample is not None:
            metrics.touchdown_telemetry_delta_s = abs(
                sample.simulation_time_s - touchdown_time_s
            )
            metrics.touchdown_vertical_speed_mps = sample.vertical_speed_down_mps
            along_m, cross_m = local_runway_offsets(
                sample.latitude_deg,
                sample.longitude_deg,
                float(spec["home"]["latitude_deg"]),
                float(spec["home"]["longitude_deg"]),
                float(spec["runway"]["heading_deg"]),
            )
            metrics.touchdown_along_runway_m = along_m
            metrics.touchdown_cross_track_m = cross_m

    if metrics.position_samples:
        final_sample = metrics.position_samples[-1]
        along_m, cross_m = local_runway_offsets(
            final_sample.latitude_deg,
            final_sample.longitude_deg,
            float(spec["home"]["latitude_deg"]),
            float(spec["home"]["longitude_deg"]),
            float(spec["runway"]["heading_deg"]),
        )
        metrics.final_along_runway_m = along_m
        metrics.final_cross_track_m = cross_m
        metrics.final_position_after_disarm = (
            metrics.disarmed_wall_time is not None
            and final_sample.received_wall_time >= metrics.disarmed_wall_time
        )


def monitor_flight(
    master,
    spec: dict[str, Any],
    timeout_s: float,
    mission_profile: MissionProfile,
) -> FlightMetrics:
    metrics = FlightMetrics(
        loiter_sequence=mission_profile.loiter_sequence,
        land_sequence=mission_profile.land_sequence,
        configured_loiter_duration_s=mission_profile.loiter_duration_s,
        termination_reason="running",
    )
    last_csv_wall = 0.0
    acceptance = spec["acceptance"]
    stale_timeout_s = float(acceptance["telemetry_stale_timeout_s"])
    final_groundspeed_mps = float(acceptance["final_groundspeed_mps"])
    final_groundspeed_hold_s = float(acceptance["final_groundspeed_hold_s"])

    def request_stop(_signum, _frame):
        metrics.stop_requested = True

    previous_sigint = signal.signal(signal.SIGINT, request_stop)
    try:
        while True:
            now = monotonic()
            if metrics.stop_requested:
                metrics.termination_reason = "interrupted"
                break
            if now - metrics.started_wall_time >= timeout_s:
                metrics.termination_reason = "timeout"
                break

            message = master.recv_match(blocking=True, timeout=0.5)
            now = monotonic()
            update_telemetry_staleness(metrics, now, stale_timeout_s)
            if message is None:
                continue
            message_type = message.get_type()
            if message_type == "BAD_DATA":
                continue
            if not message_is_from_target(message, master.target_system):
                metrics.ignored_source_messages += 1
                continue

            if message_type == "HEARTBEAT":
                # pymavlink leaves target_component at zero for a broadcast
                # connection even though ArduPilot's heartbeat comes from
                # MAV_COMP_ID_AUTOPILOT1 (1). Filter by heartbeat identity
                # instead of comparing against that broadcast destination.
                if not is_fixed_wing_autopilot_heartbeat(message):
                    metrics.ignored_source_messages += 1
                    continue
                armed = bool(
                    int(message.base_mode)
                    & mavutil.mavlink.MAV_MODE_FLAG_SAFETY_ARMED
                )
                mode = str(mavutil.mode_string_v10(message)).upper()
                record_valid_sample(metrics, message_type, now)
                metrics.latest["armed"] = armed
                metrics.latest["mode"] = mode
                metrics.armed_seen = metrics.armed_seen or armed
                if metrics.armed_seen and mode != "AUTO":
                    if mode not in metrics.unexpected_modes:
                        metrics.unexpected_modes.append(mode)
                if (
                    metrics.armed_seen
                    and not armed
                    and not metrics.disarmed_after_arm_seen
                ):
                    metrics.disarmed_after_arm_seen = True
                    metrics.disarmed_wall_time = now
                    # The stop hold must be observed after disarm; a pre-disarm
                    # low-speed sample is not sufficient evidence.
                    metrics.stop_hold_started_simulation_time_s = None
                    metrics.stop_hold_duration_s = 0.0
                    metrics.sustained_stop_seen = False
                    metrics.last_groundspeed_simulation_time_s = None
            elif message_type == "MISSION_CURRENT":
                try:
                    metrics.current_sequence = int(message.seq)
                except (TypeError, ValueError):
                    record_invalid_sample(metrics, message_type)
                    continue
                record_valid_sample(metrics, message_type, now)
                metrics.seen_sequences.add(metrics.current_sequence)
                metrics.latest["mission_sequence"] = metrics.current_sequence
                if (
                    metrics.current_sequence == metrics.land_sequence
                    and metrics.land_sequence_start_boot_s is None
                ):
                    metrics.land_sequence_start_boot_s = metrics.latest_boot_s
            elif message_type == "GLOBAL_POSITION_INT":
                values = (
                    float(message.time_boot_ms) * 0.001,
                    float(message.lat) * 1.0e-7,
                    float(message.lon) * 1.0e-7,
                    float(message.relative_alt) * 0.001,
                    float(message.vz) * 0.01,
                )
                if not all(math.isfinite(value) for value in values):
                    record_invalid_sample(metrics, message_type)
                    continue
                if (
                    metrics.position_samples
                    and values[0] < metrics.position_samples[-1].simulation_time_s
                ):
                    record_invalid_sample(metrics, message_type)
                    continue
                (
                    metrics.latest_boot_s,
                    latitude_deg,
                    longitude_deg,
                    relative_altitude_m,
                    vertical_speed_mps,
                ) = values
                record_valid_sample(metrics, message_type, now)
                metrics.latest.update(
                    {
                        "simulation_time_s": metrics.latest_boot_s,
                        "latitude_deg": latitude_deg,
                        "longitude_deg": longitude_deg,
                        "relative_altitude_m": relative_altitude_m,
                        "vertical_speed_down_mps": vertical_speed_mps,
                    }
                )
                metrics.position_samples.append(
                    PositionSample(
                        simulation_time_s=metrics.latest_boot_s,
                        received_wall_time=now,
                        latitude_deg=latitude_deg,
                        longitude_deg=longitude_deg,
                        relative_altitude_m=relative_altitude_m,
                        vertical_speed_down_mps=vertical_speed_mps,
                    )
                )
                metrics.maximum_relative_altitude_m = max(
                    metrics.maximum_relative_altitude_m,
                    relative_altitude_m,
                )
                metrics.takeoff_seen = metrics.takeoff_seen or relative_altitude_m >= 15.0
            elif message_type == "VFR_HUD":
                values = (
                    float(message.airspeed),
                    float(message.groundspeed),
                    float(message.heading),
                    float(message.throttle),
                    float(message.climb),
                )
                if not all(math.isfinite(value) for value in values):
                    record_invalid_sample(metrics, message_type)
                    continue
                airspeed, groundspeed, heading, throttle, climb = values
                record_valid_sample(metrics, message_type, now)
                metrics.latest.update(
                    {
                        "airspeed_mps": airspeed,
                        "groundspeed_mps": groundspeed,
                        "heading_deg": heading,
                        "throttle_percent": throttle,
                        "climb_mps": climb,
                    }
                )
                metrics.maximum_airspeed_mps = max(metrics.maximum_airspeed_mps, airspeed)
                metrics.maximum_groundspeed_mps = max(
                    metrics.maximum_groundspeed_mps,
                    groundspeed,
                )
                if (
                    metrics.takeoff_seen
                    and metrics.land_sequence is not None
                    and metrics.current_sequence < metrics.land_sequence
                ):
                    metrics.minimum_normal_airspeed_mps = min(
                        metrics.minimum_normal_airspeed_mps,
                        airspeed,
                    )
                if (
                    metrics.land_sequence is not None
                    and metrics.current_sequence >= metrics.land_sequence
                ):
                    metrics.final_groundspeed_mps = groundspeed
                if metrics.disarmed_after_arm_seen:
                    update_stop_hold(
                        metrics,
                        groundspeed,
                        metrics.latest_boot_s,
                        threshold_mps=final_groundspeed_mps,
                        hold_s=final_groundspeed_hold_s,
                        maximum_sample_gap_s=stale_timeout_s,
                    )
                    if metrics.sustained_stop_seen:
                        if (
                            metrics.land_sequence is not None
                            and metrics.current_sequence >= metrics.land_sequence
                        ):
                            metrics.termination_reason = (
                                "completed_disarmed_stopped"
                            )
                        else:
                            metrics.termination_reason = (
                                "disarmed_stopped_before_land"
                            )
                        break
            elif message_type == "ATTITUDE":
                values = (
                    math.degrees(float(message.roll)),
                    math.degrees(float(message.pitch)),
                    math.degrees(float(message.yaw)),
                )
                if not all(math.isfinite(value) for value in values):
                    record_invalid_sample(metrics, message_type)
                    continue
                roll_deg, pitch_deg, yaw_deg = values
                record_valid_sample(metrics, message_type, now)
                bank_deg = abs(roll_deg)
                metrics.maximum_bank_deg = max(metrics.maximum_bank_deg, bank_deg)
                metrics.latest.update(
                    {
                        "roll_deg": roll_deg,
                        "pitch_deg": pitch_deg,
                        "yaw_deg": yaw_deg,
                    }
                )
            elif message_type == "STATUSTEXT":
                text = str(message.text)
                record_valid_sample(metrics, message_type, now)
                metrics.status_text.append(text)
                metrics.status_text = metrics.status_text[-100:]
                if (
                    is_loiter_completion_status(message.text)
                    and metrics.loiter_sequence in metrics.seen_sequences
                    and metrics.land_sequence not in metrics.seen_sequences
                ):
                    metrics.loiter_time_complete_seen = True

            if now - last_csv_wall >= 0.2 and metrics.latest:
                row = {"wall_elapsed_s": now - metrics.started_wall_time}
                row.update(metrics.latest)
                metrics.rows.append(row)
                last_csv_wall = now
    finally:
        signal.signal(signal.SIGINT, previous_sigint)

    metrics.finished_wall_time = monotonic()
    update_telemetry_staleness(
        metrics,
        metrics.finished_wall_time,
        stale_timeout_s,
    )
    if metrics.termination_reason == "running":
        metrics.termination_reason = "monitor_ended"
    return metrics


def finite_or_none(value: float | None) -> float | None:
    if value is None or not math.isfinite(value):
        return None
    return value


def evaluate(metrics: FlightMetrics, spec: dict[str, Any]) -> list[str]:
    acceptance = spec["acceptance"]
    failures: list[str] = []
    runway_length_m = float(spec["runway"]["required_length_m"])
    touchdown_cross_track_limit_m = float(acceptance["touchdown_cross_track_m"])
    final_cross_track_limit_m = float(acceptance["final_cross_track_m"])
    telemetry_final_max_age_s = float(acceptance["telemetry_final_max_age_s"])
    touchdown_vertical_speed_minimum_mps = float(
        acceptance["touchdown_vertical_speed_minimum_mps"]
    )
    touchdown_vertical_speed_maximum_mps = float(
        acceptance["touchdown_vertical_speed_mps"]
    )
    if (
        touchdown_vertical_speed_minimum_mps
        > touchdown_vertical_speed_maximum_mps
    ):
        failures.append(
            "Touchdown vertical-speed acceptance bounds are reversed"
        )

    if metrics.termination_reason != "completed_disarmed_stopped":
        failures.append(
            f"Run termination was {metrics.termination_reason}, not "
            "completed_disarmed_stopped"
        )
    if metrics.unexpected_modes:
        failures.append(
            "Unexpected post-arm flight mode(s): "
            + ", ".join(metrics.unexpected_modes)
        )
    if not metrics.armed_seen:
        failures.append("Armed state was never observed")
    if not metrics.disarmed_after_arm_seen:
        failures.append("Post-flight disarm was not observed")
    if not metrics.takeoff_seen:
        failures.append("Takeoff altitude gate was not reached")
    if (
        metrics.configured_loiter_duration_s
        < float(acceptance["observation_minimum_s"])
    ):
        failures.append(
            f"Configured LOITER_TIME {metrics.configured_loiter_duration_s:.1f}s "
            f"is below {acceptance['observation_minimum_s']}s"
        )
    if metrics.loiter_sequence not in metrics.seen_sequences:
        failures.append("LOITER_TIME mission sequence was not observed")
    if not metrics.loiter_time_complete_seen:
        failures.append(
            "ArduPlane 'Loiter time complete' STATUSTEXT proof was not observed"
        )
    if metrics.land_sequence not in metrics.seen_sequences:
        failures.append("LAND mission sequence was not observed")

    evidence = metrics.gear_contact_evidence
    if evidence is None or not evidence.log_found:
        failures.append("JSBSim sitl.log gear-contact evidence is unavailable")
    else:
        if not evidence.events:
            failures.append("No JSBSim GEAR_CONTACT events were parsed")
        if not evidence.airborne_all_gears_seen:
            failures.append("JSBSim did not prove all-gear airborne state")
        if not evidence.all_main_gears_contact_seen:
            failures.append("Post-flight contact was not observed for all main gears")
        if not evidence.all_gears_contact_seen:
            failures.append("Post-flight all-gear contact was not observed")
    if not metrics.landing_seen:
        failures.append("Physical JSBSim landing evidence was not complete")

    for message_type, minimum_count in REQUIRED_TELEMETRY_SAMPLE_COUNTS.items():
        count = metrics.valid_sample_counts.get(message_type, 0)
        if count < minimum_count:
            failures.append(
                f"{message_type} has {count} valid samples; "
                f"at least {minimum_count} are required"
            )
        last_valid = metrics.last_valid_wall_times.get(message_type)
        if metrics.finished_wall_time is None or last_valid is None:
            failures.append(f"{message_type} final freshness cannot be established")
        else:
            age_s = metrics.finished_wall_time - last_valid
            if age_s > telemetry_final_max_age_s:
                failures.append(
                    f"{message_type} final sample age {age_s:.2f}s exceeds "
                    f"{telemetry_final_max_age_s:.2f}s"
                )
    if metrics.telemetry_stale_types:
        failures.append(
            "Telemetry became stale during flight: "
            + ", ".join(sorted(metrics.telemetry_stale_types))
        )
    for message_type, count in sorted(metrics.invalid_sample_counts.items()):
        if count:
            failures.append(
                f"{message_type} contained {count} non-finite or invalid sample(s)"
            )

    if not math.isfinite(metrics.maximum_bank_deg):
        failures.append("Maximum bank could not be established from finite telemetry")
    elif metrics.maximum_bank_deg > float(acceptance["maximum_bank_deg"]):
        failures.append(
            f"Maximum bank {metrics.maximum_bank_deg:.1f}deg exceeds "
            f"{acceptance['maximum_bank_deg']}deg"
        )
    if not math.isfinite(metrics.minimum_normal_airspeed_mps):
        failures.append("Minimum normal-flight airspeed was not observed")
    elif (
        metrics.minimum_normal_airspeed_mps
        < float(acceptance["minimum_normal_flight_airspeed_mps"])
    ):
        failures.append(
            f"Minimum normal-flight airspeed {metrics.minimum_normal_airspeed_mps:.1f}m/s "
            "is below the acceptance floor"
        )
    if not math.isfinite(metrics.maximum_airspeed_mps):
        failures.append("Maximum airspeed was not observed")
    elif metrics.maximum_airspeed_mps > float(acceptance["maximum_airspeed_mps"]):
        failures.append(
            f"Maximum airspeed {metrics.maximum_airspeed_mps:.1f}m/s exceeds "
            f"{acceptance['maximum_airspeed_mps']}m/s"
        )

    if metrics.touchdown_telemetry_delta_s is None:
        failures.append("Touchdown could not be correlated to position telemetry")
    elif metrics.touchdown_telemetry_delta_s > float(
        acceptance["touchdown_telemetry_max_delta_s"]
    ):
        failures.append(
            f"Touchdown telemetry delta {metrics.touchdown_telemetry_delta_s:.3f}s "
            f"exceeds {acceptance['touchdown_telemetry_max_delta_s']}s"
        )
    if metrics.touchdown_vertical_speed_mps is None or not math.isfinite(
        metrics.touchdown_vertical_speed_mps
    ):
        failures.append("Touchdown vertical speed is unavailable")
    elif (
        metrics.touchdown_vertical_speed_mps
        < touchdown_vertical_speed_minimum_mps
    ):
        failures.append(
            f"Touchdown vertical speed {metrics.touchdown_vertical_speed_mps:.1f}m/s "
            f"is below the down-positive minimum "
            f"{touchdown_vertical_speed_minimum_mps}m/s"
        )
    elif (
        metrics.touchdown_vertical_speed_mps
        > touchdown_vertical_speed_maximum_mps
    ):
        failures.append(
            f"Touchdown vertical speed {metrics.touchdown_vertical_speed_mps:.1f}m/s exceeds "
            f"{touchdown_vertical_speed_maximum_mps}m/s"
        )
    if metrics.touchdown_along_runway_m is None or not math.isfinite(
        metrics.touchdown_along_runway_m
    ):
        failures.append("Touchdown along-runway position is unavailable")
    elif not 0.0 <= metrics.touchdown_along_runway_m <= runway_length_m:
        failures.append(
            f"Touchdown along-runway position {metrics.touchdown_along_runway_m:.1f}m "
            f"is outside [0, {runway_length_m:.1f}]m"
        )
    if metrics.touchdown_cross_track_m is None or not math.isfinite(
        metrics.touchdown_cross_track_m
    ):
        failures.append("Touchdown cross-track position is unavailable")
    elif abs(metrics.touchdown_cross_track_m) > touchdown_cross_track_limit_m:
        failures.append(
            f"Touchdown cross-track {metrics.touchdown_cross_track_m:.1f}m exceeds "
            f"+/-{touchdown_cross_track_limit_m:.1f}m"
        )
    if metrics.final_along_runway_m is None or not math.isfinite(
        metrics.final_along_runway_m
    ):
        failures.append("Final along-runway position is unavailable")
    elif not 0.0 <= metrics.final_along_runway_m <= runway_length_m:
        failures.append(
            f"Final along-runway position {metrics.final_along_runway_m:.1f}m "
            f"is outside [0, {runway_length_m:.1f}]m"
        )
    if metrics.final_cross_track_m is None or not math.isfinite(
        metrics.final_cross_track_m
    ):
        failures.append("Final cross-track position is unavailable")
    elif abs(metrics.final_cross_track_m) > final_cross_track_limit_m:
        failures.append(
            f"Final cross-track {metrics.final_cross_track_m:.1f}m exceeds "
            f"+/-{final_cross_track_limit_m:.1f}m"
        )
    if not metrics.final_position_after_disarm:
        failures.append("Final runway position was not sampled after disarm")
    if not metrics.sustained_stop_seen:
        failures.append("Sustained post-disarm stop was not observed")
    if metrics.stop_hold_duration_s < float(acceptance["final_groundspeed_hold_s"]):
        failures.append(
            f"Final groundspeed hold {metrics.stop_hold_duration_s:.1f}s is below "
            f"{acceptance['final_groundspeed_hold_s']}s"
        )
    if metrics.final_groundspeed_mps is None or not math.isfinite(
        metrics.final_groundspeed_mps
    ):
        failures.append("Final groundspeed is unavailable")
    elif metrics.final_groundspeed_mps > float(acceptance["final_groundspeed_mps"]):
        failures.append("Aircraft did not reach the final groundspeed gate")
    return failures


def write_csv(path: Path, rows: list[dict[str, Any]]) -> None:
    field_names: list[str] = []
    for row in rows:
        for key in row:
            if key not in field_names:
                field_names.append(key)
    with path.open("w", newline="", encoding="utf-8") as output:
        writer = csv.DictWriter(output, fieldnames=field_names)
        writer.writeheader()
        writer.writerows(rows)


def default_run_dir(repository_root: Path) -> Path:
    runtime_root = Path(os.environ.get("XDG_RUNTIME_DIR", "/tmp"))
    current = runtime_root / f"airsim-fixedwing-{os.getuid()}" / "current-run"
    if current.is_symlink():
        return current.resolve()
    run_dir = repository_root / "artifacts" / "runs" / time.strftime(
        "%Y%m%dT%H%M%SZ",
        time.gmtime(),
    )
    run_dir.mkdir(parents=True, exist_ok=True)
    return run_dir


def flush_telemetry_log(master) -> None:
    logfile = getattr(master, "logfile", None)
    if logfile is not None:
        logfile.flush()


def collect_runtime_artifacts(run_dir: Path, master) -> dict[str, Any]:
    flush_telemetry_log(master)
    result: dict[str, Any] = {
        "telemetry_tlog": (run_dir / "telemetry.tlog").is_file(),
        "parameters_param": False,
        "warnings": [],
    }
    parameter_source = run_dir / "sitl" / "mav.parm"
    parameter_destination = run_dir / "parameters.param"
    if parameter_source.is_file():
        try:
            shutil.copy2(parameter_source, parameter_destination)
            result["parameters_param"] = True
        except OSError as error:
            result["warnings"].append(f"Could not snapshot parameters: {error}")
    else:
        result["warnings"].append(
            f"Parameter source is unavailable: {parameter_source}"
        )
    return result


def runtime_metadata(run_dir: Path, spec: dict[str, Any]) -> dict[str, Any]:
    metadata: dict[str, Any] = {
        "run_id": run_dir.name,
        "aircraft_model": spec["aircraft"]["jsbsim_model"],
        "commits": {},
        "versions": {},
    }
    for name in ("airsim", "ardupilot", "jsbsim"):
        path = run_dir / f"{name}.commit"
        if path.is_file():
            metadata["commits"][name] = path.read_text(
                encoding="utf-8",
                errors="replace",
            ).strip()

    sitl_log = run_dir / "sitl.log"
    if sitl_log.is_file():
        text = sitl_log.read_text(encoding="utf-8", errors="replace")
        ardupilot_match = re.search(
            r"ArduPlane\s+V(?P<version>[^\s]+)\s+\((?P<revision>[^)]+)\)",
            text,
        )
        if ardupilot_match is not None:
            metadata["versions"]["ardupilot"] = ardupilot_match.group("version")
            metadata["versions"]["ardupilot_revision"] = ardupilot_match.group(
                "revision"
            )
        jsbsim_match = re.search(
            r"JSBSim Flight Dynamics Model\s+v(?P<version>[^\s]+)",
            text,
        )
        if jsbsim_match is not None:
            metadata["versions"]["jsbsim"] = jsbsim_match.group("version")
    return metadata


def write_run_reports(
    run_dir: Path,
    summary: dict[str, Any],
    *,
    spec_path: Path,
    mission_path: Path,
) -> None:
    runtime = summary.get("runtime", {})
    environment = {
        "run_id": runtime.get("run_id", run_dir.name),
        "generated_utc": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
        "platform": {
            "system": platform.system(),
            "release": platform.release(),
            "machine": platform.machine(),
            "python": platform.python_version(),
        },
        "aircraft_model": runtime.get("aircraft_model"),
        "commits": runtime.get("commits", {}),
        "versions": runtime.get("versions", {}),
        "connection": summary.get("connection"),
        "mission_source": str(mission_path.resolve()),
        "mission_spec": str(spec_path.resolve()),
    }
    (run_dir / "environment.json").write_text(
        json.dumps(environment, indent=2) + "\n",
        encoding="utf-8",
    )

    metric_fields = (
        ("Mission duration (wall)", "mission_duration_wall_s", "s"),
        ("Observation duration", "observation_duration_s", "s"),
        ("Maximum relative altitude", "maximum_relative_altitude_m", "m"),
        ("Maximum airspeed", "maximum_airspeed_mps", "m/s"),
        ("Minimum normal-flight airspeed", "minimum_normal_airspeed_mps", "m/s"),
        ("Maximum bank angle", "maximum_bank_deg", "deg"),
        (
            "Touchdown vertical speed (down-positive)",
            "touchdown_vertical_speed_down_mps",
            "m/s",
        ),
        ("Touchdown runway cross-track", "touchdown_cross_track_m", "m"),
        ("Final groundspeed", "final_groundspeed_mps", "m/s"),
        ("Final runway cross-track", "final_cross_track_m", "m"),
    )
    report = [
        "# Fixed-Wing Acceptance Report",
        "",
        f"- Run ID: `{environment['run_id']}`",
        f"- Scope: `{summary.get('scope', 'unknown')}`",
        f"- Result: **{summary.get('status', 'UNKNOWN')}**",
        f"- Aircraft: `{runtime.get('aircraft_model', 'unknown')}`",
        "",
        "## Metrics",
        "",
        "| Metric | Value |",
        "| --- | ---: |",
    ]
    for label, metric_field, unit in metric_fields:
        value = summary.get(metric_field)
        if isinstance(value, (int, float)) and not isinstance(value, bool):
            report.append(f"| {label} | {value:.3f} {unit} |")
        elif value is not None:
            report.append(f"| {label} | {value} {unit} |")

    failures = summary.get("failure_reasons", [])
    report.extend(["", "## Acceptance", ""])
    if failures:
        report.extend(f"- FAIL: {failure}" for failure in failures)
    else:
        report.append("- No acceptance failure was reported.")
    (run_dir / "acceptance-report.md").write_text(
        "\n".join(report) + "\n",
        encoding="utf-8",
    )


def main() -> int:
    repository_root = Path(__file__).resolve().parents[2]
    parser = argparse.ArgumentParser()
    parser.add_argument(
        "--connect",
        default="udpin:127.0.0.1:14552",
        help="pymavlink connection string for the dedicated regression output",
    )
    parser.add_argument(
        "--mission",
        type=Path,
        default=repository_root
        / "missions"
        / "mission-planner"
        / "fixedwing_baseline.waypoints",
    )
    parser.add_argument(
        "--spec",
        type=Path,
        default=repository_root / "missions" / "specs" / "fixedwing_baseline.yaml",
    )
    parser.add_argument("--run-dir", type=Path)
    parser.add_argument("--upload-only", action="store_true")
    parser.add_argument("--settle-seconds", type=float, default=20.0)
    parser.add_argument("--timeout-seconds", type=float)
    args = parser.parse_args()

    run_dir = args.run_dir or default_run_dir(repository_root)
    run_dir.mkdir(parents=True, exist_ok=True)
    spec = yaml.safe_load(args.spec.read_text(encoding="utf-8"))
    loader = load_waypoints(args.mission)

    print(f"Connecting to {args.connect}")
    master = mavutil.mavlink_connection(
        args.connect,
        source_system=250,
        source_component=190,
    )
    master.setup_logfile(str(run_dir / "telemetry.tlog"))
    heartbeat = master.wait_heartbeat(timeout=30)
    if heartbeat is None:
        raise MissionError("No ArduPlane heartbeat received")
    print(
        f"Heartbeat: sysid={master.target_system} "
        f"compid={master.target_component} mode={mavutil.mode_string_v10(heartbeat)}"
    )
    request_telemetry(master)
    wait_for_home_position(master, spec)

    upload_mission(master, loader)
    actual_items = readback_mission(master)
    readback_path = run_dir / "mission-readback.waypoints"
    write_readback(readback_path, actual_items)
    roundtrip_failures = compare_missions(
        expected_readback_items(loader),
        actual_items,
    )
    if roundtrip_failures:
        raise MissionError("Mission round-trip mismatch:\n" + "\n".join(roundtrip_failures))
    print(f"Mission upload/readback PASS ({len(actual_items)} items)")

    mission_profile = discover_mission_profile(actual_items)
    observation_minimum_s = float(spec["acceptance"]["observation_minimum_s"])
    if mission_profile.loiter_duration_s < observation_minimum_s:
        raise MissionError(
            f"Mission LOITER_TIME is {mission_profile.loiter_duration_s:.1f}s; "
            f"at least {observation_minimum_s:.1f}s is required"
        )

    if args.upload_only:
        artifact_state = collect_runtime_artifacts(run_dir, master)
        summary = {
            "status": "PASS",
            "scope": "mission-roundtrip",
            "mission_items": len(actual_items),
            "connection": args.connect,
            "mission_profile": {
                "loiter_sequence": mission_profile.loiter_sequence,
                "loiter_duration_s": mission_profile.loiter_duration_s,
                "land_sequence": mission_profile.land_sequence,
            },
            "runtime": runtime_metadata(run_dir, spec),
            "artifacts": artifact_state,
        }
        (run_dir / "summary.json").write_text(
            json.dumps(summary, indent=2) + "\n",
            encoding="utf-8",
        )
        write_run_reports(
            run_dir,
            summary,
            spec_path=args.spec,
            mission_path=args.mission,
        )
        return 0

    set_mode(master, "AUTO")
    arm(master, args.settle_seconds)
    timeout_s = args.timeout_seconds or float(spec["acceptance"]["mission_timeout_s"])
    metrics = monitor_flight(master, spec, timeout_s, mission_profile)
    gear_contact_evidence = parse_gear_contact_log(
        run_dir / "sitl.log",
        touchdown_not_before_s=metrics.land_sequence_start_boot_s,
    )
    apply_landing_evidence(metrics, gear_contact_evidence, spec)
    failures = evaluate(metrics, spec)
    write_csv(run_dir / "telemetry.csv", metrics.rows)
    artifact_state = collect_runtime_artifacts(run_dir, master)

    summary = {
        "status": "PASS" if not failures else "FAIL",
        "scope": "scenario-a",
        "connection": args.connect,
        "runtime": runtime_metadata(run_dir, spec),
        "artifacts": artifact_state,
        "mission_items": len(actual_items),
        "loiter_sequence": mission_profile.loiter_sequence,
        "configured_loiter_duration_s": mission_profile.loiter_duration_s,
        "loiter_time_complete_seen": metrics.loiter_time_complete_seen,
        "land_sequence": mission_profile.land_sequence,
        "mission_sequence_final": metrics.current_sequence,
        "seen_mission_sequences": sorted(metrics.seen_sequences),
        "termination_reason": metrics.termination_reason,
        "mission_duration_wall_s": (
            metrics.finished_wall_time - metrics.started_wall_time
            if metrics.finished_wall_time is not None
            else None
        ),
        "unexpected_modes": metrics.unexpected_modes,
        "armed_seen": metrics.armed_seen,
        "disarmed_after_arm_seen": metrics.disarmed_after_arm_seen,
        "sustained_stop_seen": metrics.sustained_stop_seen,
        "final_groundspeed_hold_s": metrics.stop_hold_duration_s,
        "takeoff_seen": metrics.takeoff_seen,
        "landing_seen": metrics.landing_seen,
        "observation_duration_s": metrics.observation_duration_s,
        "maximum_relative_altitude_m": finite_or_none(
            metrics.maximum_relative_altitude_m
        ),
        "maximum_airspeed_mps": finite_or_none(metrics.maximum_airspeed_mps),
        "minimum_normal_airspeed_mps": finite_or_none(
            metrics.minimum_normal_airspeed_mps
        ),
        "maximum_groundspeed_mps": finite_or_none(
            metrics.maximum_groundspeed_mps
        ),
        "maximum_bank_deg": finite_or_none(metrics.maximum_bank_deg),
        "gear_contact": {
            "log_found": gear_contact_evidence.log_found,
            "event_count": len(gear_contact_evidence.events),
            "expected_gears": list(gear_contact_evidence.expected_gears),
            "main_gears": list(gear_contact_evidence.main_gears),
            "airborne_all_gears_time_s": (
                gear_contact_evidence.airborne_all_gears_time_s
            ),
            "first_main_gear_contact_time_s": (
                gear_contact_evidence.first_main_gear_contact_time_s
            ),
            "all_main_gears_contact_time_s": (
                gear_contact_evidence.all_main_gears_contact_time_s
            ),
            "all_gears_contact_time_s": (
                gear_contact_evidence.all_gears_contact_time_s
            ),
        },
        "touchdown_simulation_time_s": metrics.touchdown_simulation_time_s,
        "touchdown_telemetry_delta_s": metrics.touchdown_telemetry_delta_s,
        "touchdown_vertical_speed_down_mps": metrics.touchdown_vertical_speed_mps,
        "touchdown_along_runway_m": metrics.touchdown_along_runway_m,
        "touchdown_cross_track_m": metrics.touchdown_cross_track_m,
        "final_groundspeed_mps": metrics.final_groundspeed_mps,
        "final_along_runway_m": metrics.final_along_runway_m,
        "final_cross_track_m": metrics.final_cross_track_m,
        "final_position_after_disarm": metrics.final_position_after_disarm,
        "telemetry_valid_sample_counts": metrics.valid_sample_counts,
        "telemetry_invalid_sample_counts": metrics.invalid_sample_counts,
        "telemetry_stale_types": sorted(metrics.telemetry_stale_types),
        "ignored_foreign_source_messages": metrics.ignored_source_messages,
        "failure_reasons": failures,
        "status_text_tail": metrics.status_text[-20:],
    }
    (run_dir / "summary.json").write_text(
        json.dumps(summary, indent=2) + "\n",
        encoding="utf-8",
    )
    write_run_reports(
        run_dir,
        summary,
        spec_path=args.spec,
        mission_path=args.mission,
    )
    print(json.dumps(summary, indent=2))
    return 0 if not failures else 2


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except MissionError as error:
        print(f"ERROR: {error}", file=sys.stderr)
        raise SystemExit(1)
