#include "FixedWingAirSimCameraAdapterComponent.h"

#include "FixedWingSimLog.h"

#include "Components/SceneComponent.h"
#include "EngineUtils.h"
#include "HAL/PlatformTime.h"

THIRD_PARTY_INCLUDES_START
#include "PIPCamera.h"
#include "SimMode/SimModeBase.h"
THIRD_PARTY_INCLUDES_END

#include <string>

UFixedWingAirSimCameraAdapterComponent::
    UFixedWingAirSimCameraAdapterComponent()
{
    PrimaryComponentTick.bCanEverTick = false;
}

void UFixedWingAirSimCameraAdapterComponent::Configure(
    const bool bInEnabled,
    const FString& InCameraName,
    const float InRetrySeconds,
    const float InStaleWarningSeconds)
{
    bEnabled = bInEnabled;
    CameraName = InCameraName.TrimStartAndEnd();
    if (CameraName.IsEmpty()) {
        CameraName = TEXT("FixedWingDatasetCamera");
    }
    RetrySeconds = FMath::Max(0.1f, InRetrySeconds);
    StaleWarningSeconds = FMath::Max(0.5f, InStaleWarningSeconds);

    DatasetCamera.Reset();
    LastIssue.Reset();
    LastSuccessfulSyncSeconds = -1.0;

    const double NowSeconds = FPlatformTime::Seconds();
    EnabledSinceSeconds = NowSeconds;
    NextResolveSeconds = NowSeconds;
    NextStaleLogSeconds = NowSeconds + StaleWarningSeconds;
    State = bEnabled
                ? EFixedWingAirSimCameraSyncState::WaitingForSimMode
                : EFixedWingAirSimCameraSyncState::Disabled;

    if (bEnabled) {
        UE_LOG(
            LogFixedWingSim,
            Log,
            TEXT("AirSim dataset camera pose sync enabled for '%s'"),
            *CameraName);
    }
}

void UFixedWingAirSimCameraAdapterComponent::SynchronizeToSource(
    const USceneComponent* SourceCamera,
    const bool bSourcePoseFresh)
{
    if (!bEnabled) {
        return;
    }

    const double NowSeconds = FPlatformTime::Seconds();
    if (!bSourcePoseFresh) {
        SetUnavailable(
            EFixedWingAirSimCameraSyncState::WaitingForSourcePose,
            TEXT("aircraft telemetry pose is stale or unavailable"),
            NowSeconds);
        MaybeLogStale(NowSeconds);
        return;
    }

    if (!IsValid(SourceCamera) ||
        SourceCamera->GetWorld() != GetWorld()) {
        SetUnavailable(
            EFixedWingAirSimCameraSyncState::Stale,
            TEXT("native source camera is unavailable"),
            NowSeconds);
        MaybeLogStale(NowSeconds);
        return;
    }

    if (!DatasetCamera.IsValid() &&
        State == EFixedWingAirSimCameraSyncState::Synchronized) {
        SetUnavailable(
            EFixedWingAirSimCameraSyncState::Stale,
            FString::Printf(
                TEXT("AirSim external camera '%s' was destroyed"),
                *CameraName),
            NowSeconds);
    }

    if (!DatasetCamera.IsValid() &&
        NowSeconds >= NextResolveSeconds) {
        ResolveDatasetCamera(NowSeconds);
    }

    APIPCamera* Camera = DatasetCamera.Get();
    if (!IsValid(Camera) ||
        Camera->GetWorld() != GetWorld()) {
        DatasetCamera.Reset();
        MaybeLogStale(NowSeconds);
        return;
    }

    const FQuat SourceRotation = SourceCamera->GetComponentQuat();
    const FVector SourceLocation = SourceCamera->GetComponentLocation();
    if (SourceRotation.ContainsNaN() ||
        !SourceRotation.IsNormalized() ||
        SourceLocation.ContainsNaN()) {
        SetUnavailable(
            EFixedWingAirSimCameraSyncState::Stale,
            TEXT("native source camera transform is non-finite or invalid"),
            NowSeconds);
        MaybeLogStale(NowSeconds);
        return;
    }

    const FTransform SourceWorldTransform(
        SourceRotation,
        SourceLocation,
        FVector::OneVector);
    if (!Camera->SetActorTransform(
            SourceWorldTransform,
            false,
            nullptr,
            ETeleportType::TeleportPhysics)) {
        SetUnavailable(
            EFixedWingAirSimCameraSyncState::Stale,
            FString::Printf(
                TEXT("AirSim external camera '%s' rejected the world transform"),
                *CameraName),
            NowSeconds);
        MaybeLogStale(NowSeconds);
        return;
    }

    const bool bWasSynchronized =
        State == EFixedWingAirSimCameraSyncState::Synchronized;
    State = EFixedWingAirSimCameraSyncState::Synchronized;
    LastIssue.Reset();
    LastSuccessfulSyncSeconds = NowSeconds;
    NextStaleLogSeconds = NowSeconds + StaleWarningSeconds;

    if (!bWasSynchronized) {
        UE_LOG(
            LogFixedWingSim,
            Log,
            TEXT("AirSim external camera '%s' synchronized to native bottom camera"),
            *CameraName);
    }
}

FFixedWingAirSimCameraSyncStatus
UFixedWingAirSimCameraAdapterComponent::GetSyncStatus() const
{
    FFixedWingAirSimCameraSyncStatus Status;
    Status.State = State;
    Status.CameraName = CameraName;
    Status.LastIssue = LastIssue;
    if (LastSuccessfulSyncSeconds >= 0.0) {
        Status.LastSuccessfulSyncAgeSeconds =
            FMath::Max(
                0.0,
                FPlatformTime::Seconds() -
                    LastSuccessfulSyncSeconds);
    }
    return Status;
}

bool UFixedWingAirSimCameraAdapterComponent::IsSynchronized() const
{
    return State == EFixedWingAirSimCameraSyncState::Synchronized &&
           DatasetCamera.IsValid();
}

void UFixedWingAirSimCameraAdapterComponent::EndPlay(
    const EEndPlayReason::Type EndPlayReason)
{
    DatasetCamera.Reset();
    State = EFixedWingAirSimCameraSyncState::Disabled;
    Super::EndPlay(EndPlayReason);
}

bool UFixedWingAirSimCameraAdapterComponent::ResolveDatasetCamera(
    const double NowSeconds)
{
    NextResolveSeconds = NowSeconds + RetrySeconds;

    // Do not trust AirSim's process-global raw SIMMODE pointer across world
    // teardown/restart. Resolve only a live actor owned by this world.
    ASimModeBase* SimMode = nullptr;
    for (TActorIterator<ASimModeBase> It(GetWorld()); It; ++It) {
        if (IsValid(*It) &&
            !It->HasAnyFlags(RF_ClassDefaultObject)) {
            SimMode = *It;
            break;
        }
    }
    if (!SimMode) {
        SetUnavailable(
            EFixedWingAirSimCameraSyncState::WaitingForSimMode,
            TEXT("ASimModeBase is not active in this world"),
            NowSeconds);
        return false;
    }

    const std::string CameraNameUtf8(TCHAR_TO_UTF8(*CameraName));
    APIPCamera* Camera =
        SimMode->getExternalCamera(CameraNameUtf8);
    if (!IsValid(Camera) ||
        Camera->GetWorld() != GetWorld()) {
        SetUnavailable(
            EFixedWingAirSimCameraSyncState::WaitingForCamera,
            FString::Printf(
                TEXT("AirSim external camera '%s' is not available"),
                *CameraName),
            NowSeconds);
        return false;
    }

    DatasetCamera = Camera;
    return true;
}

void UFixedWingAirSimCameraAdapterComponent::SetUnavailable(
    const EFixedWingAirSimCameraSyncState WaitingState,
    const FString& Issue,
    const double NowSeconds)
{
    const bool bLostSynchronization =
        State == EFixedWingAirSimCameraSyncState::Synchronized;
    const bool bHadSuccessfulSynchronization =
        LastSuccessfulSyncSeconds >= 0.0;
    State = bLostSynchronization ||
                    bHadSuccessfulSynchronization
                ? EFixedWingAirSimCameraSyncState::Stale
                : WaitingState;
    LastIssue = Issue;
    if (bLostSynchronization) {
        NextResolveSeconds = NowSeconds;
        UE_LOG(
            LogFixedWingSim,
            Warning,
            TEXT("AirSim dataset camera sync became stale: %s"),
            *Issue);
    }
}

void UFixedWingAirSimCameraAdapterComponent::MaybeLogStale(
    const double NowSeconds)
{
    if (NowSeconds < NextStaleLogSeconds) {
        return;
    }

    const double ReferenceSeconds =
        LastSuccessfulSyncSeconds >= 0.0
            ? LastSuccessfulSyncSeconds
            : EnabledSinceSeconds;
    const double StaleAgeSeconds =
        FMath::Max(0.0, NowSeconds - ReferenceSeconds);
    UE_LOG(
        LogFixedWingSim,
        Warning,
        TEXT("AirSim dataset camera '%s' has no synchronized pose for %.1f s: %s; retrying every %.1f s"),
        *CameraName,
        StaleAgeSeconds,
        LastIssue.IsEmpty() ? TEXT("camera unresolved") : *LastIssue,
        RetrySeconds);
    NextStaleLogSeconds = NowSeconds + StaleWarningSeconds;
}
