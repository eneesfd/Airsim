#include "FixedWingVisualPawn.h"

#include "FixedWingAirSimCameraAdapterComponent.h"
#include "FixedWingCameraMountComponent.h"
#include "FixedWingSimLog.h"
#include "FixedWingSimSettings.h"
#include "FixedWingVideoStreamingComponent.h"
#include "MavlinkTelemetryReceiverComponent.h"
#include "Widgets/SFixedWingStatusOverlay.h"

#include "Components/SceneCaptureComponent2D.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/TextureRenderTarget2D.h"
#include "HAL/PlatformTime.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "UObject/ConstructorHelpers.h"

AFixedWingVisualPawn::AFixedWingVisualPawn()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickGroup = TG_PostPhysics;
    bReplicates = false;
    AutoPossessPlayer = EAutoReceiveInput::Disabled;

    AircraftFrameRoot = CreateDefaultSubobject<USceneComponent>(TEXT("AircraftFrameRoot"));
    SetRootComponent(AircraftFrameRoot);

    MeshAlignmentRoot = CreateDefaultSubobject<USceneComponent>(TEXT("MeshAlignmentRoot"));
    MeshAlignmentRoot->SetupAttachment(AircraftFrameRoot);

    AircraftMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("AircraftMesh"));
    AircraftMesh->SetupAttachment(MeshAlignmentRoot);

    ProxyFuselage = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ProxyFuselage"));
    ProxyFuselage->SetupAttachment(MeshAlignmentRoot);
    ProxyFuselage->SetRelativeScale3D(FVector(2.4, 0.22, 0.22));

    ProxyMainWing = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ProxyMainWing"));
    ProxyMainWing->SetupAttachment(MeshAlignmentRoot);
    ProxyMainWing->SetRelativeLocation(FVector(-10.0, 0.0, 0.0));
    ProxyMainWing->SetRelativeScale3D(FVector(0.55, 2.4, 0.08));

    ProxyHorizontalTail = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ProxyHorizontalTail"));
    ProxyHorizontalTail->SetupAttachment(MeshAlignmentRoot);
    ProxyHorizontalTail->SetRelativeLocation(FVector(-105.0, 0.0, 8.0));
    ProxyHorizontalTail->SetRelativeScale3D(FVector(0.38, 0.85, 0.05));

    ProxyVerticalTail = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ProxyVerticalTail"));
    ProxyVerticalTail->SetupAttachment(MeshAlignmentRoot);
    ProxyVerticalTail->SetRelativeLocation(FVector(-100.0, 0.0, 28.0));
    ProxyVerticalTail->SetRelativeScale3D(FVector(0.38, 0.06, 0.48));

    static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(
        TEXT("/Engine/BasicShapes/Cube.Cube"));
    if (CubeMesh.Succeeded()) {
        ProxyFuselage->SetStaticMesh(CubeMesh.Object);
        ProxyMainWing->SetStaticMesh(CubeMesh.Object);
        ProxyHorizontalTail->SetStaticMesh(CubeMesh.Object);
        ProxyVerticalTail->SetStaticMesh(CubeMesh.Object);
    }

    ApplyVisualOnlySettings(AircraftMesh);
    ApplyVisualOnlySettings(ProxyFuselage);
    ApplyVisualOnlySettings(ProxyMainWing);
    ApplyVisualOnlySettings(ProxyHorizontalTail);
    ApplyVisualOnlySettings(ProxyVerticalTail);

    TelemetryReceiver =
        CreateDefaultSubobject<UMavlinkTelemetryReceiverComponent>(TEXT("MavlinkTelemetryReceiver"));

    BottomCameraMount =
        CreateDefaultSubobject<UFixedWingCameraMountComponent>(
            TEXT("BottomCameraMount"));
    BottomCameraMount->SetupAttachment(AircraftFrameRoot);
    BottomCameraMount->SetRelativeLocation(FVector(15.0, 0.0, -35.0));

    BottomCamera =
        CreateDefaultSubobject<USceneCaptureComponent2D>(
            TEXT("BottomCamera"));
    BottomCamera->SetupAttachment(BottomCameraMount);
    BottomCamera->SetRelativeLocation(FVector::ZeroVector);
    BottomCamera->SetRelativeRotation(FQuat::Identity);
    BottomCamera->CaptureSource = ESceneCaptureSource::SCS_FinalColorLDR;
    BottomCamera->bCaptureEveryFrame = true;
    BottomCamera->bCaptureOnMovement = true;
    BottomCamera->bAlwaysPersistRenderingState = true;

    VideoStreaming =
        CreateDefaultSubobject<UFixedWingVideoStreamingComponent>(
            TEXT("VideoStreaming"));

    AirSimDatasetCameraAdapter =
        CreateDefaultSubobject<UFixedWingAirSimCameraAdapterComponent>(
            TEXT("AirSimDatasetCameraAdapter"));
}

void AFixedWingVisualPawn::ApplyVisualOnlySettings(UStaticMeshComponent* MeshComponent) const
{
    check(MeshComponent);
    MeshComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    MeshComponent->SetGenerateOverlapEvents(false);
    MeshComponent->SetSimulatePhysics(false);
    MeshComponent->SetEnableGravity(false);
    MeshComponent->SetCanEverAffectNavigation(false);
}

void AFixedWingVisualPawn::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);

    // Reassert authority after Blueprint/component defaults are applied. These
    // visual components must never become a second flight-dynamics owner.
    ApplyVisualOnlySettings(AircraftMesh);
    ApplyVisualOnlySettings(ProxyFuselage);
    ApplyVisualOnlySettings(ProxyMainWing);
    ApplyVisualOnlySettings(ProxyHorizontalTail);
    ApplyVisualOnlySettings(ProxyVerticalTail);

    MeshAlignmentRoot->SetRelativeTransform(MeshAlignmentOffset);
    const bool bUseOnlyCustomMesh =
        bHideDefaultGeometryWhenCustomMeshIsSet &&
        AircraftMesh &&
        AircraftMesh->GetStaticMesh() != nullptr;

    ProxyFuselage->SetVisibility(!bUseOnlyCustomMesh, true);
    ProxyMainWing->SetVisibility(!bUseOnlyCustomMesh, true);
    ProxyHorizontalTail->SetVisibility(!bUseOnlyCustomMesh, true);
    ProxyVerticalTail->SetVisibility(!bUseOnlyCustomMesh, true);
}

void AFixedWingVisualPawn::BeginPlay()
{
    Super::BeginPlay();

    // Initial placement defines local NED origin. Its rotation is intentionally
    // not folded into the navigation frame; visual asset correction is separate.
    NedOriginUnrealCentimeters = GetActorLocation();
    InitializeCameraMountAndDatasetAdapter();
    InitializeCamera();
    AddPictureInPictureOverlay();
}

void AFixedWingVisualPawn::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    if (VideoStreaming) {
        VideoStreaming->StopStreaming();
    }
    RemovePictureInPictureOverlay();
    Super::EndPlay(EndPlayReason);
}

void AFixedWingVisualPawn::Tick(const float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);

    bool bHasFreshAircraftPose = false;
    FFixedWingInterpolatedPose Pose;
    if (TelemetryReceiver &&
        TelemetryReceiver->GetInterpolatedPose(
            FPlatformTime::Seconds(),
            Pose) &&
        Pose.bValid &&
        !Pose.bStale) {
        const FVector WorldLocation =
            NedOriginUnrealCentimeters +
            Pose.RelativeLocationCentimeters;
        SetActorLocationAndRotation(
            WorldLocation,
            Pose.Rotation,
            false,
            nullptr,
            ETeleportType::TeleportPhysics);
        bHasFreshAircraftPose = true;
    }

    if (BottomCameraMount) {
        ApplyMavlinkServoGimbalCommand();
        BottomCameraMount->UpdateMount(
            DeltaSeconds,
            GetActorQuat());
    }
    if (AirSimDatasetCameraAdapter) {
        AirSimDatasetCameraAdapter->SynchronizeToSource(
            BottomCamera,
            bHasFreshAircraftPose);
    }
}

void AFixedWingVisualPawn::ApplyMavlinkServoGimbalCommand()
{
    if (!bEnableMavlinkServoGimbalControl ||
        !BottomCameraMount ||
        !TelemetryReceiver) {
        return;
    }

    FFixedWingTelemetrySnapshot Snapshot;
    const bool bHasSnapshot =
        TelemetryReceiver->GetLatestSnapshot(Snapshot);
    const FFixedWingCameraMountState PreviousMountState =
        BottomCameraMount->GetMountState();
    float TargetPitchDegrees = PreviousMountState.TargetPitchDegrees;
    float TargetYawDegrees = PreviousMountState.TargetYawDegrees;
    const bool bFreshCompleteCommand =
        bHasSnapshot &&
        FFixedWingCameraMountMath::TryMapServoOutputsToTargetAngles(
            Snapshot.ServoOutputs,
            Snapshot.bHasServoOutput,
            Snapshot.bTelemetryStale,
            Snapshot.bServoOutputStale,
            ServoGimbalMapping,
            TargetPitchDegrees,
            TargetYawDegrees);

    if (!bFreshCompleteCommand) {
        if (bServoGimbalCommandWasFresh) {
            UE_LOG(
                LogFixedWingSim,
                Warning,
                TEXT("MAVLink servo gimbal stale/incomplete; holding pitch=%.2f yaw=%.2f degrees"),
                PreviousMountState.TargetPitchDegrees,
                PreviousMountState.TargetYawDegrees);
        }
        bServoGimbalCommandWasFresh = false;
        return;
    }

    const int32 YawPwm =
        Snapshot.ServoOutputs[ServoGimbalMapping.YawServoChannel - 1];
    const int32 PitchPwm =
        Snapshot.ServoOutputs[ServoGimbalMapping.PitchServoChannel - 1];
    const bool bCommandChanged =
        !bServoGimbalCommandWasFresh ||
        YawPwm != LastAppliedGimbalYawPwm ||
        PitchPwm != LastAppliedGimbalPitchPwm;

    if (bCommandChanged) {
        BottomCameraMount->SetTargetAnglesDegrees(
            TargetPitchDegrees,
            TargetYawDegrees);
        UE_LOG(
            LogFixedWingSim,
            Log,
            TEXT("MAVLink servo gimbal applied: ch%d=%d -> yaw=%.2f deg, ch%d=%d -> pitch=%.2f deg"),
            ServoGimbalMapping.YawServoChannel,
            YawPwm,
            TargetYawDegrees,
            ServoGimbalMapping.PitchServoChannel,
            PitchPwm,
            TargetPitchDegrees);
    }

    LastAppliedGimbalYawPwm = YawPwm;
    LastAppliedGimbalPitchPwm = PitchPwm;
    bServoGimbalCommandWasFresh = true;
}

bool AFixedWingVisualPawn::GetTelemetrySnapshot(
    FFixedWingTelemetrySnapshot& OutSnapshot) const
{
    if (!TelemetryReceiver) {
        OutSnapshot = FFixedWingTelemetrySnapshot();
        return false;
    }
    return TelemetryReceiver->GetLatestSnapshot(OutSnapshot);
}

UTextureRenderTarget2D* AFixedWingVisualPawn::GetBottomCameraRenderTarget() const
{
    return BottomCameraRenderTarget;
}

FString AFixedWingVisualPawn::GetMavlinkListenEndpoint() const
{
    return TelemetryReceiver ? TelemetryReceiver->GetListenEndpoint() : TEXT("udp://unavailable");
}

bool AFixedWingVisualPawn::IsMavlinkReceiverOpen() const
{
    return TelemetryReceiver && TelemetryReceiver->IsReceiverOpen();
}

FFixedWingVideoStreamStatus AFixedWingVisualPawn::GetVideoStreamStatus() const
{
    return VideoStreaming
               ? VideoStreaming->GetStreamStatus()
               : FFixedWingVideoStreamStatus();
}

FFixedWingCameraMountState
AFixedWingVisualPawn::GetCameraMountState() const
{
    return BottomCameraMount
               ? BottomCameraMount->GetMountState()
               : FFixedWingCameraMountState();
}

FFixedWingAirSimCameraSyncStatus
AFixedWingVisualPawn::GetAirSimDatasetCameraSyncStatus() const
{
    return AirSimDatasetCameraAdapter
               ? AirSimDatasetCameraAdapter->GetSyncStatus()
               : FFixedWingAirSimCameraSyncStatus();
}

void AFixedWingVisualPawn::InitializeCameraMountAndDatasetAdapter()
{
    const UFixedWingSimSettings* Settings =
        GetDefault<UFixedWingSimSettings>();
    if (Settings) {
        bEnableMavlinkServoGimbalControl =
            Settings->bEnableMavlinkServoGimbalControl;
        ServoGimbalMapping.YawServoChannel =
            FMath::Clamp(Settings->MavlinkGimbalYawServoChannel, 1, 16);
        ServoGimbalMapping.PitchServoChannel =
            FMath::Clamp(Settings->MavlinkGimbalPitchServoChannel, 1, 16);
        ServoGimbalMapping.MinimumPwm =
            Settings->MavlinkGimbalMinimumPwm;
        ServoGimbalMapping.NeutralPwm =
            Settings->MavlinkGimbalNeutralPwm;
        ServoGimbalMapping.MaximumPwm =
            Settings->MavlinkGimbalMaximumPwm;
        ServoGimbalMapping.MinimumYawDegrees =
            Settings->MavlinkGimbalMinimumYawDegrees;
        ServoGimbalMapping.MaximumYawDegrees =
            Settings->MavlinkGimbalMaximumYawDegrees;
        ServoGimbalMapping.MinimumPitchDegrees =
            Settings->MavlinkGimbalMinimumPitchDegrees;
        ServoGimbalMapping.MaximumPitchDegrees =
            Settings->MavlinkGimbalMaximumPitchDegrees;
    }

    if (BottomCameraMount && Settings) {
        BottomCameraMount->ConfigureFromSettings(*Settings);
        BottomCameraMount->UpdateMount(0.0f, GetActorQuat());
    }

    if (bEnableMavlinkServoGimbalControl) {
        UE_LOG(
            LogFixedWingSim,
            Log,
            TEXT("MAVLink servo gimbal configured: yaw ch%d %.1f..%.1f deg, pitch ch%d %.1f..%.1f deg, PWM %d/%d/%d"),
            ServoGimbalMapping.YawServoChannel,
            ServoGimbalMapping.MinimumYawDegrees,
            ServoGimbalMapping.MaximumYawDegrees,
            ServoGimbalMapping.PitchServoChannel,
            ServoGimbalMapping.MinimumPitchDegrees,
            ServoGimbalMapping.MaximumPitchDegrees,
            ServoGimbalMapping.MinimumPwm,
            ServoGimbalMapping.NeutralPwm,
            ServoGimbalMapping.MaximumPwm);
    }

    if (!AirSimDatasetCameraAdapter) {
        return;
    }

    bool bEnableDatasetCamera =
        Settings &&
        Settings->bEnableAirSimDatasetCameraSync;
    bEnableDatasetCamera =
        bEnableDatasetCamera ||
        FParse::Param(
            FCommandLine::Get(),
            TEXT("FixedWingAirSimDatasetCamera"));

    FString CameraName =
        Settings
            ? Settings->AirSimDatasetCameraName
            : TEXT("FixedWingDatasetCamera");
    FParse::Value(
        FCommandLine::Get(),
        TEXT("FixedWingAirSimDatasetCameraName="),
        CameraName);

    AirSimDatasetCameraAdapter->Configure(
        bEnableDatasetCamera,
        CameraName,
        Settings
            ? Settings->AirSimDatasetCameraRetrySeconds
            : 1.0f,
        Settings
            ? Settings->AirSimDatasetCameraStaleWarningSeconds
            : 5.0f);
}

void AFixedWingVisualPawn::InitializeCamera()
{
    if (!BottomCamera || BottomCameraRenderTarget) {
        return;
    }

    const UFixedWingSimSettings* Settings = GetDefault<UFixedWingSimSettings>();
    const int32 Width = Settings ? FMath::Clamp(Settings->CameraWidth, 320, 4096) : 1280;
    const int32 Height = Settings ? FMath::Clamp(Settings->CameraHeight, 180, 2160) : 720;

    BottomCameraRenderTarget =
        NewObject<UTextureRenderTarget2D>(this, TEXT("FixedWingBottomCameraRenderTarget"));
    BottomCameraRenderTarget->RenderTargetFormat = ETextureRenderTargetFormat::RTF_RGBA8;
    BottomCameraRenderTarget->ClearColor = FLinearColor::Black;
    BottomCameraRenderTarget->bAutoGenerateMips = false;
    BottomCameraRenderTarget->InitAutoFormat(Width, Height);
    BottomCameraRenderTarget->UpdateResourceImmediate(true);

    BottomCamera->FOVAngle = Settings ? Settings->CameraFieldOfViewDegrees : 75.0f;
    BottomCamera->TextureTarget = BottomCameraRenderTarget;

    if (VideoStreaming) {
        VideoStreaming->SetSourceRenderTarget(BottomCameraRenderTarget);
        VideoStreaming->StartStreaming();
    }

    UE_LOG(
        LogFixedWingSim,
        Log,
        TEXT("Bottom camera initialized: %dx%d, FOV %.1f degrees"),
        Width,
        Height,
        BottomCamera->FOVAngle);
}

void AFixedWingVisualPawn::AddPictureInPictureOverlay()
{
    const UFixedWingSimSettings* Settings = GetDefault<UFixedWingSimSettings>();
    if (!Settings || !Settings->bShowPictureInPictureOverlay ||
        !BottomCameraRenderTarget || !GEngine || !GEngine->GameViewport ||
        IsRunningDedicatedServer()) {
        return;
    }

    PictureInPictureOverlay =
        SNew(SFixedWingStatusOverlay)
            .Pawn(TWeakObjectPtr<AFixedWingVisualPawn>(this))
            .RenderTarget(BottomCameraRenderTarget);

    GEngine->GameViewport->AddViewportWidgetContent(
        PictureInPictureOverlay.ToSharedRef(),
        100);
}

void AFixedWingVisualPawn::RemovePictureInPictureOverlay()
{
    if (PictureInPictureOverlay.IsValid() && GEngine && GEngine->GameViewport) {
        GEngine->GameViewport->RemoveViewportWidgetContent(PictureInPictureOverlay.ToSharedRef());
    }
    PictureInPictureOverlay.Reset();
}
