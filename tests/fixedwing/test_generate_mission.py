#!/usr/bin/env python3

import importlib.util
import math
import unittest
from pathlib import Path

import yaml


REPOSITORY_ROOT = Path(__file__).resolve().parents[2]
MODULE_PATH = REPOSITORY_ROOT / "missions" / "generate_mission.py"
SPEC = importlib.util.spec_from_file_location("generate_mission", MODULE_PATH)
MISSION = importlib.util.module_from_spec(SPEC)
assert SPEC.loader is not None
SPEC.loader.exec_module(MISSION)


class MissionGenerationTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        path = REPOSITORY_ROOT / "missions" / "specs" / "fixedwing_baseline.yaml"
        cls.spec = yaml.safe_load(path.read_text(encoding="utf-8"))
        cls.rows = MISSION.generate_rows(cls.spec)

    def test_required_sequence(self):
        self.assertEqual(len(self.rows), 13)
        self.assertEqual(self.rows[1]["command"], MISSION.COMMANDS["TAKEOFF"])
        self.assertEqual(self.rows[5]["command"], MISSION.COMMANDS["LOITER_TIME"])
        self.assertEqual(self.rows[8]["command"], MISSION.COMMANDS["DO_LAND_START"])
        self.assertEqual(self.rows[12]["command"], MISSION.COMMANDS["LAND"])

    def test_north_runway_mapping(self):
        north_m, east_m = MISSION.runway_to_ned(100.0, 25.0, 0.0)
        self.assertAlmostEqual(north_m, 100.0)
        self.assertAlmostEqual(east_m, 25.0)

    def test_east_runway_mapping(self):
        north_m, east_m = MISSION.runway_to_ned(100.0, 25.0, 90.0)
        self.assertAlmostEqual(north_m, -25.0, places=6)
        self.assertAlmostEqual(east_m, 100.0, places=6)

    def test_geodetic_offset_direction(self):
        home = self.spec["home"]
        latitude, longitude = MISSION.offset_geodetic(
            home["latitude_deg"],
            home["longitude_deg"],
            100.0,
            100.0,
        )
        self.assertGreater(latitude, home["latitude_deg"])
        self.assertGreater(longitude, home["longitude_deg"])

    def test_loiter_radius_exceeds_seed_turn_radius(self):
        envelope = self.spec["flight_envelope_seed"]
        turn_radius = envelope["cruise_speed_mps"] ** 2 / (
            9.80665 * math.tan(math.radians(envelope["maximum_bank_deg"]))
        )
        observation = next(item for item in self.spec["mission"] if item["command"] == "LOITER_TIME")
        self.assertGreater(observation["radius_m"], turn_radius)

    def test_full_validation(self):
        MISSION.validate(self.spec, self.rows)


if __name__ == "__main__":
    unittest.main()
