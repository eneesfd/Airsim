#include "FixedWingGStreamerPipeline.h"

#include "Misc/Paths.h"

FString FFixedWingGStreamerPipeline::BuildArguments(
    const FFixedWingGStreamerPipelineConfig& Config)
{
    const int32 Width = FMath::Max(1, Config.Width);
    const int32 Height = FMath::Max(1, Config.Height);
    const int32 FramesPerSecond = FMath::Clamp(Config.FramesPerSecond, 1, 60);
    const int32 BitrateKbps = FMath::Clamp(Config.BitrateKbps, 250, 50000);
    const int32 QueueFrames = FMath::Clamp(Config.EncoderQueueFrames, 1, 8);
    const int32 DestinationPort = FMath::Clamp(Config.DestinationPort, 1, 65535);
    const int64 FrameBytes = static_cast<int64>(Width) * Height * 4;

    FString Arguments = FString::Printf(
        TEXT("-q fdsrc fd=0 blocksize=%lld ")
        TEXT("! rawvideoparse format=bgra width=%d height=%d framerate=%d/1 ")
        TEXT("! queue max-size-buffers=%d max-size-bytes=0 max-size-time=0 leaky=downstream ")
        TEXT("! videoconvert ! video/x-raw,format=I420 ")
        TEXT("! x264enc tune=zerolatency speed-preset=ultrafast bitrate=%d ")
        TEXT("key-int-max=%d bframes=0 byte-stream=true ")
        TEXT("! h264parse config-interval=-1 ! tee name=encoded ")
        TEXT("encoded. ! queue max-size-buffers=2 max-size-bytes=0 max-size-time=0 leaky=downstream ")
        TEXT("! rtph264pay pt=96 config-interval=1 ")
        TEXT("! udpsink host=%s port=%d sync=false async=false"),
        static_cast<long long>(FrameBytes),
        Width,
        Height,
        FramesPerSecond,
        QueueFrames,
        BitrateKbps,
        FramesPerSecond,
        *QuotePropertyValue(Config.DestinationAddress),
        DestinationPort);

    if (!Config.RecordingPattern.IsEmpty()) {
        Arguments += FString::Printf(
            TEXT(" encoded. ! queue max-size-buffers=%d max-size-bytes=0 ")
            TEXT("max-size-time=2000000000 leaky=downstream ")
            TEXT("! splitmuxsink location=%s max-size-time=60000000000 async-finalize=true"),
            FMath::Max(FramesPerSecond * 2, QueueFrames),
            *QuotePropertyValue(Config.RecordingPattern));
    }

    return Arguments;
}

FString FFixedWingGStreamerPipeline::MakeSplitRecordingPattern(const FString& Directory)
{
    return FPaths::Combine(Directory, TEXT("camera-recording-%05d.mp4"));
}

FString FFixedWingGStreamerPipeline::QuotePropertyValue(const FString& Value)
{
    FString Escaped = Value;
    Escaped.ReplaceInline(TEXT("\\"), TEXT("\\\\"));
    Escaped.ReplaceInline(TEXT("\""), TEXT("\\\""));
    return FString::Printf(TEXT("\"%s\""), *Escaped);
}
