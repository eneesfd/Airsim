#include "FixedWingVideoStreamingComponent.h"

#include "FixedWingGStreamerPipeline.h"
#include "FixedWingSimLog.h"
#include "FixedWingSimSettings.h"
#include "FixedWingVideoFrameQueue.h"

#include "DataDrivenShaderPlatformInfo.h"
#include "Engine/TextureRenderTarget2D.h"
#include "TextureResource.h"
#include "HAL/Event.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformTime.h"
#include "HAL/Runnable.h"
#include "HAL/RunnableThread.h"
#include "Misc/CommandLine.h"
#include "Misc/DateTime.h"
#include "Misc/Paths.h"
#include "Misc/Parse.h"
#include "Misc/ScopeLock.h"
#include "RenderingThread.h"
#include "RHIGPUReadback.h"
#include "RHICommandList.h"

#include <atomic>

#if PLATFORM_LINUX
#include "Unix/UnixPlatformProcess.h"

#include <cerrno>
#include <fcntl.h>
#include <signal.h>
#endif

namespace
{
class FFixedWingGStreamerWorker final : public FRunnable
{
public:
    FFixedWingGStreamerWorker(
        FString InExecutable,
        FString InArguments,
        const int32 InFrameBytes,
        const int32 InQueueCapacity)
        : Executable(MoveTemp(InExecutable))
        , Arguments(MoveTemp(InArguments))
        , ExpectedFrameBytes(InFrameBytes)
        , FrameQueue(InQueueCapacity)
    {
        WakeEvent = FPlatformProcess::GetSynchEventFromPool(false);
    }

    virtual ~FFixedWingGStreamerWorker() override
    {
        RequestStop();
        if (Thread) {
            Thread->WaitForCompletion();
            delete Thread;
            Thread = nullptr;
        }
        if (WakeEvent) {
            FPlatformProcess::ReturnSynchEventToPool(WakeEvent);
            WakeEvent = nullptr;
        }
    }

    bool Start()
    {
        if (Thread) {
            return true;
        }
        if (!WakeEvent) {
            SetError(TEXT("Unable to allocate GStreamer worker wake event"));
            return false;
        }

        State.store(EFixedWingVideoStreamState::Starting, std::memory_order_release);
        Thread = FRunnableThread::Create(
            this,
            TEXT("FixedWingGStreamerWorker"),
            0,
            TPri_BelowNormal);
        if (!Thread) {
            SetError(TEXT("Unable to create GStreamer worker thread"));
            return false;
        }
        return true;
    }

    void RequestStop()
    {
        bStopRequested.store(true, std::memory_order_release);
        const EFixedWingVideoStreamState CurrentState =
            State.load(std::memory_order_acquire);
        if (CurrentState == EFixedWingVideoStreamState::Starting ||
            CurrentState == EFixedWingVideoStreamState::Streaming) {
            State.store(EFixedWingVideoStreamState::Stopping, std::memory_order_release);
        }
        if (WakeEvent) {
            WakeEvent->Trigger();
        }
    }

    void EnqueueFrame(FFixedWingVideoFrame&& Frame)
    {
        FrameQueue.Enqueue(MoveTemp(Frame));
        if (WakeEvent) {
            WakeEvent->Trigger();
        }
    }

    EFixedWingVideoStreamState GetState() const
    {
        return State.load(std::memory_order_acquire);
    }

    uint64 GetFramesSent() const
    {
        return FramesSent.load(std::memory_order_acquire);
    }

    float GetOutputFramesPerSecond() const
    {
        return OutputFramesPerSecond.load(std::memory_order_acquire);
    }

    uint64 GetDroppedFrames() const
    {
        return FrameQueue.GetDroppedFrameCount();
    }

    int32 GetQueueDepth() const
    {
        return FrameQueue.Num();
    }

    FString GetLastError() const
    {
        FScopeLock Lock(&StatusMutex);
        return LastError;
    }

    virtual uint32 Run() override
    {
        if (!LaunchProcess()) {
            return 1;
        }

        State.store(EFixedWingVideoStreamState::Streaming, std::memory_order_release);
        double FpsWindowStartSeconds = FPlatformTime::Seconds();
        uint64 FramesInWindow = 0;
        bool bTransportFailure = false;

        while (!bStopRequested.load(std::memory_order_acquire)) {
            DrainProcessOutput();

            const double LoopNowSeconds = FPlatformTime::Seconds();
            const double LoopWindowDuration =
                LoopNowSeconds - FpsWindowStartSeconds;
            if (LoopWindowDuration >= 1.0) {
                OutputFramesPerSecond.store(
                    static_cast<float>(
                        FramesInWindow / LoopWindowDuration),
                    std::memory_order_release);
                FramesInWindow = 0;
                FpsWindowStartSeconds = LoopNowSeconds;
            }

            if (!FPlatformProcess::IsProcRunning(ProcessHandle)) {
                SetError(TEXT("GStreamer process exited unexpectedly"));
                bTransportFailure = true;
                break;
            }

            FFixedWingVideoFrame Frame;
            if (!FrameQueue.DequeueLatest(Frame)) {
                if (WakeEvent) {
                    WakeEvent->Wait(10);
                }
                continue;
            }

            if (Frame.BgraBytes.Num() != ExpectedFrameBytes) {
                SetError(FString::Printf(
                    TEXT("Rejected frame %llu: expected %d BGRA bytes, received %d"),
                    static_cast<unsigned long long>(Frame.FrameNumber),
                    ExpectedFrameBytes,
                    Frame.BgraBytes.Num()));
                bTransportFailure = true;
                break;
            }

            if (!WriteFrame(Frame.BgraBytes)) {
                if (!bStopRequested.load(std::memory_order_acquire)) {
                    SetError(TEXT("Failed to write a complete frame to GStreamer stdin"));
                    bTransportFailure = true;
                }
                break;
            }

            const uint64 PreviousFramesSent =
                FramesSent.fetch_add(1, std::memory_order_relaxed);
            if (PreviousFramesSent == 0) {
                UE_LOG(
                    LogFixedWingSim,
                    Log,
                    TEXT("GStreamer accepted first fixed-wing BGRA frame (%d bytes)"),
                    ExpectedFrameBytes);
            }
            ++FramesInWindow;
        }

        ShutdownProcessGracefully();
        FrameQueue.Empty();
        OutputFramesPerSecond.store(0.0f, std::memory_order_release);

        if (!bTransportFailure) {
            State.store(EFixedWingVideoStreamState::Disabled, std::memory_order_release);
        }
        return bTransportFailure ? 1 : 0;
    }

    virtual void Stop() override
    {
        RequestStop();
    }

private:
    bool LaunchProcess()
    {
        if (!FPlatformProcess::CreatePipe(OutputPipeRead, OutputPipeWrite, false)) {
            SetError(TEXT("Unable to create GStreamer stdout/stderr pipe"));
            return false;
        }
        if (!FPlatformProcess::CreatePipe(InputPipeRead, InputPipeWrite, true)) {
            SetError(TEXT("Unable to create GStreamer stdin pipe"));
            ClosePipes();
            return false;
        }
        if (!ConfigureInputPipeForBoundedWrites()) {
            ClosePipes();
            return false;
        }

        ProcessHandle = FPlatformProcess::CreateProc(
            *Executable,
            *Arguments,
            false,
            true,
            true,
            &ProcessId,
            0,
            nullptr,
            OutputPipeWrite,
            InputPipeRead,
            OutputPipeWrite);

        if (!ProcessHandle.IsValid()) {
            SetError(FString::Printf(
                TEXT("Unable to launch GStreamer executable '%s'"),
                *Executable));
            ClosePipes();
            return false;
        }

        UE_LOG(
            LogFixedWingSim,
            Log,
            TEXT("GStreamer process started (PID %u): %s %s"),
            ProcessId,
            *Executable,
            *Arguments);
        return true;
    }

    bool ConfigureInputPipeForBoundedWrites()
    {
#if PLATFORM_LINUX
        FPipeHandle* const PipeHandle =
            static_cast<FPipeHandle*>(InputPipeWrite);
        if (!PipeHandle) {
            SetError(TEXT("GStreamer stdin write pipe is unavailable"));
            return false;
        }

        const int PipeDescriptor = PipeHandle->GetHandle();
        const int CurrentFlags = fcntl(PipeDescriptor, F_GETFL, 0);
        if (CurrentFlags == -1 ||
            fcntl(PipeDescriptor, F_SETFL, CurrentFlags | O_NONBLOCK) == -1) {
            SetError(FString::Printf(
                TEXT("Unable to make GStreamer stdin non-blocking (errno=%d)"),
                errno));
            return false;
        }
#endif
        return true;
    }

    bool WriteFrame(const TArray<uint8>& Bytes)
    {
        constexpr int32 WriteChunkBytes = 64 * 1024;
        constexpr double MaximumFrameWriteSeconds = 0.5;
        const double WriteDeadline =
            FPlatformTime::Seconds() + MaximumFrameWriteSeconds;
        int32 Offset = 0;

        while (Offset < Bytes.Num()) {
            if (bStopRequested.load(std::memory_order_acquire)) {
                return false;
            }

            if (FPlatformTime::Seconds() >= WriteDeadline) {
                UE_LOG(
                    LogFixedWingSim,
                    Warning,
                    TEXT("Timed out writing a fixed-wing video frame to GStreamer"));
                return false;
            }

            const int32 Requested = FMath::Min(WriteChunkBytes, Bytes.Num() - Offset);
            int32 Written = 0;
            FPlatformProcess::WritePipe(
                InputPipeWrite,
                Bytes.GetData() + Offset,
                Requested,
                &Written);

            if (Written > Requested) {
                return false;
            }

            if (Written > 0) {
                Offset += Written;
                continue;
            }

            if (bStopRequested.load(std::memory_order_acquire) ||
                !ProcessHandle.IsValid() ||
                !FPlatformProcess::IsProcRunning(ProcessHandle)) {
                return false;
            }

            FPlatformProcess::SleepNoStats(0.001f);
        }

        return true;
    }

    void DrainProcessOutput()
    {
        if (!OutputPipeRead) {
            return;
        }

        FString Output = FPlatformProcess::ReadPipe(OutputPipeRead);
        Output.TrimStartAndEndInline();
        if (!Output.IsEmpty()) {
            {
                FScopeLock Lock(&StatusMutex);
                LastProcessOutput = Output.Right(1024);
            }
            UE_LOG(LogFixedWingSim, Warning, TEXT("GStreamer: %s"), *Output);
        }
    }

    bool WaitForProcessExit(const double TimeoutSeconds)
    {
        const double Deadline =
            FPlatformTime::Seconds() + FMath::Max(0.0, TimeoutSeconds);
        while (ProcessHandle.IsValid() &&
               FPlatformProcess::IsProcRunning(ProcessHandle)) {
            if (FPlatformTime::Seconds() >= Deadline) {
                return false;
            }
            DrainProcessOutput();
            FPlatformProcess::SleepNoStats(0.01f);
        }
        return true;
    }

    void ForceKillProcess()
    {
        if (!ProcessHandle.IsValid()) {
            return;
        }

#if PLATFORM_LINUX
        if (kill(static_cast<pid_t>(ProcessId), SIGKILL) != 0 &&
            errno != ESRCH) {
            UE_LOG(
                LogFixedWingSim,
                Error,
                TEXT("Unable to force kill GStreamer PID %u (errno=%d)"),
                ProcessId,
                errno);
        }
#else
        FPlatformProcess::TerminateProc(ProcessHandle, false);
#endif
    }

    void ShutdownProcessGracefully()
    {
        // Closing stdin delivers EOS to fdsrc. This gives splitmuxsink a chance
        // to finalize the current MP4 fragment before the bounded escalation path.
        if (InputPipeRead || InputPipeWrite) {
            FPlatformProcess::ClosePipe(InputPipeRead, InputPipeWrite);
            InputPipeRead = nullptr;
            InputPipeWrite = nullptr;
        }

        if (!WaitForProcessExit(2.0)) {
            UE_LOG(
                LogFixedWingSim,
                Warning,
                TEXT("GStreamer did not stop after stdin EOS; terminating PID %u"),
                ProcessId);
            FPlatformProcess::TerminateProc(ProcessHandle, false);
        }

        if (!WaitForProcessExit(0.5)) {
            UE_LOG(
                LogFixedWingSim,
                Warning,
                TEXT("GStreamer ignored termination request; force killing PID %u"),
                ProcessId);
            ForceKillProcess();
        }

        const bool bProcessExited = WaitForProcessExit(0.5);
        if (!bProcessExited) {
            // Avoid FPlatformProcess::CloseProc here: on Linux it waits
            // indefinitely for a still-running child. The process handle is
            // intentionally abandoned only after EOS, SIGTERM, and SIGKILL
            // deadlines have all failed.
            UE_LOG(
                LogFixedWingSim,
                Error,
                TEXT("GStreamer PID %u did not exit after force kill; abandoning handle"),
                ProcessId);
            ProcessHandle.Reset();
        }

        DrainProcessOutput();
        if (ProcessHandle.IsValid()) {
            FPlatformProcess::CloseProc(ProcessHandle);
            ProcessHandle.Reset();
        }
        ClosePipes();
    }

    void ClosePipes()
    {
        if (InputPipeRead || InputPipeWrite) {
            FPlatformProcess::ClosePipe(InputPipeRead, InputPipeWrite);
        }
        if (OutputPipeRead || OutputPipeWrite) {
            FPlatformProcess::ClosePipe(OutputPipeRead, OutputPipeWrite);
        }
        InputPipeRead = nullptr;
        InputPipeWrite = nullptr;
        OutputPipeRead = nullptr;
        OutputPipeWrite = nullptr;
    }

    void SetError(const FString& Error)
    {
        {
            FScopeLock Lock(&StatusMutex);
            LastError = Error;
            if (!LastProcessOutput.IsEmpty()) {
                LastError += TEXT(" | ");
                LastError += LastProcessOutput;
            }
        }
        State.store(EFixedWingVideoStreamState::Error, std::memory_order_release);
        UE_LOG(LogFixedWingSim, Error, TEXT("Fixed-wing video: %s"), *Error);
    }

    FString Executable;
    FString Arguments;
    int32 ExpectedFrameBytes = 0;
    FFixedWingVideoFrameDropQueue FrameQueue;

    FEvent* WakeEvent = nullptr;
    FRunnableThread* Thread = nullptr;
    FProcHandle ProcessHandle;
    uint32 ProcessId = 0;
    void* InputPipeRead = nullptr;
    void* InputPipeWrite = nullptr;
    void* OutputPipeRead = nullptr;
    void* OutputPipeWrite = nullptr;

    std::atomic<bool> bStopRequested{ false };
    std::atomic<EFixedWingVideoStreamState> State{
        EFixedWingVideoStreamState::Disabled
    };
    std::atomic<uint64> FramesSent{ 0 };
    std::atomic<float> OutputFramesPerSecond{ 0.0f };

    mutable FCriticalSection StatusMutex;
    FString LastError;
    FString LastProcessOutput;
};

struct FFixedWingPendingTextureReadback
{
    int32 Width = 0;
    int32 Height = 0;
    uint64 FrameNumber = 0;
    double CaptureTimeSeconds = 0.0;

    std::atomic<bool> bStarted{ false };
    std::atomic<bool> bFinishQueued{ false };
    std::atomic<bool> bComplete{ false };
    std::atomic<bool> bFailed{ false };
    std::atomic<bool> bCancelled{ false };

    // Created, locked, unlocked, and destroyed only by render commands.
    TUniquePtr<FRHIGPUTextureReadback> Readback;
    TArray<uint8> BgraBytes;
    bool bSwapRedBlue = false;
};

void FinishTextureReadback_RenderThread(
    const TSharedPtr<FFixedWingPendingTextureReadback, ESPMode::ThreadSafe>& Pending)
{
    check(IsInRenderingThread());

    if (!Pending->Readback) {
        Pending->bFailed.store(true, std::memory_order_relaxed);
        Pending->bComplete.store(true, std::memory_order_release);
        return;
    }

    int32 RowPitchPixels = 0;
    int32 BufferHeight = 0;
    void* SourceData = Pending->Readback->Lock(RowPitchPixels, &BufferHeight);

    if (!SourceData ||
        RowPitchPixels < Pending->Width ||
        BufferHeight < Pending->Height) {
        Pending->bFailed.store(true, std::memory_order_relaxed);
    }
    else if (!Pending->bCancelled.load(std::memory_order_relaxed)) {
        const int32 DestinationRowBytes = Pending->Width * 4;
        Pending->BgraBytes.SetNumUninitialized(
            DestinationRowBytes * Pending->Height);

        const uint8* SourceBytes = static_cast<const uint8*>(SourceData);
        uint8* DestinationBytes = Pending->BgraBytes.GetData();
        const int32 SourceRowBytes = RowPitchPixels * 4;

        for (int32 Row = 0; Row < Pending->Height; ++Row) {
            FMemory::Memcpy(
                DestinationBytes + Row * DestinationRowBytes,
                SourceBytes + Row * SourceRowBytes,
                DestinationRowBytes);
        }

        if (Pending->bSwapRedBlue) {
            FColor* Pixels =
                reinterpret_cast<FColor*>(Pending->BgraBytes.GetData());
            const int32 PixelCount = Pending->Width * Pending->Height;
            for (int32 PixelIndex = 0; PixelIndex < PixelCount; ++PixelIndex) {
                Swap(Pixels[PixelIndex].R, Pixels[PixelIndex].B);
            }
        }
    }

    if (SourceData) {
        Pending->Readback->Unlock();
    }
    Pending->Readback.Reset();
    Pending->bComplete.store(true, std::memory_order_release);
}
} // namespace

class FFixedWingVideoStreamingImpl
{
public:
    bool Start(UTextureRenderTarget2D* InSource)
    {
        Source = InSource;
        const UFixedWingSimSettings* Settings = GetDefault<UFixedWingSimSettings>();
        if (!Settings || !Source) {
            LastError = TEXT("Video source render target or settings are unavailable");
            return false;
        }

        Width = Source->SizeX;
        Height = Source->SizeY;
        if (Width <= 0 || Height <= 0) {
            LastError = TEXT("Video source render target has invalid dimensions");
            return false;
        }

        FramesPerSecond = FMath::Clamp(Settings->VideoFramesPerSecond, 1, 60);
        CaptureIntervalSeconds = 1.0 / static_cast<double>(FramesPerSecond);
        MaximumPendingReadbacks =
            FMath::Clamp(Settings->MaximumPendingGpuReadbacks, 1, 8);

        FString Executable = Settings->GStreamerExecutable;
        FString ExecutableOverride;
        if (FParse::Value(
                FCommandLine::Get(),
                TEXT("FixedWingGStreamer="),
                ExecutableOverride) &&
            !ExecutableOverride.IsEmpty()) {
            Executable = MoveTemp(ExecutableOverride);
        }

        FString DestinationAddress = Settings->VideoDestinationAddress;
        FString AddressOverride;
        if (FParse::Value(
                FCommandLine::Get(),
                TEXT("FixedWingVideoHost="),
                AddressOverride) &&
            !AddressOverride.IsEmpty()) {
            DestinationAddress = MoveTemp(AddressOverride);
        }

        int32 DestinationPort =
            FMath::Clamp(Settings->VideoDestinationPort, 1, 65535);
        int32 PortOverride = 0;
        if (FParse::Value(
                FCommandLine::Get(),
                TEXT("FixedWingVideoPort="),
                PortOverride)) {
            if (PortOverride < 1 || PortOverride > 65535) {
                LastError = FString::Printf(
                    TEXT("Invalid -FixedWingVideoPort=%d; expected 1..65535"),
                    PortOverride);
                return false;
            }
            DestinationPort = PortOverride;
        }

        FString RecordingOverride;
        const bool bHasRecordingOverride = FParse::Value(
            FCommandLine::Get(),
            TEXT("FixedWingVideoRecord="),
            RecordingOverride);
        if (bHasRecordingOverride && !RecordingOverride.IsEmpty()) {
            RecordingDirectory = MoveTemp(RecordingOverride);
        }

        const bool bRecord =
            Settings->bRecordVideo ||
            FParse::Param(FCommandLine::Get(), TEXT("FixedWingRecordVideo")) ||
            bHasRecordingOverride;

        if (bRecord) {
            ResolveRecordingDirectory(*Settings);
            if (!IFileManager::Get().MakeDirectory(
                    *RecordingDirectory,
                    true)) {
                LastError = FString::Printf(
                    TEXT("Unable to create video recording directory '%s'"),
                    *RecordingDirectory);
                return false;
            }
            RecordingPattern =
                FFixedWingGStreamerPipeline::MakeSplitRecordingPattern(
                    RecordingDirectory);
        }

        FFixedWingGStreamerPipelineConfig PipelineConfig;
        PipelineConfig.Width = Width;
        PipelineConfig.Height = Height;
        PipelineConfig.FramesPerSecond = FramesPerSecond;
        PipelineConfig.BitrateKbps = Settings->VideoBitrateKbps;
        PipelineConfig.EncoderQueueFrames =
            Settings->MaximumEncoderQueueFrames;
        PipelineConfig.DestinationAddress = DestinationAddress;
        PipelineConfig.DestinationPort = DestinationPort;
        PipelineConfig.RecordingPattern = RecordingPattern;

        Destination = FString::Printf(
            TEXT("rtp://%s:%d"),
            *DestinationAddress,
            DestinationPort);

        const FString Arguments =
            FFixedWingGStreamerPipeline::BuildArguments(PipelineConfig);
        const int32 FrameBytes = Width * Height * 4;

        Worker = MakeUnique<FFixedWingGStreamerWorker>(
            MoveTemp(Executable),
            Arguments,
            FrameBytes,
            FMath::Clamp(Settings->MaximumEncoderQueueFrames, 1, 8));
        if (!Worker->Start()) {
            LastError = Worker->GetLastError();
            Worker.Reset();
            return false;
        }

        NextCaptureSeconds = FPlatformTime::Seconds();
        bRunning = true;
        return true;
    }

    void Stop()
    {
        bRunning = false;

        for (const TSharedPtr<
                 FFixedWingPendingTextureReadback,
                 ESPMode::ThreadSafe>& Pending : PendingReadbacks) {
            Pending->bCancelled.store(true, std::memory_order_release);

            if (!Pending->bFinishQueued.exchange(
                    true,
                    std::memory_order_acq_rel)) {
                ENQUEUE_RENDER_COMMAND(FixedWingCancelVideoReadback)(
                    [Pending](FRHICommandListImmediate&) {
                        FinishTextureReadback_RenderThread(Pending);
                    });
            }
        }
        PendingReadbacks.Reset();

        if (Worker) {
            Worker->RequestStop();
            Worker.Reset();
        }
    }

    void Tick()
    {
        const double NowSeconds = FPlatformTime::Seconds();
        PollReadbacks();

        if (!bRunning ||
            !Worker ||
            Worker->GetState() == EFixedWingVideoStreamState::Error ||
            NowSeconds < NextCaptureSeconds) {
            return;
        }

        // Never catch up by emitting a burst; old time slots are discarded.
        NextCaptureSeconds = NowSeconds + CaptureIntervalSeconds;

        if (PendingReadbacks.Num() >= MaximumPendingReadbacks) {
            ++DroppedGpuCaptureRequests;
            return;
        }

        QueueTextureReadback(NowSeconds);
    }

    FFixedWingVideoStreamStatus GetStatus() const
    {
        FFixedWingVideoStreamStatus Status;
        Status.Destination = Destination;
        Status.RecordingPath = RecordingPattern;
        Status.PendingGpuReadbacks = PendingReadbacks.Num();
        Status.DroppedFrames =
            static_cast<int64>(DroppedGpuCaptureRequests);
        Status.LastError = LastError;

        if (Worker) {
            Status.State = Worker->GetState();
            Status.bRecording =
                !RecordingPattern.IsEmpty() &&
                Status.State == EFixedWingVideoStreamState::Streaming;
            Status.FramesSent = static_cast<int64>(Worker->GetFramesSent());
            Status.DroppedFrames +=
                static_cast<int64>(Worker->GetDroppedFrames());
            Status.EncoderQueueDepth = Worker->GetQueueDepth();
            Status.OutputFramesPerSecond =
                Worker->GetOutputFramesPerSecond();
            const FString WorkerError = Worker->GetLastError();
            if (!WorkerError.IsEmpty()) {
                Status.LastError = WorkerError;
            }
        }
        else {
            Status.State = LastError.IsEmpty()
                               ? EFixedWingVideoStreamState::Disabled
                               : EFixedWingVideoStreamState::Error;
        }
        return Status;
    }

private:
    void ResolveRecordingDirectory(const UFixedWingSimSettings& Settings)
    {
        if (RecordingDirectory.IsEmpty()) {
            RecordingDirectory = Settings.VideoRecordingDirectory.Path;
        }

        if (RecordingDirectory.IsEmpty()) {
            FParse::Value(
                FCommandLine::Get(),
                TEXT("FixedWingRunDir="),
                RecordingDirectory);
        }

        if (RecordingDirectory.IsEmpty()) {
            FString AbsoluteLogPath;
            if (FParse::Value(
                    FCommandLine::Get(),
                    TEXT("abslog="),
                    AbsoluteLogPath)) {
                RecordingDirectory = FPaths::GetPath(AbsoluteLogPath);
            }
        }

        if (RecordingDirectory.IsEmpty()) {
            RecordingDirectory = FPaths::Combine(
                FPaths::ProjectSavedDir(),
                TEXT("FixedWingSim"),
                TEXT("Runs"),
                FDateTime::UtcNow().ToString(TEXT("%Y%m%dT%H%M%SZ")));
        }

        RecordingDirectory =
            FPaths::ConvertRelativePathToFull(RecordingDirectory);
        FPaths::NormalizeDirectoryName(RecordingDirectory);
    }

    void QueueTextureReadback(const double CaptureTimeSeconds)
    {
        if (!Source || Source->SizeX != Width || Source->SizeY != Height) {
            LastError =
                TEXT("Video render target dimensions changed while streaming");
            ++DroppedGpuCaptureRequests;
            return;
        }

        FTextureRenderTargetResource* RenderTargetResource =
            Source->GameThread_GetRenderTargetResource();
        if (!RenderTargetResource) {
            LastError = TEXT("Video render target resource is unavailable");
            ++DroppedGpuCaptureRequests;
            return;
        }

        TSharedPtr<FFixedWingPendingTextureReadback, ESPMode::ThreadSafe>
            Pending =
                MakeShared<
                    FFixedWingPendingTextureReadback,
                    ESPMode::ThreadSafe>();
        Pending->Width = Width;
        Pending->Height = Height;
        Pending->FrameNumber = NextFrameNumber++;
        Pending->CaptureTimeSeconds = CaptureTimeSeconds;
        PendingReadbacks.Add(Pending);

        ENQUEUE_RENDER_COMMAND(FixedWingStartVideoReadback)(
            [Pending, RenderTargetResource](
                FRHICommandListImmediate& RHICmdList) {
                if (Pending->bCancelled.load(std::memory_order_acquire)) {
                    Pending->bComplete.store(true, std::memory_order_release);
                    return;
                }

                const FTextureRHIRef& TextureRhi =
                    RenderTargetResource->GetRenderTargetTexture();
                FRHITexture* SourceTexture = TextureRhi.GetReference();
                if (!SourceTexture ||
                    SourceTexture->IsMultisampled() ||
                    (SourceTexture->GetFormat() != PF_B8G8R8A8 &&
                     SourceTexture->GetFormat() != PF_R8G8B8A8)) {
                    Pending->bFailed.store(true, std::memory_order_relaxed);
                    Pending->bComplete.store(true, std::memory_order_release);
                    return;
                }

                Pending->bSwapRedBlue =
                    SourceTexture->GetFormat() == PF_R8G8B8A8 ||
                    IsOpenGLPlatform(GMaxRHIShaderPlatform);
                Pending->Readback =
                    MakeUnique<FRHIGPUTextureReadback>(
                        TEXT("FixedWingVideoReadback"));
                RHICmdList.Transition(
                    FRHITransitionInfo(
                        SourceTexture,
                        ERHIAccess::SRVMask,
                        ERHIAccess::CopySrc));
                Pending->Readback->EnqueueCopy(
                    RHICmdList,
                    SourceTexture,
                    FIntVector::ZeroValue,
                    0,
                    FIntVector(Pending->Width, Pending->Height, 1));
                RHICmdList.Transition(
                    FRHITransitionInfo(
                        SourceTexture,
                        ERHIAccess::CopySrc,
                        ERHIAccess::SRVMask));
                Pending->bStarted.store(true, std::memory_order_release);
            });
    }

    void PollReadbacks()
    {
        for (int32 Index = PendingReadbacks.Num() - 1;
             Index >= 0;
             --Index) {
            const TSharedPtr<
                FFixedWingPendingTextureReadback,
                ESPMode::ThreadSafe>& Pending = PendingReadbacks[Index];

            if (Pending->bComplete.load(std::memory_order_acquire)) {
                if (!Pending->bFailed.load(std::memory_order_relaxed) &&
                    !Pending->bCancelled.load(std::memory_order_relaxed) &&
                    Worker) {
                    FFixedWingVideoFrame Frame;
                    Frame.BgraBytes = MoveTemp(Pending->BgraBytes);
                    Frame.FrameNumber = Pending->FrameNumber;
                    Frame.CaptureTimeSeconds = Pending->CaptureTimeSeconds;
                    Worker->EnqueueFrame(MoveTemp(Frame));
                }
                else {
                    ++DroppedGpuCaptureRequests;
                }
                PendingReadbacks.RemoveAt(
                    Index,
                    1,
                    EAllowShrinking::No);
                continue;
            }

            if (Pending->bStarted.load(std::memory_order_acquire) &&
                !Pending->bFinishQueued.load(std::memory_order_relaxed) &&
                Pending->Readback &&
                Pending->Readback->IsReady() &&
                !Pending->bFinishQueued.exchange(
                    true,
                    std::memory_order_acq_rel)) {
                ENQUEUE_RENDER_COMMAND(FixedWingFinishVideoReadback)(
                    [Pending](FRHICommandListImmediate&) {
                        FinishTextureReadback_RenderThread(Pending);
                    });
            }
        }
    }

    UTextureRenderTarget2D* Source = nullptr;
    TUniquePtr<FFixedWingGStreamerWorker> Worker;
    TArray<
        TSharedPtr<
            FFixedWingPendingTextureReadback,
            ESPMode::ThreadSafe>>
        PendingReadbacks;

    int32 Width = 0;
    int32 Height = 0;
    int32 FramesPerSecond = 30;
    int32 MaximumPendingReadbacks = 2;
    double CaptureIntervalSeconds = 1.0 / 30.0;
    double NextCaptureSeconds = 0.0;
    uint64 NextFrameNumber = 0;
    uint64 DroppedGpuCaptureRequests = 0;
    bool bRunning = false;

    FString Destination;
    FString RecordingDirectory;
    FString RecordingPattern;
    FString LastError;
};

UFixedWingVideoStreamingComponent::UFixedWingVideoStreamingComponent()
{
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
}

UFixedWingVideoStreamingComponent::~UFixedWingVideoStreamingComponent()
{
    if (Implementation) {
        Implementation->Stop();
        Implementation.Reset();
    }
}

void UFixedWingVideoStreamingComponent::SetSourceRenderTarget(
    UTextureRenderTarget2D* InRenderTarget)
{
    if (Implementation) {
        StopStreaming();
    }
    SourceRenderTarget = InRenderTarget;
}

bool UFixedWingVideoStreamingComponent::StartStreaming()
{
    StopStreaming();

    const UFixedWingSimSettings* Settings =
        GetDefault<UFixedWingSimSettings>();
    if (!Settings ||
        !Settings->bEnableVideoStreaming ||
        FParse::Param(FCommandLine::Get(), TEXT("FixedWingDisableVideo"))) {
        return false;
    }

    Implementation = MakePimpl<FFixedWingVideoStreamingImpl>();
    if (!Implementation->Start(SourceRenderTarget)) {
        const FFixedWingVideoStreamStatus Status =
            Implementation->GetStatus();
        UE_LOG(
            LogFixedWingSim,
            Error,
            TEXT("Unable to start fixed-wing video: %s"),
            *Status.LastError);
        return false;
    }
    return true;
}

void UFixedWingVideoStreamingComponent::StopStreaming()
{
    if (Implementation) {
        Implementation->Stop();
        Implementation.Reset();
    }
}

bool UFixedWingVideoStreamingComponent::IsStreaming() const
{
    return Implementation &&
           Implementation->GetStatus().State ==
               EFixedWingVideoStreamState::Streaming;
}

FFixedWingVideoStreamStatus
UFixedWingVideoStreamingComponent::GetStreamStatus() const
{
    return Implementation
               ? Implementation->GetStatus()
               : FFixedWingVideoStreamStatus();
}

void UFixedWingVideoStreamingComponent::EndPlay(
    const EEndPlayReason::Type EndPlayReason)
{
    StopStreaming();
    Super::EndPlay(EndPlayReason);
}

void UFixedWingVideoStreamingComponent::TickComponent(
    const float DeltaTime,
    const ELevelTick TickType,
    FActorComponentTickFunction* ThisTickFunction)
{
    Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
    if (Implementation) {
        Implementation->Tick();
    }
}
