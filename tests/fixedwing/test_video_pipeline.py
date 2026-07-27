import pathlib
import unittest


REPOSITORY_ROOT = pathlib.Path(__file__).resolve().parents[2]
RECEIVER_SCRIPT = REPOSITORY_ROOT / "scripts" / "fixedwing" / "video_receive.sh"
TEST_PATTERN_SCRIPT = (
    REPOSITORY_ROOT / "scripts" / "fixedwing" / "video_test_pattern.sh"
)
MISSION_PLANNER_GUIDE = REPOSITORY_ROOT / "docs" / "MISSION_PLANNER_GUIDE.md"


def normalized_text(path: pathlib.Path) -> str:
    return " ".join(path.read_text(encoding="utf-8").split())


class VideoReceiverPipelineTests(unittest.TestCase):
    def setUp(self) -> None:
        self.receiver = normalized_text(RECEIVER_SCRIPT)

    def test_rtp_packets_are_not_dropped_by_a_tiny_leaky_queue(self) -> None:
        pre_depay = self.receiver.split("! rtph264depay", maxsplit=1)[0]

        self.assertIn("buffer-size=2097152", pre_depay)
        self.assertIn(
            "! rtpjitterbuffer latency=50 drop-on-latency=true",
            pre_depay,
        )
        self.assertNotIn("! queue", pre_depay)
        self.assertNotIn("leaky=downstream", pre_depay)

    def test_drop_old_policy_is_applied_to_decoded_frames(self) -> None:
        decoder_index = self.receiver.index("! openh264dec")
        queue_index = self.receiver.index(
            "! queue max-size-buffers=2 max-size-bytes=0 "
            "max-size-time=0 leaky=downstream"
        )

        self.assertLess(decoder_index, queue_index)

    def test_mission_planner_candidate_preserves_rtp_access_units(self) -> None:
        guide = normalized_text(MISSION_PLANNER_GUIDE)
        pipeline = guide.split("udpsrc port=5600", maxsplit=1)[1]
        pre_depay = pipeline.split("! rtph264depay", maxsplit=1)[0]

        self.assertIn("buffer-size=2097152", pre_depay)
        self.assertIn(
            "! rtpjitterbuffer latency=50 drop-on-latency=true",
            pre_depay,
        )
        self.assertNotIn("! queue", pre_depay)
        self.assertNotIn("leaky=downstream", pre_depay)

    def test_test_pattern_uses_decoder_compatible_pixel_format(self) -> None:
        pipeline = normalized_text(TEST_PATTERN_SCRIPT)
        encoder_input = pipeline.split("! x264enc", maxsplit=1)[0]

        self.assertIn(
            "! video/x-raw,format=I420,width=1280,height=720,framerate=30/1",
            encoder_input,
        )


if __name__ == "__main__":
    unittest.main()
