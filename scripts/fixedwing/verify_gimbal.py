#!/usr/bin/env python3
"""Verify ArduPlane gimbal commands without arming the aircraft."""

from __future__ import annotations

import argparse
import json
import math
import os
import time
from dataclasses import dataclass
from pathlib import Path
from typing import Any, Iterable

from pymavlink import mavutil


MOUNT_CONTROL_TARGET = {
    "roll_deg": 10.0,
    "pitch_deg": -20.0,
    "yaw_deg": 25.0,
}
GIMBAL_MANAGER_TARGET = {
    "roll_deg": 0.0,
    "pitch_deg": -60.0,
    "yaw_deg": -35.0,
}
MOUNT_CHANNELS = {
    "yaw": 9,
    "pitch": 10,
    "roll": 11,
}
MOUNT_FUNCTIONS = {
    "yaw": 6,
    "pitch": 7,
    "roll": 8,
}
EXPECTED_PARAMETERS = {
    "MNT1_TYPE": 1.0,
    "MNT1_DEFLT_MODE": 1.0,
    "MNT1_ROLL_MIN": -30.0,
    "MNT1_ROLL_MAX": 30.0,
    "MNT1_PITCH_MIN": -90.0,
    "MNT1_PITCH_MAX": 30.0,
    "MNT1_YAW_MIN": -90.0,
    "MNT1_YAW_MAX": 90.0,
    "MNT1_RETRACT_X": 0.0,
    "MNT1_RETRACT_Y": 0.0,
    "MNT1_RETRACT_Z": 0.0,
    "MNT1_NEUTRAL_X": 0.0,
    "MNT1_NEUTRAL_Y": -30.0,
    "MNT1_NEUTRAL_Z": 0.0,
    "MNT1_LEAD_RLL": 0.0,
    "MNT1_LEAD_PTCH": 0.0,
    "MNT1_OPTIONS": 0.0,
    "SERVO9_FUNCTION": 6.0,
    "SERVO9_MIN": 1100.0,
    "SERVO9_MAX": 1900.0,
    "SERVO9_TRIM": 1500.0,
    "SERVO9_REVERSED": 0.0,
    "SERVO10_FUNCTION": 7.0,
    "SERVO10_MIN": 1100.0,
    "SERVO10_MAX": 1900.0,
    "SERVO10_TRIM": 1500.0,
    "SERVO10_REVERSED": 0.0,
    "SERVO11_FUNCTION": 8.0,
    "SERVO11_MIN": 1100.0,
    "SERVO11_MAX": 1900.0,
    "SERVO11_TRIM": 1500.0,
    "SERVO11_REVERSED": 0.0,
    "CAM1_TYPE": 0.0,
}


class GimbalIntegrationError(RuntimeError):
    pass


@dataclass(frozen=True)
class CommandStep:
    name: str
    command: int
    params: tuple[float, float, float, float, float, float, float]
    target_angles_deg: dict[str, float]


def monotonic() -> float:
    return time.monotonic()


def normalize_param_id(value: Any) -> str:
    if isinstance(value, bytes):
        value = value.decode("ascii", errors="replace")
    return str(value).rstrip("\x00").strip()


def message_is_from_target(message, target_system: int) -> bool:
    try:
        return int(message.get_srcSystem()) == int(target_system)
    except (AttributeError, TypeError, ValueError):
        return False


def build_mount_control_params(
    *,
    pitch_deg: float,
    roll_deg: float,
    yaw_deg: float,
) -> tuple[float, float, float, float, float, float, float]:
    return (
        pitch_deg,
        roll_deg,
        yaw_deg,
        0.0,
        0.0,
        0.0,
        float(mavutil.mavlink.MAV_MOUNT_MODE_MAVLINK_TARGETING),
    )


def build_gimbal_manager_params(
    *,
    pitch_deg: float,
    yaw_deg: float,
    flags: int = 0,
    gimbal_device_id: int = 1,
) -> tuple[float, float, float, float, float, float, float]:
    return (
        pitch_deg,
        yaw_deg,
        float("nan"),
        float("nan"),
        float(flags),
        0.0,
        float(gimbal_device_id),
    )


def validate_parameters(parameters: dict[str, float]) -> list[str]:
    failures: list[str] = []
    for name, expected in EXPECTED_PARAMETERS.items():
        actual = parameters.get(name)
        if actual is None:
            failures.append(f"Missing parameter: {name}")
        elif not math.isfinite(actual):
            failures.append(f"Non-finite parameter: {name}={actual}")
        elif not math.isclose(actual, expected, abs_tol=1.0e-3):
            failures.append(f"{name}: expected {expected:g}, got {actual:g}")

    assigned_channels = list(MOUNT_CHANNELS.values())
    if len(set(assigned_channels)) != len(assigned_channels):
        failures.append("Mount servo channels are not unique")
    physics_channels = sorted(
        channel for channel in assigned_channels if channel <= 4
    )
    if physics_channels:
        failures.append(
            "Mount uses JSBSim flight-control channel(s): "
            + ", ".join(str(channel) for channel in physics_channels)
        )
    for axis, channel in MOUNT_CHANNELS.items():
        function_name = f"SERVO{channel}_FUNCTION"
        actual_function = parameters.get(function_name)
        if actual_function is not None and not math.isclose(
            actual_function,
            float(MOUNT_FUNCTIONS[axis]),
            abs_tol=1.0e-3,
        ):
            failures.append(
                f"{axis} is not assigned to function {MOUNT_FUNCTIONS[axis]}"
            )
        minimum = parameters.get(f"MNT1_{axis.upper()}_MIN")
        maximum = parameters.get(f"MNT1_{axis.upper()}_MAX")
        if (
            minimum is not None
            and maximum is not None
            and minimum >= maximum
        ):
            failures.append(
                f"Invalid {axis} mount limits: {minimum}..{maximum}"
            )
    return failures


def angle_to_pwm(
    angle_deg: float,
    angle_min_deg: float,
    angle_max_deg: float,
    servo_min_pwm: float,
    servo_max_pwm: float,
    reversed_output: bool,
) -> int:
    if not all(
        math.isfinite(value)
        for value in (
            angle_deg,
            angle_min_deg,
            angle_max_deg,
            servo_min_pwm,
            servo_max_pwm,
        )
    ):
        raise ValueError("Angle-to-PWM inputs must be finite")
    if angle_max_deg <= angle_min_deg:
        raise ValueError("Mount maximum angle must exceed minimum angle")
    if servo_max_pwm <= servo_min_pwm:
        raise ValueError("Servo maximum PWM must exceed minimum PWM")
    fraction = (angle_deg - angle_min_deg) / (angle_max_deg - angle_min_deg)
    fraction = min(1.0, max(0.0, fraction))
    if reversed_output:
        fraction = 1.0 - fraction
    return round(servo_min_pwm + fraction * (servo_max_pwm - servo_min_pwm))


def expected_servo_outputs(
    parameters: dict[str, float],
    target_angles_deg: dict[str, float],
) -> dict[int, int]:
    outputs: dict[int, int] = {}
    for axis, channel in MOUNT_CHANNELS.items():
        outputs[channel] = angle_to_pwm(
            target_angles_deg[f"{axis}_deg"],
            parameters[f"MNT1_{axis.upper()}_MIN"],
            parameters[f"MNT1_{axis.upper()}_MAX"],
            parameters[f"SERVO{channel}_MIN"],
            parameters[f"SERVO{channel}_MAX"],
            bool(round(parameters[f"SERVO{channel}_REVERSED"])),
        )
    return outputs


def stabilized_body_target_angles(
    parameters: dict[str, float],
    target_angles_deg: dict[str, float],
    vehicle_roll_rad: float,
    vehicle_pitch_rad: float,
) -> dict[str, float]:
    """Mirror AP_Mount_Servo earth-to-body roll/pitch stabilization."""
    if not all(
        math.isfinite(value)
        for value in (vehicle_roll_rad, vehicle_pitch_rad)
    ):
        raise ValueError("Vehicle roll and pitch must be finite")

    yaw_deg = min(
        parameters["MNT1_YAW_MAX"],
        max(parameters["MNT1_YAW_MIN"], target_angles_deg["yaw_deg"]),
    )
    rotation_rad = -math.radians(yaw_deg)
    cosine = math.cos(rotation_rad)
    sine = math.sin(rotation_rad)
    rotated_roll_rad = (
        vehicle_roll_rad * cosine - vehicle_pitch_rad * sine
    )
    rotated_pitch_rad = (
        vehicle_roll_rad * sine + vehicle_pitch_rad * cosine
    )
    return {
        "roll_deg": (
            target_angles_deg["roll_deg"] - math.degrees(rotated_roll_rad)
        ),
        "pitch_deg": (
            target_angles_deg["pitch_deg"] - math.degrees(rotated_pitch_rad)
        ),
        "yaw_deg": yaw_deg,
    }


def extract_servo_outputs(
    message,
    channels: Iterable[int] = MOUNT_CHANNELS.values(),
) -> dict[int, int]:
    outputs: dict[int, int] = {}
    for channel in channels:
        field_name = f"servo{channel}_raw"
        if not hasattr(message, field_name):
            raise GimbalIntegrationError(
                "SERVO_OUTPUT_RAW does not contain "
                f"{field_name}; MAVLink 2 is required"
            )
        outputs[channel] = int(getattr(message, field_name))
    return outputs


def servo_outputs_match(
    actual: dict[int, int],
    expected: dict[int, int],
    tolerance_pwm: int,
) -> bool:
    return all(
        channel in actual
        and abs(actual[channel] - expected_pwm) <= tolerance_pwm
        for channel, expected_pwm in expected.items()
    )


def changed_servo_channels(
    before: dict[int, int],
    after: dict[int, int],
    minimum_change_pwm: int,
) -> list[int]:
    return sorted(
        channel
        for channel in set(before) & set(after)
        if abs(after[channel] - before[channel]) >= minimum_change_pwm
    )


def wait_attitude(master, timeout_s: float) -> dict[str, float | int]:
    deadline = monotonic() + timeout_s
    while monotonic() < deadline:
        message = master.recv_match(
            type="ATTITUDE",
            blocking=True,
            timeout=0.5,
        )
        if (
            message is None
            or not message_is_from_target(message, master.target_system)
        ):
            continue
        roll_rad = float(message.roll)
        pitch_rad = float(message.pitch)
        yaw_rad = float(message.yaw)
        if not all(
            math.isfinite(value)
            for value in (roll_rad, pitch_rad, yaw_rad)
        ):
            continue
        return {
            "time_boot_ms": int(message.time_boot_ms),
            "roll_rad": roll_rad,
            "pitch_rad": pitch_rad,
            "yaw_rad": yaw_rad,
            "roll_deg": math.degrees(roll_rad),
            "pitch_deg": math.degrees(pitch_rad),
            "yaw_deg": math.degrees(yaw_rad),
        }
    raise GimbalIntegrationError("Timed out waiting for finite ATTITUDE")


def read_parameters(
    master,
    parameter_names: Iterable[str],
    timeout_s: float,
) -> dict[str, float]:
    requested = set(parameter_names)
    for name in sorted(requested):
        master.mav.param_request_read_send(
            master.target_system,
            master.target_component,
            name.encode("ascii"),
            -1,
        )

    values: dict[str, float] = {}
    deadline = monotonic() + timeout_s
    resend_at = monotonic() + 2.0
    while monotonic() < deadline and set(values) != requested:
        message = master.recv_match(
            type="PARAM_VALUE",
            blocking=True,
            timeout=0.5,
        )
        if (
            message is not None
            and message_is_from_target(message, master.target_system)
        ):
            name = normalize_param_id(message.param_id)
            if name in requested:
                values[name] = float(message.param_value)
        if monotonic() >= resend_at:
            for name in sorted(requested - values.keys()):
                master.mav.param_request_read_send(
                    master.target_system,
                    master.target_component,
                    name.encode("ascii"),
                    -1,
                )
            resend_at = monotonic() + 2.0
    return values


def wait_servo_outputs(
    master,
    timeout_s: float,
    *,
    expected: dict[int, int] | None = None,
    tolerance_pwm: int = 25,
) -> dict[int, int]:
    deadline = monotonic() + timeout_s
    last_outputs: dict[int, int] | None = None
    while monotonic() < deadline:
        message = master.recv_match(
            type="SERVO_OUTPUT_RAW",
            blocking=True,
            timeout=0.5,
        )
        if (
            message is None
            or not message_is_from_target(message, master.target_system)
            or int(message.port) != 0
        ):
            continue
        last_outputs = extract_servo_outputs(message)
        if expected is None:
            if all(value >= 800 for value in last_outputs.values()):
                return last_outputs
        elif servo_outputs_match(last_outputs, expected, tolerance_pwm):
            return last_outputs
    expectation = (
        expected if expected is not None else "non-zero servo outputs"
    )
    raise GimbalIntegrationError(
        f"Timed out waiting for {expectation}; last={last_outputs}"
    )


def mav_result_name(result: int) -> str:
    result_enum = mavutil.mavlink.enums.get("MAV_RESULT", {}).get(result)
    if result_enum is None:
        return f"MAV_RESULT_{result}"
    return result_enum.name


def send_command_and_wait_ack(
    master,
    command: int,
    params: tuple[float, float, float, float, float, float, float],
    timeout_s: float,
) -> dict[str, Any]:
    while master.recv_match(type="COMMAND_ACK", blocking=False) is not None:
        pass
    master.mav.command_long_send(
        master.target_system,
        master.target_component,
        command,
        0,
        *params,
    )
    deadline = monotonic() + timeout_s
    while monotonic() < deadline:
        message = master.recv_match(
            type="COMMAND_ACK",
            blocking=True,
            timeout=0.5,
        )
        if (
            message is None
            or not message_is_from_target(message, master.target_system)
            or int(message.command) != int(command)
        ):
            continue
        result = int(message.result)
        if result == mavutil.mavlink.MAV_RESULT_IN_PROGRESS:
            continue
        result_name = mav_result_name(result)
        if result != mavutil.mavlink.MAV_RESULT_ACCEPTED:
            raise GimbalIntegrationError(
                f"Command {command} rejected: {result_name}"
            )
        return {
            "command": command,
            "result": result,
            "result_name": result_name,
        }
    raise GimbalIntegrationError(f"Command {command} ACK timed out")


def execute_step(
    master,
    step: CommandStep,
    parameters: dict[str, float],
    previous_outputs: dict[int, int],
    timeout_s: float,
    tolerance_pwm: int,
    minimum_change_pwm: int,
) -> tuple[dict[str, Any], dict[int, int]]:
    vehicle_attitude = wait_attitude(master, timeout_s)
    body_target_angles = stabilized_body_target_angles(
        parameters,
        step.target_angles_deg,
        float(vehicle_attitude["roll_rad"]),
        float(vehicle_attitude["pitch_rad"]),
    )
    expected_outputs = expected_servo_outputs(
        parameters,
        body_target_angles,
    )
    ack = send_command_and_wait_ack(
        master,
        step.command,
        step.params,
        timeout_s,
    )
    observed_outputs = wait_servo_outputs(
        master,
        timeout_s,
        expected=expected_outputs,
        tolerance_pwm=tolerance_pwm,
    )
    changed_channels = changed_servo_channels(
        previous_outputs,
        observed_outputs,
        minimum_change_pwm,
    )
    if not changed_channels:
        raise GimbalIntegrationError(
            f"{step.name} ACKed but did not cause a measurable servo change"
        )
    return (
        {
            "name": step.name,
            "ack": ack,
            "target_angles_deg": step.target_angles_deg,
            "vehicle_attitude_before_command": vehicle_attitude,
            "stabilized_body_target_angles_deg": body_target_angles,
            "expected_servo_pwm": expected_outputs,
            "observed_servo_pwm": observed_outputs,
            "changed_channels": changed_channels,
        },
        observed_outputs,
    )


def current_run_output() -> Path | None:
    runtime_root = Path(os.environ.get("XDG_RUNTIME_DIR", "/tmp"))
    current = runtime_root / f"airsim-fixedwing-{os.getuid()}" / "current-run"
    if current.is_symlink():
        return current.resolve() / "gimbal-integration.json"
    return None


def write_summary(path: Path | None, summary: dict[str, Any]) -> None:
    if path is None:
        return
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(summary, indent=2) + "\n", encoding="utf-8")


def run_integration(args) -> dict[str, Any]:
    master = mavutil.mavlink_connection(
        args.connect,
        source_system=251,
        source_component=191,
    )
    heartbeat = master.wait_heartbeat(timeout=args.timeout_seconds)
    if heartbeat is None:
        raise GimbalIntegrationError("No ArduPlane heartbeat received")
    if int(heartbeat.type) != mavutil.mavlink.MAV_TYPE_FIXED_WING:
        raise GimbalIntegrationError(
            f"Expected fixed-wing heartbeat, got MAV_TYPE {heartbeat.type}"
        )
    armed = bool(
        int(heartbeat.base_mode)
        & mavutil.mavlink.MAV_MODE_FLAG_SAFETY_ARMED
    )
    if armed:
        raise GimbalIntegrationError(
            "Refusing gimbal integration test while aircraft is armed"
        )

    master.mav.request_data_stream_send(
        master.target_system,
        master.target_component,
        mavutil.mavlink.MAV_DATA_STREAM_ALL,
        10,
        1,
    )
    parameters = read_parameters(
        master,
        EXPECTED_PARAMETERS,
        args.timeout_seconds,
    )
    parameter_failures = validate_parameters(parameters)
    if parameter_failures:
        raise GimbalIntegrationError(
            "Mount parameter validation failed:\n"
            + "\n".join(parameter_failures)
        )

    baseline_outputs = wait_servo_outputs(master, args.timeout_seconds)
    steps = [
        CommandStep(
            name="DO_MOUNT_CONTROL",
            command=mavutil.mavlink.MAV_CMD_DO_MOUNT_CONTROL,
            params=build_mount_control_params(
                pitch_deg=MOUNT_CONTROL_TARGET["pitch_deg"],
                roll_deg=MOUNT_CONTROL_TARGET["roll_deg"],
                yaw_deg=MOUNT_CONTROL_TARGET["yaw_deg"],
            ),
            target_angles_deg=MOUNT_CONTROL_TARGET,
        ),
        CommandStep(
            name="DO_GIMBAL_MANAGER_PITCHYAW",
            command=mavutil.mavlink.MAV_CMD_DO_GIMBAL_MANAGER_PITCHYAW,
            params=build_gimbal_manager_params(
                pitch_deg=GIMBAL_MANAGER_TARGET["pitch_deg"],
                yaw_deg=GIMBAL_MANAGER_TARGET["yaw_deg"],
                flags=0,
                gimbal_device_id=1,
            ),
            target_angles_deg=GIMBAL_MANAGER_TARGET,
        ),
    ]

    step_results: list[dict[str, Any]] = []
    previous_outputs = baseline_outputs
    for step in steps:
        result, previous_outputs = execute_step(
            master,
            step,
            parameters,
            previous_outputs,
            args.timeout_seconds,
            args.tolerance_pwm,
            args.minimum_change_pwm,
        )
        step_results.append(result)

    return {
        "status": "PASS",
        "connection": args.connect,
        "target_system": master.target_system,
        "target_component": master.target_component,
        "aircraft_armed": False,
        "parameter_validation": "PASS",
        "parameters": parameters,
        "baseline_servo_pwm": baseline_outputs,
        "steps": step_results,
        "camera_trigger": {
            "configured_type": parameters["CAM1_TYPE"],
            "supported": False,
            "commands_sent": False,
            "note": (
                "CAM1_TYPE=0 creates no AP_Camera backend. "
                "IMAGE_START_CAPTURE fails; DO_SET_CAM_TRIGG_DIST and "
                "broadcast IMAGE_STOP_CAPTURE may ACK without producing a "
                "camera action. UE live video is a "
                "separate transport and does not imply image-trigger support."
            ),
        },
    }


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument(
        "--connect",
        default="udpin:127.0.0.1:14552",
        help="Dedicated post-flight MAVLink endpoint",
    )
    parser.add_argument("--timeout-seconds", type=float, default=12.0)
    parser.add_argument("--tolerance-pwm", type=int, default=25)
    parser.add_argument("--minimum-change-pwm", type=int, default=40)
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()

    output_path = args.output or current_run_output()
    try:
        summary = run_integration(args)
    except GimbalIntegrationError as error:
        summary = {
            "status": "FAIL",
            "connection": args.connect,
            "failure_reason": str(error),
            "camera_trigger": {
                "supported": False,
                "commands_sent": False,
                "note": "CAM1_TYPE=0 does not provide an AP_Camera backend.",
            },
        }
        write_summary(output_path, summary)
        print(json.dumps(summary, indent=2))
        return 2

    write_summary(output_path, summary)
    print(json.dumps(summary, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
