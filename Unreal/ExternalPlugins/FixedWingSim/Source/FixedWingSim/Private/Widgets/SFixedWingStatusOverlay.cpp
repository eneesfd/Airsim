#include "Widgets/SFixedWingStatusOverlay.h"

#include "FixedWingVisualPawn.h"

#include "Engine/TextureRenderTarget2D.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
const TCHAR* VideoStateText(const EFixedWingVideoStreamState State)
{
    switch (State) {
    case EFixedWingVideoStreamState::Disabled:
        return TEXT("OFF");
    case EFixedWingVideoStreamState::Starting:
        return TEXT("STARTING");
    case EFixedWingVideoStreamState::Streaming:
        return TEXT("LIVE");
    case EFixedWingVideoStreamState::Stopping:
        return TEXT("STOPPING");
    case EFixedWingVideoStreamState::Error:
        return TEXT("ERROR");
    default:
        return TEXT("UNKNOWN");
    }
}

const TCHAR* DatasetStateText(
    const EFixedWingAirSimCameraSyncState State)
{
    switch (State) {
    case EFixedWingAirSimCameraSyncState::Disabled:
        return TEXT("OFF");
    case EFixedWingAirSimCameraSyncState::WaitingForSourcePose:
        return TEXT("WAIT POSE");
    case EFixedWingAirSimCameraSyncState::WaitingForSimMode:
        return TEXT("WAIT SIM");
    case EFixedWingAirSimCameraSyncState::WaitingForCamera:
        return TEXT("WAIT CAM");
    case EFixedWingAirSimCameraSyncState::Synchronized:
        return TEXT("SYNC");
    case EFixedWingAirSimCameraSyncState::Stale:
        return TEXT("STALE");
    default:
        return TEXT("UNKNOWN");
    }
}
} // namespace

void SFixedWingStatusOverlay::Construct(const FArguments& InArgs)
{
    Pawn = InArgs._Pawn;

    CameraBrush.DrawAs = ESlateBrushDrawType::Image;
    CameraBrush.ImageSize = FVector2D(400.0, 225.0);
    CameraBrush.SetResourceObject(InArgs._RenderTarget);

    SetVisibility(EVisibility::HitTestInvisible);

    ChildSlot
    [
        SNew(SOverlay)

        + SOverlay::Slot()
        .HAlign(HAlign_Right)
        .VAlign(VAlign_Bottom)
        .Padding(FMargin(24.0))
        [
            SNew(SBorder)
            .BorderImage(FCoreStyle::Get().GetBrush("GenericWhiteBox"))
            .BorderBackgroundColor(FLinearColor(0.01f, 0.01f, 0.01f, 0.78f))
            .Padding(FMargin(8.0))
            [
                SNew(SVerticalBox)

                + SVerticalBox::Slot()
                .AutoHeight()
                [
                    SNew(SBox)
                    .WidthOverride(400.0f)
                    .HeightOverride(225.0f)
                    [
                        SNew(SImage)
                        .Image(&CameraBrush)
                    ]
                ]

                + SVerticalBox::Slot()
                .AutoHeight()
                .Padding(FMargin(2.0f, 7.0f, 2.0f, 2.0f))
                [
                    SNew(STextBlock)
                    .Text(this, &SFixedWingStatusOverlay::GetStatusText)
                    .ColorAndOpacity(this, &SFixedWingStatusOverlay::GetStatusColor)
                    .Font(FCoreStyle::GetDefaultFontStyle("Regular", 10))
                ]
            ]
        ]
    ];
}

FText SFixedWingStatusOverlay::GetStatusText() const
{
    const AFixedWingVisualPawn* Aircraft = Pawn.Get();
    if (!Aircraft) {
        return FText::FromString(TEXT("FIXED-WING VIEW | PAWN UNAVAILABLE"));
    }

    FFixedWingTelemetrySnapshot Snapshot;
    const bool bHasTelemetry = Aircraft->GetTelemetrySnapshot(Snapshot);

    FString LinkState = TEXT("WAITING");
    if (!Aircraft->IsMavlinkReceiverOpen()) {
        LinkState = TEXT("SOCKET CLOSED");
    }
    else if (bHasTelemetry && Snapshot.bTelemetryStale) {
        LinkState = TEXT("TELEMETRY STALE");
    }
    else if (bHasTelemetry && Snapshot.bPoseStale) {
        LinkState = TEXT("POSE STALE");
    }
    else if (bHasTelemetry) {
        LinkState = TEXT("LIVE");
    }

    const FString ArmedState = Snapshot.bArmed ? TEXT("ARMED") : TEXT("DISARMED");
    const FString MissionText =
        Snapshot.bHasMissionCurrent
            ? FString::FromInt(Snapshot.MissionSequence)
            : TEXT("--");
    const FFixedWingVideoStreamStatus Video =
        Aircraft->GetVideoStreamStatus();
    const FString RecordingState =
        Video.bRecording ? TEXT(" | REC") : TEXT("");
    const FString VideoError =
        Video.State == EFixedWingVideoStreamState::Error &&
                !Video.LastError.IsEmpty()
            ? FString::Printf(
                  TEXT("\nVIDEO ERROR: %s"),
                  *Video.LastError.Left(96))
            : TEXT("");
    const FFixedWingCameraMountState Mount =
        Aircraft->GetCameraMountState();
    const FFixedWingAirSimCameraSyncStatus Dataset =
        Aircraft->GetAirSimDatasetCameraSyncStatus();

    return FText::FromString(FString::Printf(
        TEXT("%s | %s | MODE %lld | WP %s\n")
        TEXT("ALT %.1f m | AS %.1f m/s | GS %.1f m/s | HDG %.0f deg\n")
        TEXT("CAM P %.1f deg Y %.1f deg | STAB R%d P%d | DATASET %s\n")
        TEXT("VIDEO %s %.1f FPS | DROP %lld | Q %d/%d%s\n")
        TEXT("%s%s"),
        *LinkState,
        *ArmedState,
        static_cast<long long>(Snapshot.CustomMode),
        *MissionText,
        Snapshot.AltitudeMslMeters,
        Snapshot.AirspeedMetersPerSecond,
        Snapshot.GroundspeedMetersPerSecond,
        Snapshot.HeadingDegrees,
        Mount.CurrentPitchDegrees,
        Mount.CurrentYawDegrees,
        Mount.bRollStabilized ? 1 : 0,
        Mount.bPitchStabilized ? 1 : 0,
        DatasetStateText(Dataset.State),
        VideoStateText(Video.State),
        Video.OutputFramesPerSecond,
        static_cast<long long>(Video.DroppedFrames),
        Video.EncoderQueueDepth,
        Video.PendingGpuReadbacks,
        *RecordingState,
        *Aircraft->GetMavlinkListenEndpoint(),
        *VideoError));
}

FSlateColor SFixedWingStatusOverlay::GetStatusColor() const
{
    const AFixedWingVisualPawn* Aircraft = Pawn.Get();
    if (!Aircraft || !Aircraft->IsMavlinkReceiverOpen()) {
        return FLinearColor(1.0f, 0.25f, 0.20f);
    }

    FFixedWingTelemetrySnapshot Snapshot;
    if (!Aircraft->GetTelemetrySnapshot(Snapshot)) {
        return FLinearColor(1.0f, 0.75f, 0.15f);
    }
    if (Snapshot.bTelemetryStale || Snapshot.bPoseStale) {
        return FLinearColor(1.0f, 0.45f, 0.10f);
    }
    if (Aircraft->GetVideoStreamStatus().State ==
        EFixedWingVideoStreamState::Error) {
        return FLinearColor(1.0f, 0.65f, 0.10f);
    }
    return FLinearColor(0.30f, 1.0f, 0.45f);
}
