from __future__ import annotations

import re
import subprocess
import unittest
from pathlib import Path


REPOSITORY_ROOT = Path(__file__).resolve().parents[2]
INSTALLER = (
    REPOSITORY_ROOT
    / "scripts"
    / "fixedwing"
    / "install_mission_planner_native.sh"
)
MCS_WRAPPER = (
    REPOSITORY_ROOT
    / "scripts"
    / "fixedwing"
    / "native"
    / "mcs-user-local-wrapper.sh"
)
VIDEO_BRIDGE = (
    REPOSITORY_ROOT
    / "scripts"
    / "fixedwing"
    / "mission_planner_plugins"
    / "fixedwing-video-bridge.cs"
)


class MissionPlannerNativeIntegrationTests(unittest.TestCase):
    def test_video_bridge_retains_an_owned_frame(self) -> None:
        source = VIDEO_BRIDGE.read_text(encoding="utf-8")

        self.assertIn("extern alias MPDrawing;", source)
        self.assertIn(
            "mainWindow.BeginInvoke((Action)SubscribeAfterHostHandlers)",
            source,
        )
        self.assertIn("private void SubscribeAfterHostHandlers()", source)
        self.assertIn("OnNewImage += OnNewImage", source)
        self.assertEqual(source.count("OnNewImage += OnNewImage"), 1)
        self.assertIn("if (exiting || subscribed)", source)
        self.assertIn("removeSubscription = subscribed", source)
        self.assertIn(
            "private void OnNewImage(object sender, GstBitmap source)",
            source,
        )
        self.assertIn("source.LockBits(", source)
        self.assertIn("source.UnlockBits(sourceData)", source)
        self.assertIn("destination.LockBits(", source)
        self.assertIn("Memcpy(", source)
        self.assertIn("if (!DisplayOwnedFrame(destination))", source)
        self.assertIn("hud.bgimage = frame", source)
        self.assertIn("DisposeFrameAfterHostClear()", source)
        self.assertNotIn("previousOwned.Dispose()", source)
        self.assertNotIn("pendingFrame", source)
        self.assertNotIn("Image previous = FlightData.myhud.bgimage", source)
        self.assertNotIn("new Bitmap(source)", source)

    def test_installer_pins_native_assets_and_builds_a_dll(self) -> None:
        source = INSTALLER.read_text(encoding="utf-8")

        pinned_hashes = re.findall(
            r'^[a-z_]+sha256="([0-9a-f]{64})"$',
            source,
            flags=re.MULTILINE,
        )
        self.assertGreaterEqual(len(pinned_hashes), 4)
        self.assertEqual(len(pinned_hashes), len(set(pinned_hashes)))
        self.assertIn(
            'video_bridge_target="${mission_planner_root}/plugins/'
            'fixedwing-video-bridge.dll"',
            source,
        )
        self.assertIn("-r:MPDrawing=", source)
        self.assertIn('rm -f -- "${legacy_video_bridge_target}"', source)
        self.assertIn("unknown hash; refusing to replace it", source)

    def test_mcs_wrapper_does_not_depend_on_the_managed_path(self) -> None:
        source = MCS_WRAPPER.read_text(encoding="utf-8")
        executable_lines = [
            line.strip()
            for line in source.splitlines()
            if line.strip() and not line.lstrip().startswith("#")
        ]

        self.assertFalse(
            any("dirname" in line or "$(pwd" in line for line in executable_lines)
        )
        self.assertIn("script_dir=${0%/*}", executable_lines)
        self.assertIn("mono_root=${script_dir%/bin}", executable_lines)
        subprocess.run(
            ["sh", "-n", str(MCS_WRAPPER)],
            check=True,
            cwd=REPOSITORY_ROOT,
        )


if __name__ == "__main__":
    unittest.main()
