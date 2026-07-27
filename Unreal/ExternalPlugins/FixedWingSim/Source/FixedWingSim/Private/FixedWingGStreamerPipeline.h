#pragma once

#include "CoreMinimal.h"

struct FFixedWingGStreamerPipelineConfig
{
    int32 Width = 1280;
    int32 Height = 720;
    int32 FramesPerSecond = 30;
    int32 BitrateKbps = 5000;
    int32 EncoderQueueFrames = 2;
    FString DestinationAddress = TEXT("127.0.0.1");
    int32 DestinationPort = 5600;
    FString RecordingPattern;
};

class FFixedWingGStreamerPipeline
{
public:
    static FString BuildArguments(const FFixedWingGStreamerPipelineConfig& Config);
    static FString MakeSplitRecordingPattern(const FString& Directory);

private:
    static FString QuotePropertyValue(const FString& Value);
};
