#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Templates/PimplPtr.h"

#include "FixedWingVideoStreamingComponent.generated.h"

class UTextureRenderTarget2D;
class FFixedWingVideoStreamingImpl;

UENUM(BlueprintType)
enum class EFixedWingVideoStreamState : uint8
{
    Disabled,
    Starting,
    Streaming,
    Stopping,
    Error
};

USTRUCT(BlueprintType)
struct FIXEDWINGSIM_API FFixedWingVideoStreamStatus
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly, Category = "Video")
    EFixedWingVideoStreamState State = EFixedWingVideoStreamState::Disabled;

    UPROPERTY(BlueprintReadOnly, Category = "Video")
    FString Destination;

    UPROPERTY(BlueprintReadOnly, Category = "Video")
    bool bRecording = false;

    UPROPERTY(BlueprintReadOnly, Category = "Video")
    FString RecordingPath;

    /** Raw frames successfully written to the GStreamer stdin transport. */
    UPROPERTY(BlueprintReadOnly, Category = "Video")
    int64 FramesSent = 0;

    UPROPERTY(BlueprintReadOnly, Category = "Video")
    int64 DroppedFrames = 0;

    UPROPERTY(BlueprintReadOnly, Category = "Video")
    int32 PendingGpuReadbacks = 0;

    UPROPERTY(BlueprintReadOnly, Category = "Video")
    int32 EncoderQueueDepth = 0;

    UPROPERTY(BlueprintReadOnly, Category = "Video")
    float OutputFramesPerSecond = 0.0f;

    UPROPERTY(BlueprintReadOnly, Category = "Video")
    FString LastError;
};

/**
 * Bounded asynchronous SceneCapture transport.
 *
 * GPU copies use FRHIGPUTextureReadback. Ready frames are copied on the render
 * thread, then a dedicated worker writes a bounded/drop-old FIFO to a child
 * gst-launch process. No ReadPixels, PNG compression, or unbounded queue runs
 * on the game thread.
 */
UCLASS(ClassGroup = "FixedWingSim", meta = (BlueprintSpawnableComponent))
class FIXEDWINGSIM_API UFixedWingVideoStreamingComponent final : public UActorComponent
{
    GENERATED_BODY()

public:
    UFixedWingVideoStreamingComponent();
    virtual ~UFixedWingVideoStreamingComponent() override;

    UFUNCTION(BlueprintCallable, Category = "FixedWingSim|Video")
    void SetSourceRenderTarget(UTextureRenderTarget2D* InRenderTarget);

    UFUNCTION(BlueprintCallable, Category = "FixedWingSim|Video")
    bool StartStreaming();

    UFUNCTION(BlueprintCallable, Category = "FixedWingSim|Video")
    void StopStreaming();

    UFUNCTION(BlueprintPure, Category = "FixedWingSim|Video")
    bool IsStreaming() const;

    UFUNCTION(BlueprintPure, Category = "FixedWingSim|Video")
    FFixedWingVideoStreamStatus GetStreamStatus() const;

protected:
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
    virtual void TickComponent(
        float DeltaTime,
        ELevelTick TickType,
        FActorComponentTickFunction* ThisTickFunction) override;

private:
    UPROPERTY(Transient)
    TObjectPtr<UTextureRenderTarget2D> SourceRenderTarget;

    TPimplPtr<FFixedWingVideoStreamingImpl> Implementation;
};
