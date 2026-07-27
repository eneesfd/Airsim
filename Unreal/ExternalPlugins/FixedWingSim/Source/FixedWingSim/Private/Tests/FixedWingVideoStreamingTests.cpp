#include "FixedWingGStreamerPipeline.h"
#include "FixedWingVideoFrameQueue.h"

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
FFixedWingVideoFrame MakeFrame(const uint64 FrameNumber)
{
    FFixedWingVideoFrame Frame;
    Frame.FrameNumber = FrameNumber;
    Frame.BgraBytes.Add(static_cast<uint8>(FrameNumber));
    return Frame;
}
} // namespace

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
    FFixedWingVideoDropOldQueueTest,
    "FixedWingSim.Video.DropOldQueueIsBounded",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FFixedWingVideoDropOldQueueTest::RunTest(const FString& Parameters)
{
    FFixedWingVideoFrameDropQueue Queue(2);
    Queue.Enqueue(MakeFrame(1));
    Queue.Enqueue(MakeFrame(2));
    Queue.Enqueue(MakeFrame(3));

    TestEqual(TEXT("Queue never exceeds configured capacity"), Queue.Num(), 2);
    TestEqual(
        TEXT("Capacity pressure drops the oldest frame"),
        Queue.GetDroppedFrameCount(),
        static_cast<uint64>(1));

    FFixedWingVideoFrame Latest;
    TestTrue(TEXT("Latest frame is available"), Queue.DequeueLatest(Latest));
    TestEqual(
        TEXT("Consumer receives newest frame"),
        Latest.FrameNumber,
        static_cast<uint64>(3));
    TestEqual(TEXT("Queue is empty after latest-only dequeue"), Queue.Num(), 0);
    TestEqual(
        TEXT("Older queued frame is also counted as dropped"),
        Queue.GetDroppedFrameCount(),
        static_cast<uint64>(2));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
    FFixedWingGStreamerPipelineTest,
    "FixedWingSim.Video.GStreamerPipelineIsLowLatencyAndBounded",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FFixedWingGStreamerPipelineTest::RunTest(const FString& Parameters)
{
    FFixedWingGStreamerPipelineConfig Config;
    Config.Width = 1280;
    Config.Height = 720;
    Config.FramesPerSecond = 30;
    Config.BitrateKbps = 5000;
    Config.EncoderQueueFrames = 2;
    Config.DestinationAddress = TEXT("127.0.0.1");
    Config.DestinationPort = 5600;

    const FString Pipeline =
        FFixedWingGStreamerPipeline::BuildArguments(Config);

    TestTrue(
        TEXT("Raw stdin is parsed as 720p30 BGRA"),
        Pipeline.Contains(
            TEXT("rawvideoparse format=bgra width=1280 height=720 framerate=30/1")));
    TestTrue(
        TEXT("Encoder input queue is bounded and leaky"),
        Pipeline.Contains(
            TEXT("queue max-size-buffers=2 max-size-bytes=0 max-size-time=0 leaky=downstream")));
    TestTrue(
        TEXT("x264 is explicitly configured for zero latency"),
        Pipeline.Contains(
            TEXT("x264enc tune=zerolatency speed-preset=ultrafast")));
    TestTrue(
        TEXT("RTP uses dynamic H264 payload type 96"),
        Pipeline.Contains(TEXT("rtph264pay pt=96 config-interval=1")));
    TestTrue(
        TEXT("Configured UDP destination is present"),
        Pipeline.Contains(
            TEXT("udpsink host=\"127.0.0.1\" port=5600 sync=false async=false")));

    Config.RecordingPattern =
        TEXT("/tmp/fixed-wing-run/camera-recording-%05d.mp4");
    const FString RecordingPipeline =
        FFixedWingGStreamerPipeline::BuildArguments(Config);
    TestTrue(
        TEXT("Optional recording stays on a bounded downstream-leaky branch"),
        RecordingPipeline.Contains(
            TEXT("queue max-size-buffers=60 max-size-bytes=0 max-size-time=2000000000 leaky=downstream")));
    TestTrue(
        TEXT("Optional recording uses split MP4 fragments in the run directory"),
        RecordingPipeline.Contains(
            TEXT("splitmuxsink location=\"/tmp/fixed-wing-run/camera-recording-%05d.mp4\"")));
    return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
