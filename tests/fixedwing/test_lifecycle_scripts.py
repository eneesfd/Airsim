import pathlib
import unittest


REPOSITORY_ROOT = pathlib.Path(__file__).resolve().parents[2]
SCRIPT_ROOT = REPOSITORY_ROOT / "scripts" / "fixedwing"


class LifecycleScriptOwnershipTests(unittest.TestCase):
    def read_script(self, name):
        return (SCRIPT_ROOT / name).read_text(encoding="utf-8")

    def test_sitl_rollback_is_scoped_and_armed_after_spawn(self):
        source = self.read_script("start_sitl.sh")
        spawn = source.index("/usr/bin/setsid --fork bash -c")
        armed = source.index("trap fixedwing_rollback_failed_start EXIT")
        self.assertLess(spawn, armed)
        self.assertIn(
            '"${FIXEDWING_SCRIPT_DIR}/stop.sh" sitl || true',
            source,
        )

    def test_unreal_rollback_is_scoped_and_armed_after_spawn(self):
        source = self.read_script("start_editor.sh")
        spawn = source.index("/usr/bin/setsid --fork bash -c")
        armed = source.index("trap fixedwing_rollback_failed_start EXIT")
        self.assertLess(spawn, armed)
        self.assertIn(
            '"${FIXEDWING_SCRIPT_DIR}/stop.sh" unreal || true',
            source,
        )

    def test_start_all_only_rolls_back_the_sitl_it_started(self):
        source = self.read_script("start_all.sh")
        self.assertIn(
            '"${FIXEDWING_SCRIPT_DIR}/stop.sh" sitl || true',
            source,
        )
        self.assertNotIn(
            '"${FIXEDWING_SCRIPT_DIR}/stop.sh" || true',
            source,
        )

    def test_stop_targets_are_explicit_and_fail_closed(self):
        source = self.read_script("stop.sh")
        self.assertIn('stop_target="${1:-all}"', source)
        self.assertIn("all|sitl|unreal)", source)
        self.assertIn("Unknown stop target", source)
        self.assertIn('exit 2', source)


if __name__ == "__main__":
    unittest.main()
