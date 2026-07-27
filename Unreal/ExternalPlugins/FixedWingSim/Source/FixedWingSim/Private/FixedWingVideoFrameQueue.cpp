#include "FixedWingVideoFrameQueue.h"

#include "Misc/ScopeLock.h"

FFixedWingVideoFrameDropQueue::FFixedWingVideoFrameDropQueue(const int32 InCapacity)
    : Capacity(FMath::Max(1, InCapacity))
{
    Frames.Reserve(Capacity);
}

void FFixedWingVideoFrameDropQueue::Enqueue(FFixedWingVideoFrame&& Frame)
{
    FScopeLock Lock(&Mutex);

    while (Frames.Num() >= Capacity) {
        Frames.RemoveAt(0, 1, EAllowShrinking::No);
        ++DroppedFrameCount;
    }
    Frames.Add(MoveTemp(Frame));
}

bool FFixedWingVideoFrameDropQueue::DequeueLatest(FFixedWingVideoFrame& OutFrame)
{
    FScopeLock Lock(&Mutex);
    if (Frames.IsEmpty()) {
        return false;
    }

    const int32 LatestIndex = Frames.Num() - 1;
    DroppedFrameCount += static_cast<uint64>(LatestIndex);
    OutFrame = MoveTemp(Frames[LatestIndex]);
    Frames.Reset(Capacity);
    return true;
}

void FFixedWingVideoFrameDropQueue::Empty()
{
    FScopeLock Lock(&Mutex);
    Frames.Reset(Capacity);
}

int32 FFixedWingVideoFrameDropQueue::Num() const
{
    FScopeLock Lock(&Mutex);
    return Frames.Num();
}

uint64 FFixedWingVideoFrameDropQueue::GetDroppedFrameCount() const
{
    FScopeLock Lock(&Mutex);
    return DroppedFrameCount;
}
