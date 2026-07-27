#!/usr/bin/env python3

import importlib.util
import io
import json
import math
import sys
import tempfile
import unittest
from pathlib import Path

import yaml


REPOSITORY_ROOT = Path(__file__).resolve().parents[2]
MODULE_PATH = REPOSITORY_ROOT / "scripts" / "fixedwing" / "run_mission.py"
SPEC = importlib.util.spec_from_file_location("fixedwing_run_mission_acceptance", MODULE_PATH)
MISSION_RUNNER = importlib.util.module_from_spec(SPEC)
assert SPEC.loader is not None
sys.modules[SPEC.name] = MISSION_RUNNER
SPEC.loader.exec_module(MISSION_RUNNER)


class FakeMessage:
    def __init__(self, source_system):
        self.source_system = source_system

    def get_srcSystem(self):
        return self.source_system


class FakeMaster:
    def __init__(self):
        self.logfile = io.BytesIO()


class FakeHeartbeat:
    def __init__(
        self,
        *,
        source_system=1,
        source_component=1,
        vehicle_type=None,
        autopilot=None,
        base_mode=0,
        custom_mode=0,
    ):
        self.source_system = source_system
        self.source_component = source_component
        self.type = (
            MISSION_RUNNER.mavutil.mavlink.MAV_TYPE_FIXED_WING
            if vehicle_type is None
            else vehicle_type
        )
        self.autopilot = (
            MISSION_RUNNER.mavutil.mavlink.MAV_AUTOPILOT_ARDUPILOTMEGA
            if autopilot is None
            else autopilot
        )
        self.base_mode = base_mode
        self.custom_mode = custom_mode

    def get_type(self):
        return "HEARTBEAT"

    def get_srcSystem(self):
        return self.source_system

    def get_srcComponent(self):
        return self.source_component


class FakeHomePosition:
    def __init__(self, latitude_deg, longitude_deg, altitude_msl_m):
        self.latitude = round(latitude_deg * 1.0e7)
        self.longitude = round(longitude_deg * 1.0e7)
        self.altitude = round(altitude_msl_m * 1000.0)


class ArtifactReportTests(unittest.TestCase):
    def test_environment_and_acceptance_reports_are_written(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            run_dir = root / "run-1"
            run_dir.mkdir()
            mission_path = root / "mission.waypoints"
            spec_path = root / "mission.yaml"
            mission_path.write_text("QGC WPL 110\n", encoding="utf-8")
            spec_path.write_text("scenario: test\n", encoding="utf-8")
            summary = {
                "status": "PASS",
                "scope": "scenario-a",
                "connection": "udpin:127.0.0.1:14552",
                "runtime": {
                    "run_id": "run-1",
                    "aircraft_model": "Rascal",
                    "commits": {"airsim": "abc"},
                    "versions": {"ardupilot": "4.7.0"},
                },
                "observation_duration_s": 60.0,
                "maximum_bank_deg": 35.0,
                "failure_reasons": [],
            }
            MISSION_RUNNER.write_run_reports(
                run_dir,
                summary,
                spec_path=spec_path,
                mission_path=mission_path,
            )
            environment = json.loads(
                (run_dir / "environment.json").read_text(encoding="utf-8")
            )
            report = (run_dir / "acceptance-report.md").read_text(
                encoding="utf-8"
            )
        self.assertEqual(environment["run_id"], "run-1")
        self.assertEqual(environment["aircraft_model"], "Rascal")
        self.assertIn("Result: **PASS**", report)
        self.assertIn("Observation duration | 60.000 s", report)


def runway_position(spec, forward_m, right_m):
    heading_rad = math.radians(float(spec["runway"]["heading_deg"]))
    north_m = forward_m * math.cos(heading_rad) - right_m * math.sin(heading_rad)
    east_m = forward_m * math.sin(heading_rad) + right_m * math.cos(heading_rad)
    home_latitude_deg = float(spec["home"]["latitude_deg"])
    home_longitude_deg = float(spec["home"]["longitude_deg"])
    home_latitude_rad = math.radians(home_latitude_deg)
    sin_latitude = math.sin(home_latitude_rad)
    denominator = math.sqrt(
        1.0 - MISSION_RUNNER.WGS84_E2 * sin_latitude * sin_latitude
    )
    prime_vertical_radius_m = MISSION_RUNNER.WGS84_A_M / denominator
    meridian_radius_m = (
        MISSION_RUNNER.WGS84_A_M
        * (1.0 - MISSION_RUNNER.WGS84_E2)
        / denominator**3
    )
    return (
        home_latitude_deg + math.degrees(north_m / meridian_radius_m),
        home_longitude_deg
        + math.degrees(
            east_m / (prime_vertical_radius_m * math.cos(home_latitude_rad))
        ),
    )


def synthetic_gear_log():
    return [
        "GEAR_CONTACT: 0.010000 seconds: LEFT_MLG 1\n",
        "GEAR_CONTACT: 0.010000 seconds: RIGHT_MLG 1\n",
        "GEAR_CONTACT: 0.010000 seconds: TAIL_LG 1\n",
        "GEAR_CONTACT: 1.000000 seconds: LEFT_MLG 0\n",
        "GEAR_CONTACT: 1.100000 seconds: RIGHT_MLG 0\n",
        "GEAR_CONTACT: 1.200000 seconds: TAIL_LG 0\n",
        # A synthetic mid-flight contact/bounce must not become touchdown when
        # LAND-entry time is supplied.
        "GEAR_CONTACT: 5.000000 seconds: LEFT_MLG 1\n",
        "GEAR_CONTACT: 5.050000 seconds: RIGHT_MLG 1\n",
        "GEAR_CONTACT: 5.100000 seconds: TAIL_LG 1\n",
        "GEAR_CONTACT: 5.200000 seconds: LEFT_MLG 0\n",
        "GEAR_CONTACT: 5.250000 seconds: RIGHT_MLG 0\n",
        "GEAR_CONTACT: 5.300000 seconds: TAIL_LG 0\n",
        "GEAR_CONTACT: 20.000000 seconds: LEFT_MLG 1\n",
        "GEAR_CONTACT: 20.050000 seconds: RIGHT_MLG 1\n",
        "GEAR_CONTACT: 20.100000 seconds: TAIL_LG 1\n",
    ]


class MissionDiscoveryTests(unittest.TestCase):
    def test_sequences_are_discovered_from_commands_not_hardcoded(self):
        items = [
            {"sequence": 0, "command": 16, "param1": 0.0},
            {"sequence": 3, "command": MISSION_RUNNER.MAV_CMD_NAV_LOITER_TIME, "param1": 60.0},
            {"sequence": 9, "command": MISSION_RUNNER.MAV_CMD_NAV_LAND, "param1": 0.0},
        ]
        profile = MISSION_RUNNER.discover_mission_profile(items)
        self.assertEqual(profile.loiter_sequence, 3)
        self.assertEqual(profile.loiter_duration_s, 60.0)
        self.assertEqual(profile.land_sequence, 9)

    def test_ambiguous_loiter_is_rejected(self):
        items = [
            {"sequence": 2, "command": MISSION_RUNNER.MAV_CMD_NAV_LOITER_TIME, "param1": 60.0},
            {"sequence": 4, "command": MISSION_RUNNER.MAV_CMD_NAV_LOITER_TIME, "param1": 60.0},
            {"sequence": 8, "command": MISSION_RUNNER.MAV_CMD_NAV_LAND, "param1": 0.0},
        ]
        with self.assertRaises(MISSION_RUNNER.MissionError):
            MISSION_RUNNER.discover_mission_profile(items)


class SourceAndStatusTests(unittest.TestCase):
    def test_only_target_system_is_accepted(self):
        self.assertTrue(MISSION_RUNNER.message_is_from_target(FakeMessage(1), 1))
        self.assertFalse(MISSION_RUNNER.message_is_from_target(FakeMessage(2), 1))
        self.assertFalse(MISSION_RUNNER.message_is_from_target(object(), 1))

    def test_loiter_completion_text_is_exact_and_normalized(self):
        self.assertTrue(
            MISSION_RUNNER.is_loiter_completion_status(
                b" Loiter time complete\x00"
            )
        )
        self.assertFalse(
            MISSION_RUNNER.is_loiter_completion_status("Loiter time incomplete")
        )
        self.assertFalse(
            MISSION_RUNNER.is_loiter_completion_status(
                "Loiter time complete with warning"
            )
        )

    def test_fixed_wing_autopilot_heartbeat_is_not_tied_to_broadcast_component(self):
        heartbeat = FakeHeartbeat(source_component=1)
        self.assertEqual(heartbeat.get_srcComponent(), 1)
        self.assertNotEqual(heartbeat.get_srcComponent(), 0)
        self.assertTrue(
            MISSION_RUNNER.is_fixed_wing_autopilot_heartbeat(heartbeat)
        )

    def test_non_autopilot_and_non_fixed_wing_heartbeats_are_rejected(self):
        invalid_autopilot = FakeHeartbeat(
            autopilot=MISSION_RUNNER.mavutil.mavlink.MAV_AUTOPILOT_INVALID
        )
        multirotor = FakeHeartbeat(
            vehicle_type=MISSION_RUNNER.mavutil.mavlink.MAV_TYPE_QUADROTOR
        )
        self.assertFalse(
            MISSION_RUNNER.is_fixed_wing_autopilot_heartbeat(invalid_autopilot)
        )
        self.assertFalse(
            MISSION_RUNNER.is_fixed_wing_autopilot_heartbeat(multirotor)
        )
        self.assertFalse(
            MISSION_RUNNER.is_fixed_wing_autopilot_heartbeat(object())
        )

    def test_home_position_requires_finite_nearby_geodetic_values(self):
        self.assertTrue(
            MISSION_RUNNER.home_position_matches(
                FakeHomePosition(-35.363261, 149.165230, 583.4),
                -35.363261,
                149.165230,
                583.0,
            )
        )
        self.assertFalse(
            MISSION_RUNNER.home_position_matches(
                FakeHomePosition(0.0, 0.0, 0.0),
                -35.363261,
                149.165230,
                583.0,
            )
        )
        self.assertFalse(
            MISSION_RUNNER.home_position_matches(
                object(),
                -35.363261,
                149.165230,
                583.0,
            )
        )


class GearContactParsingTests(unittest.TestCase):
    def test_initial_contacts_and_pre_land_bounce_are_not_touchdown(self):
        evidence = MISSION_RUNNER.parse_gear_contact_lines(
            synthetic_gear_log(),
            touchdown_not_before_s=10.0,
        )
        self.assertTrue(evidence.airborne_all_gears_seen)
        self.assertEqual(
            evidence.expected_gears,
            ("LEFT_MLG", "RIGHT_MLG", "TAIL_LG"),
        )
        self.assertEqual(evidence.main_gears, ("LEFT_MLG", "RIGHT_MLG"))
        self.assertEqual(evidence.first_main_gear_contact_time_s, 20.0)
        self.assertEqual(evidence.all_main_gears_contact_time_s, 20.05)
        self.assertEqual(evidence.all_gears_contact_time_s, 20.1)

    def test_missing_landing_contacts_do_not_create_evidence(self):
        evidence = MISSION_RUNNER.parse_gear_contact_lines(
            synthetic_gear_log()[:6],
            touchdown_not_before_s=10.0,
        )
        self.assertTrue(evidence.airborne_all_gears_seen)
        self.assertFalse(evidence.all_main_gears_contact_seen)
        self.assertFalse(evidence.all_gears_contact_seen)

    def test_invalid_and_unrelated_lines_are_ignored(self):
        evidence = MISSION_RUNNER.parse_gear_contact_lines(
            [
                "GEAR_CONTACT: -1.0 seconds: LEFT_MLG 1\n",
                "GEAR_CONTACT: nan seconds: LEFT_MLG 1\n",
                "Touchdown report for LEFT_MLG\n",
            ]
        )
        self.assertEqual(evidence.events, [])


class TouchdownCorrelationTests(unittest.TestCase):
    def test_real_run_timestamp_selects_true_nearest_sample(self):
        samples = [
            MISSION_RUNNER.PositionSample(
                488.366,
                2.0,
                -35.3620973,
                149.1652321,
                -0.12,
                -0.04,
            ),
            MISSION_RUNNER.PositionSample(
                488.106,
                1.0,
                -35.3621320,
                149.1652319,
                -0.104,
                0.59,
            ),
        ]
        sample = MISSION_RUNNER.nearest_position_sample(samples, 488.1425)
        self.assertIsNotNone(sample)
        self.assertEqual(sample.simulation_time_s, 488.106)
        self.assertAlmostEqual(sample.vertical_speed_down_mps, 0.59)

    def test_equal_distance_prefers_earlier_and_nonfinite_is_ignored(self):
        samples = [
            MISSION_RUNNER.PositionSample(10.1, 1.0, 1.0, 1.0, 1.0, 0.2),
            MISSION_RUNNER.PositionSample(float("nan"), 1.0, 1.0, 1.0, 1.0, 99.0),
            MISSION_RUNNER.PositionSample(9.9, 1.0, 1.0, 1.0, 1.0, 0.4),
        ]
        sample = MISSION_RUNNER.nearest_position_sample(samples, 10.0)
        self.assertIsNotNone(sample)
        self.assertEqual(sample.simulation_time_s, 9.9)


class StopAndFreshnessTests(unittest.TestCase):
    def test_stop_requires_continuous_simulation_time_hold(self):
        metrics = MISSION_RUNNER.FlightMetrics()
        for simulation_time_s in (100.0, 102.0, 104.0, 105.0):
            MISSION_RUNNER.update_stop_hold(
                metrics,
                0.4,
                simulation_time_s,
                threshold_mps=0.5,
                hold_s=5.0,
                maximum_sample_gap_s=3.0,
            )
        self.assertTrue(metrics.sustained_stop_seen)
        self.assertEqual(metrics.stop_hold_duration_s, 5.0)

    def test_speed_spike_and_out_of_order_time_reset_hold(self):
        metrics = MISSION_RUNNER.FlightMetrics()
        for speed, simulation_time_s in (
            (0.4, 100.0),
            (0.4, 102.0),
            (0.8, 103.0),
            (0.4, 104.0),
            (0.4, 103.5),
        ):
            MISSION_RUNNER.update_stop_hold(
                metrics,
                speed,
                simulation_time_s,
                threshold_mps=0.5,
                hold_s=5.0,
                maximum_sample_gap_s=3.0,
            )
        self.assertFalse(metrics.sustained_stop_seen)
        self.assertEqual(metrics.stop_hold_duration_s, 0.0)

    def test_stale_threshold_is_inclusive(self):
        metrics = MISSION_RUNNER.FlightMetrics(started_wall_time=0.0)
        metrics.armed_seen = True
        for message_type in MISSION_RUNNER.REQUIRED_TELEMETRY_SAMPLE_COUNTS:
            metrics.last_valid_wall_times[message_type] = 0.0
        MISSION_RUNNER.update_telemetry_staleness(metrics, 3.0, 3.0)
        self.assertEqual(metrics.telemetry_stale_types, set())
        MISSION_RUNNER.update_telemetry_staleness(metrics, 3.001, 3.0)
        self.assertEqual(
            metrics.telemetry_stale_types,
            set(MISSION_RUNNER.REQUIRED_TELEMETRY_SAMPLE_COUNTS),
        )


class ArtifactCollectionTests(unittest.TestCase):
    def test_parameter_and_tlog_artifacts_are_collected(self):
        with tempfile.TemporaryDirectory() as temporary_directory:
            run_dir = Path(temporary_directory)
            (run_dir / "sitl").mkdir()
            (run_dir / "sitl" / "mav.parm").write_text(
                "AIRSPEED_MIN 11\n",
                encoding="utf-8",
            )
            (run_dir / "telemetry.tlog").write_bytes(b"mavlink")
            result = MISSION_RUNNER.collect_runtime_artifacts(
                run_dir,
                FakeMaster(),
            )
            self.assertTrue(result["telemetry_tlog"])
            self.assertTrue(result["parameters_param"])
            self.assertEqual(result["warnings"], [])
            self.assertEqual(
                (run_dir / "parameters.param").read_text(encoding="utf-8"),
                "AIRSPEED_MIN 11\n",
            )

    def test_runtime_metadata_reads_versions_and_commits(self):
        with tempfile.TemporaryDirectory() as temporary_directory:
            run_dir = Path(temporary_directory)
            (run_dir / "ardupilot.commit").write_text("abc123\n", encoding="utf-8")
            (run_dir / "sitl.log").write_text(
                "AP: ArduPlane V4.7.0 (1511f271)\n"
                "JSBSim Flight Dynamics Model v1.3.1 build\n",
                encoding="utf-8",
            )
            spec = {
                "aircraft": {
                    "jsbsim_model": "Rascal",
                }
            }
            metadata = MISSION_RUNNER.runtime_metadata(run_dir, spec)
            self.assertEqual(metadata["commits"]["ardupilot"], "abc123")
            self.assertEqual(metadata["versions"]["ardupilot"], "4.7.0")
            self.assertEqual(
                metadata["versions"]["ardupilot_revision"],
                "1511f271",
            )
            self.assertEqual(metadata["versions"]["jsbsim"], "1.3.1")


class AcceptanceEvaluationTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        spec_path = (
            REPOSITORY_ROOT
            / "missions"
            / "specs"
            / "fixedwing_baseline.yaml"
        )
        cls.spec = yaml.safe_load(spec_path.read_text(encoding="utf-8"))

    def passing_metrics(self):
        touchdown_latitude, touchdown_longitude = runway_position(
            self.spec,
            150.0,
            0.0,
        )
        final_latitude, final_longitude = runway_position(
            self.spec,
            300.0,
            2.0,
        )
        metrics = MISSION_RUNNER.FlightMetrics(
            started_wall_time=0.0,
            finished_wall_time=101.0,
            loiter_sequence=3,
            land_sequence=9,
            configured_loiter_duration_s=60.0,
            armed_seen=True,
            disarmed_after_arm_seen=True,
            disarmed_wall_time=90.0,
            takeoff_seen=True,
            loiter_time_complete_seen=True,
            seen_sequences={3, 9},
            maximum_relative_altitude_m=100.0,
            maximum_airspeed_mps=25.0,
            minimum_normal_airspeed_mps=15.0,
            maximum_groundspeed_mps=25.0,
            maximum_bank_deg=35.0,
            final_groundspeed_mps=0.4,
            sustained_stop_seen=True,
            stop_hold_duration_s=5.0,
            termination_reason="completed_disarmed_stopped",
        )
        metrics.valid_sample_counts = {
            message_type: minimum_count
            for message_type, minimum_count
            in MISSION_RUNNER.REQUIRED_TELEMETRY_SAMPLE_COUNTS.items()
        }
        metrics.last_valid_wall_times = {
            message_type: 100.0
            for message_type in MISSION_RUNNER.REQUIRED_TELEMETRY_SAMPLE_COUNTS
        }
        metrics.position_samples = [
            MISSION_RUNNER.PositionSample(
                20.0,
                80.0,
                touchdown_latitude,
                touchdown_longitude,
                0.0,
                0.8,
            ),
            MISSION_RUNNER.PositionSample(
                30.0,
                100.0,
                final_latitude,
                final_longitude,
                0.0,
                0.0,
            ),
        ]
        evidence = MISSION_RUNNER.parse_gear_contact_lines(
            synthetic_gear_log(),
            touchdown_not_before_s=10.0,
        )
        MISSION_RUNNER.apply_landing_evidence(metrics, evidence, self.spec)
        return metrics

    def test_complete_physical_and_telemetry_evidence_passes(self):
        self.assertEqual(
            MISSION_RUNNER.evaluate(self.passing_metrics(), self.spec),
            [],
        )

    def test_loiter_sequence_residence_without_statustext_fails(self):
        metrics = self.passing_metrics()
        metrics.loiter_time_complete_seen = False
        failures = MISSION_RUNNER.evaluate(metrics, self.spec)
        self.assertTrue(any("STATUSTEXT proof" in failure for failure in failures))

    def test_timeout_cannot_pass_with_good_last_values(self):
        metrics = self.passing_metrics()
        metrics.termination_reason = "timeout"
        failures = MISSION_RUNNER.evaluate(metrics, self.spec)
        self.assertTrue(any("termination was timeout" in failure for failure in failures))

    def test_unexpected_mode_is_failure(self):
        metrics = self.passing_metrics()
        metrics.unexpected_modes = ["RTL"]
        failures = MISSION_RUNNER.evaluate(metrics, self.spec)
        self.assertTrue(any("RTL" in failure for failure in failures))

    def test_touchdown_and_final_position_must_remain_on_runway(self):
        metrics = self.passing_metrics()
        metrics.touchdown_along_runway_m = -0.1
        metrics.final_cross_track_m = 31.0
        failures = MISSION_RUNNER.evaluate(metrics, self.spec)
        self.assertTrue(any("Touchdown along-runway" in failure for failure in failures))
        self.assertTrue(any("Final cross-track" in failure for failure in failures))

    def test_large_upward_touchdown_sample_is_rejected(self):
        metrics = self.passing_metrics()
        metrics.touchdown_vertical_speed_mps = -10.0
        failures = MISSION_RUNNER.evaluate(metrics, self.spec)
        self.assertTrue(
            any(
                "below the down-positive minimum" in failure
                for failure in failures
            )
        )

    def test_reversed_touchdown_vertical_speed_bounds_are_rejected(self):
        metrics = self.passing_metrics()
        spec = yaml.safe_load(yaml.safe_dump(self.spec))
        spec["acceptance"]["touchdown_vertical_speed_minimum_mps"] = 4.0
        spec["acceptance"]["touchdown_vertical_speed_mps"] = 3.0
        failures = MISSION_RUNNER.evaluate(metrics, spec)
        self.assertIn(
            "Touchdown vertical-speed acceptance bounds are reversed",
            failures,
        )

    def test_missing_invalid_and_stale_telemetry_are_failures(self):
        metrics = self.passing_metrics()
        metrics.valid_sample_counts["ATTITUDE"] = 0
        metrics.invalid_sample_counts["VFR_HUD"] = 1
        metrics.telemetry_stale_types.add("GLOBAL_POSITION_INT")
        failures = MISSION_RUNNER.evaluate(metrics, self.spec)
        self.assertTrue(any("ATTITUDE has 0 valid samples" in failure for failure in failures))
        self.assertTrue(any("VFR_HUD contained 1" in failure for failure in failures))
        self.assertTrue(any("GLOBAL_POSITION_INT" in failure for failure in failures))

    def test_disarm_without_post_disarm_hold_cannot_pass(self):
        metrics = self.passing_metrics()
        metrics.sustained_stop_seen = False
        metrics.stop_hold_duration_s = 0.0
        failures = MISSION_RUNNER.evaluate(metrics, self.spec)
        self.assertTrue(any("Sustained post-disarm stop" in failure for failure in failures))


if __name__ == "__main__":
    unittest.main()
