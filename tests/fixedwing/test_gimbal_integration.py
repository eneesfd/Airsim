#!/usr/bin/env python3

import importlib.util
import math
import sys
import unittest
from pathlib import Path


REPOSITORY_ROOT = Path(__file__).resolve().parents[2]
MODULE_PATH = REPOSITORY_ROOT / "scripts" / "fixedwing" / "verify_gimbal.py"
SPEC = importlib.util.spec_from_file_location(
    "fixedwing_verify_gimbal",
    MODULE_PATH,
)
GIMBAL = importlib.util.module_from_spec(SPEC)
assert SPEC.loader is not None
sys.modules[SPEC.name] = GIMBAL
SPEC.loader.exec_module(GIMBAL)


class FakeMessage:
    def __init__(self, source_system=1, **fields):
        self.source_system = source_system
        for name, value in fields.items():
            setattr(self, name, value)

    def get_srcSystem(self):
        return self.source_system


class FakeMav:
    def __init__(self):
        self.commands = []

    def command_long_send(self, *args):
        self.commands.append(args)


class FakeMaster:
    def __init__(self, messages):
        self.target_system = 1
        self.target_component = 1
        self.messages = list(messages)
        self.mav = FakeMav()

    def recv_match(self, type=None, blocking=False, timeout=None):
        if not blocking:
            return None
        if self.messages:
            return self.messages.pop(0)
        return None


def load_overlay_parameters():
    path = REPOSITORY_ROOT / "config" / "fixedwing" / "plane-jsbsim.parm"
    parameters = {}
    for raw_line in path.read_text(encoding="utf-8").splitlines():
        line = raw_line.split("#", 1)[0].strip()
        if not line:
            continue
        name, value = line.split()
        parameters[name] = float(value)
    return parameters


class ParameterConfigurationTests(unittest.TestCase):
    def test_overlay_matches_verified_mount_configuration(self):
        parameters = load_overlay_parameters()
        selected = {
            name: parameters[name]
            for name in GIMBAL.EXPECTED_PARAMETERS
            if name in parameters
        }
        self.assertEqual(GIMBAL.validate_parameters(selected), [])

    def test_mount_channels_do_not_overlap_jsbsim_flight_controls(self):
        self.assertEqual(
            GIMBAL.MOUNT_CHANNELS,
            {"yaw": 9, "pitch": 10, "roll": 11},
        )
        self.assertTrue(
            all(channel > 4 for channel in GIMBAL.MOUNT_CHANNELS.values())
        )
        self.assertEqual(
            GIMBAL.MOUNT_FUNCTIONS,
            {"yaw": 6, "pitch": 7, "roll": 8},
        )

    def test_missing_or_changed_parameter_is_rejected(self):
        parameters = dict(GIMBAL.EXPECTED_PARAMETERS)
        del parameters["MNT1_TYPE"]
        parameters["CAM1_TYPE"] = 1.0
        failures = GIMBAL.validate_parameters(parameters)
        self.assertTrue(
            any("Missing parameter: MNT1_TYPE" in item for item in failures)
        )
        self.assertTrue(any("CAM1_TYPE" in item for item in failures))


class CommandEncodingTests(unittest.TestCase):
    def test_legacy_mount_control_parameter_order(self):
        params = GIMBAL.build_mount_control_params(
            pitch_deg=-20.0,
            roll_deg=10.0,
            yaw_deg=25.0,
        )
        self.assertEqual(params[:3], (-20.0, 10.0, 25.0))
        self.assertEqual(
            params[6],
            float(GIMBAL.mavutil.mavlink.MAV_MOUNT_MODE_MAVLINK_TARGETING),
        )

    def test_gimbal_manager_uses_nan_rates_flags_and_device_one(self):
        params = GIMBAL.build_gimbal_manager_params(
            pitch_deg=-60.0,
            yaw_deg=-35.0,
            flags=16,
            gimbal_device_id=1,
        )
        self.assertEqual(params[:2], (-60.0, -35.0))
        self.assertTrue(math.isnan(params[2]))
        self.assertTrue(math.isnan(params[3]))
        self.assertEqual(params[4], 16.0)
        self.assertEqual(params[5], 0.0)
        self.assertEqual(params[6], 1.0)

    def test_accepted_ack_is_matched_by_source_and_command(self):
        command = GIMBAL.mavutil.mavlink.MAV_CMD_DO_MOUNT_CONTROL
        master = FakeMaster(
            [
                FakeMessage(
                    source_system=2,
                    command=command,
                    result=GIMBAL.mavutil.mavlink.MAV_RESULT_ACCEPTED,
                ),
                FakeMessage(
                    source_system=1,
                    command=999,
                    result=GIMBAL.mavutil.mavlink.MAV_RESULT_ACCEPTED,
                ),
                FakeMessage(
                    source_system=1,
                    command=command,
                    result=GIMBAL.mavutil.mavlink.MAV_RESULT_ACCEPTED,
                ),
            ]
        )
        result = GIMBAL.send_command_and_wait_ack(
            master,
            command,
            (0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 2.0),
            0.1,
        )
        self.assertEqual(result["result_name"], "MAV_RESULT_ACCEPTED")
        self.assertEqual(master.mav.commands[0][2], command)

    def test_rejected_ack_raises(self):
        command = GIMBAL.mavutil.mavlink.MAV_CMD_DO_GIMBAL_MANAGER_PITCHYAW
        master = FakeMaster(
            [
                FakeMessage(
                    source_system=1,
                    command=command,
                    result=GIMBAL.mavutil.mavlink.MAV_RESULT_FAILED,
                )
            ]
        )
        with self.assertRaises(GIMBAL.GimbalIntegrationError):
            GIMBAL.send_command_and_wait_ack(
                master,
                command,
                (0.0, 0.0, math.nan, math.nan, 0.0, 0.0, 1.0),
                0.1,
            )


class ServoEvidenceTests(unittest.TestCase):
    def setUp(self):
        self.parameters = dict(GIMBAL.EXPECTED_PARAMETERS)

    def test_angle_to_pwm_matches_ardupilot_linear_mapping(self):
        self.assertEqual(
            GIMBAL.angle_to_pwm(25.0, -90.0, 90.0, 1100.0, 1900.0, False),
            1611,
        )
        self.assertEqual(
            GIMBAL.angle_to_pwm(25.0, -90.0, 90.0, 1100.0, 1900.0, True),
            1389,
        )
        self.assertEqual(
            GIMBAL.angle_to_pwm(-200.0, -90.0, 90.0, 1100.0, 1900.0, False),
            1100,
        )

    def test_expected_outputs_use_pan_tilt_roll_channels(self):
        outputs = GIMBAL.expected_servo_outputs(
            self.parameters,
            GIMBAL.MOUNT_CONTROL_TARGET,
        )
        self.assertEqual(outputs, {9: 1611, 10: 1567, 11: 1633})

    def test_stabilization_rotates_aircraft_attitude_by_mount_yaw(self):
        body_target = GIMBAL.stabilized_body_target_angles(
            self.parameters,
            GIMBAL.MOUNT_CONTROL_TARGET,
            vehicle_roll_rad=math.radians(0.0),
            vehicle_pitch_rad=math.radians(13.0),
        )
        self.assertAlmostEqual(body_target["roll_deg"], 4.5059, places=3)
        self.assertAlmostEqual(body_target["pitch_deg"], -31.7819, places=3)
        self.assertEqual(body_target["yaw_deg"], 25.0)
        self.assertEqual(
            GIMBAL.expected_servo_outputs(self.parameters, body_target),
            {9: 1611, 10: 1488, 11: 1560},
        )

    def test_stabilization_uses_clamped_body_yaw(self):
        target = {"roll_deg": 0.0, "pitch_deg": 0.0, "yaw_deg": 200.0}
        body_target = GIMBAL.stabilized_body_target_angles(
            self.parameters,
            target,
            vehicle_roll_rad=0.0,
            vehicle_pitch_rad=math.radians(10.0),
        )
        self.assertEqual(body_target["yaw_deg"], 90.0)
        self.assertAlmostEqual(body_target["roll_deg"], -10.0)
        self.assertAlmostEqual(body_target["pitch_deg"], 0.0)

    def test_extract_match_and_change_helpers(self):
        message = FakeMessage(
            servo9_raw=1610,
            servo10_raw=1568,
            servo11_raw=1630,
        )
        outputs = GIMBAL.extract_servo_outputs(message)
        self.assertTrue(
            GIMBAL.servo_outputs_match(
                outputs,
                {9: 1611, 10: 1567, 11: 1633},
                5,
            )
        )
        self.assertEqual(
            GIMBAL.changed_servo_channels(
                {9: 1500, 10: 1500, 11: 1500},
                outputs,
                40,
            ),
            [9, 10, 11],
        )


class UtilityTests(unittest.TestCase):
    def test_param_id_and_source_normalization(self):
        self.assertEqual(
            GIMBAL.normalize_param_id(b"MNT1_TYPE\x00\x00"),
            "MNT1_TYPE",
        )
        self.assertTrue(GIMBAL.message_is_from_target(FakeMessage(1), 1))
        self.assertFalse(GIMBAL.message_is_from_target(FakeMessage(2), 1))
        self.assertFalse(GIMBAL.message_is_from_target(object(), 1))


if __name__ == "__main__":
    unittest.main()
