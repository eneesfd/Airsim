#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"

#include "FixedWingAirSimCameraAdapterComponent.generated.h"

class APIPCamera;
class USceneComponent;

#if WITH_DEV_AUTOMATION_TESTS
struct FFixedWingAirSimCameraAdapterTestAccess;
#endif

UENUM(BlueprintType)
enum class EFixedWingAirSimCameraSyncState : uint8
{
    Disabled,
    WaitingForSourcePose,
    WaitingForSimMode,
    WaitingForCamera,
    Synchronized,
    Stale
};

USTRUCT(BlueprintType)
struct FIXEDWINGSIM_API FFixedWingAirSimCameraSyncStatus
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly, Category = "FixedWingSim|AirSim Dataset")
    EFixedWingAirSimCameraSyncState State =
        EFixedWingAirSimCameraSyncState::Disabled;

    UPROPERTY(BlueprintReadOnly, Category = "FixedWingSim|AirSim Dataset")
    FString CameraName;

    UPROPERTY(BlueprintReadOnly, Category = "FixedWingSim|AirSim Dataset")
    FString LastIssue;

    UPROPERTY(BlueprintReadOnly, Category = "FixedWingSim|AirSim Dataset")
    double LastSuccessfulSyncAgeSeconds = -1.0;
};

/**
 * Optional pose-only bridge to an AirSim ExternalCameras entry.
 *
 * The adapter copies the native SceneCapture world pose to APIPCamera. It does
 * not create a vehicle, register a physics body, call setCameraPose(), or feed
 * any state back into the fixed-wing pawn.
 */
UCLASS(
    ClassGroup = (FixedWingSim),
    BlueprintType,
    meta = (BlueprintSpawnableComponent))
class FIXEDWINGSIM_API UFixedWingAirSimCameraAdapterComponent final
    : public UActorComponent
{
    GENERATED_BODY()

public:
    UFixedWingAirSimCameraAdapterComponent();

    void Configure(
        bool bInEnabled,
        const FString& InCameraName,
        float InRetrySeconds,
        float InStaleWarningSeconds);

    /**
     * Called on the game thread after the native camera mount is updated.
     * A stale aircraft pose blocks writes so frozen data is never advertised as
     * a newly synchronized dataset frame.
     */
    void SynchronizeToSource(
        const USceneComponent* SourceCamera,
        bool bSourcePoseFresh);

    UFUNCTION(BlueprintPure, Category = "FixedWingSim|AirSim Dataset")
    FFixedWingAirSimCameraSyncStatus GetSyncStatus() const;

    UFUNCTION(BlueprintPure, Category = "FixedWingSim|AirSim Dataset")
    bool IsSynchronized() const;

protected:
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
#if WITH_DEV_AUTOMATION_TESTS
    friend struct FFixedWingAirSimCameraAdapterTestAccess;
#endif

    bool ResolveDatasetCamera(double NowSeconds);
    void SetUnavailable(
        EFixedWingAirSimCameraSyncState WaitingState,
        const FString& Issue,
        double NowSeconds);
    void MaybeLogStale(double NowSeconds);

    bool bEnabled = false;
    FString CameraName = TEXT("FixedWingDatasetCamera");
    float RetrySeconds = 1.0f;
    float StaleWarningSeconds = 5.0f;

    TWeakObjectPtr<APIPCamera> DatasetCamera;
    EFixedWingAirSimCameraSyncState State =
        EFixedWingAirSimCameraSyncState::Disabled;
    FString LastIssue;
    double EnabledSinceSeconds = 0.0;
    double LastSuccessfulSyncSeconds = -1.0;
    double NextResolveSeconds = 0.0;
    double NextStaleLogSeconds = 0.0;
};
