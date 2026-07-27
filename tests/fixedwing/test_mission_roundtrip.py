#!/usr/bin/env python3

import copy
import importlib.util
import sys
import unittest
from pathlib import Path


REPOSITORY_ROOT = Path(__file__).resolve().parents[2]
MODULE_PATH = REPOSITORY_ROOT / "scripts" / "fixedwing" / "run_mission.py"
SPEC = importlib.util.spec_from_file_location("fixedwing_run_mission", MODULE_PATH)
MISSION_RUNNER = importlib.util.module_from_spec(SPEC)
assert SPEC.loader is not None
sys.modules[SPEC.name] = MISSION_RUNNER
SPEC.loader.exec_module(MISSION_RUNNER)


class MissionRoundTripTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        mission_path = (
            REPOSITORY_ROOT
            / "missions"
            / "mission-planner"
            / "fixedwing_baseline.waypoints"
        )
        cls.loader = MISSION_RUNNER.load_waypoints(mission_path)

    def test_ardupilot_storage_normalization(self):
        items = MISSION_RUNNER.expected_readback_items(self.loader)
        self.assertEqual(items[5]["command"], MISSION_RUNNER.MAV_CMD_NAV_LOITER_TIME)
        self.assertEqual(items[5]["param3"], 1.0)
        self.assertEqual(items[12]["command"], MISSION_RUNNER.MAV_CMD_NAV_LAND)
        self.assertEqual(items[12]["param4"], 1.0)

    def test_home_trim_and_coordinate_rounding_are_tolerated(self):
        expected = MISSION_RUNNER.expected_readback_items(self.loader)
        actual = copy.deepcopy(expected)
        actual[0]["altitude_m"] += 0.5
        actual[3]["latitude_deg"] += 4.0e-6
        actual[3]["longitude_deg"] -= 4.0e-6
        self.assertEqual(MISSION_RUNNER.compare_missions(expected, actual), [])

    def test_command_mismatch_is_rejected(self):
        expected = MISSION_RUNNER.expected_readback_items(self.loader)
        actual = copy.deepcopy(expected)
        actual[7]["command"] = MISSION_RUNNER.MAV_CMD_NAV_LAND
        failures = MISSION_RUNNER.compare_missions(expected, actual)
        self.assertTrue(any("seq 7 command" in failure for failure in failures))

    def test_large_coordinate_error_is_rejected(self):
        expected = MISSION_RUNNER.expected_readback_items(self.loader)
        actual = copy.deepcopy(expected)
        actual[4]["longitude_deg"] += 1.0e-4
        failures = MISSION_RUNNER.compare_missions(expected, actual)
        self.assertTrue(
            any("seq 4 longitude_deg" in failure for failure in failures)
        )


if __name__ == "__main__":
    unittest.main()
