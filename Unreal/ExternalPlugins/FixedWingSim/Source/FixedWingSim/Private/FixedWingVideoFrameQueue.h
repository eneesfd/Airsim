#pragma once

#include "CoreMinimal.h"

struct FFixedWingVideoFrame
{
    TArray<uint8> BgraBytes;
    uint64 FrameNumber = 0;
    double CaptureTimeSeconds = 0.0;
};

/** Small thread-safe FIFO whose latency policy is always "keep newest". */
class FFixedWingVideoFrameDropQueue
{
public:
    explicit FFixedWingVideoFrameDropQueue(int32 InCapacity);

    void Enqueue(FFixedWingVideoFrame&& Frame);
    bool DequeueLatest(FFixedWingVideoFrame& OutFrame);
    void Empty();

    int32 Num() const;
    uint64 GetDroppedFrameCount() const;

private:
    mutable FCriticalSection Mutex;
    TArray<FFixedWingVideoFrame> Frames;
    int32 Capacity = 1;
    uint64 DroppedFrameCount = 0;
};
