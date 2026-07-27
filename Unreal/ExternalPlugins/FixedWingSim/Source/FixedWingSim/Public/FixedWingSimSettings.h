#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "UObject/NoExportTypes.h"

#include "FixedWingSimSettings.generated.h"

/**
 * Runtime defaults for the physics-free fixed-wing visualization bridge.
 *
 * Values are exposed under Project Settings > Plugins > Fixed-Wing Simulation.
 * The receiver is passive: the MAVLink router/SITL must explicitly send a
 * telemetry copy to BindAddress:ListenPort.
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Fixed-Wing Simulation"))
class FIXEDWINGSIM_API UFixedWingSimSettings final : public UDeveloperSettings
{
    GENERATED_BODY()

public:
    UFixedWingSimSettings();

    virtual FName GetCategoryName() const override;
    virtual FText GetSectionText() const override;

    /** Local interface on which the UE bridge listens for MAVLink UDP datagrams. */
    UPROPERTY(Config, EditAnywhere, Category = "MAVLink")
    FString BindAddress;

    /** Dedicated UE telemetry endpoint. Do not reuse AirSim's 9002/9003 protocol ports. */
    UPROPERTY(Config, EditAnywhere, Category = "MAVLink", meta = (ClampMin = "1", ClampMax = "65535"))
    int32 ListenPort;

    /**
     * MAVLink system id to follow. Zero selects the first autopilot heartbeat
     * matching RequireFixedWingHeartbeat.
     */
    UPROPERTY(Config, EditAnywhere, Category = "MAVLink", meta = (ClampMin = "0", ClampMax = "255"))
    int32 TargetSystemId;

    /** MAVLink component id to follow. Zero accepts every component of the selected system. */
    UPROPERTY(Config, EditAnywhere, Category = "MAVLink", meta = (ClampMin = "0", ClampMax = "255"))
    int32 TargetComponentId;

    /** Reject non-fixed-wing autopilot heartbeats while auto-selecting a system id. */
    UPROPERTY(Config, EditAnywhere, Category = "MAVLink")
    bool bRequireFixedWingHeartbeat;

    /** Pose/link state older than this interval is reported as stale. */
    UPROPERTY(Config, EditAnywhere, Category = "Timing", meta = (ClampMin = "0.1", Units = "s"))
    float StaleTimeoutSeconds;

    /** Render this far behind receipt time to absorb normal UDP jitter. */
    UPROPERTY(Config, EditAnywhere, Category = "Timing", meta = (ClampMin = "0.0", ClampMax = "1.0", Units = "s"))
    float InterpolationDelaySeconds;

    /** Number of pose samples retained by the bounded interpolation history. */
    UPROPERTY(Config, EditAnywhere, Category = "Timing", meta = (ClampMin = "8", ClampMax = "1024"))
    int32 MaximumPoseSamples;

    /** Width of the native bottom-camera render target. */
    UPROPERTY(Config, EditAnywhere, Category = "Camera", meta = (ClampMin = "320", ClampMax = "4096"))
    int32 CameraWidth;

    /** Height of the native bottom-camera render target. */
    UPROPERTY(Config, EditAnywhere, Category = "Camera", meta = (ClampMin = "180", ClampMax = "2160"))
    int32 CameraHeight;

    /** Horizontal field of view used by the bottom SceneCapture camera. */
    UPROPERTY(Config, EditAnywhere, Category = "Camera", meta = (ClampMin = "10.0", ClampMax = "170.0", Units = "deg"))
    float CameraFieldOfViewDegrees;

    /** Add the native camera/status Slate overlay to the game viewport. */
    UPROPERTY(Config, EditAnywhere, Category = "Camera")
    bool bShowPictureInPictureOverlay;

    /**
     * Cancel aircraft roll at the camera mount while preserving aircraft
     * heading. Disabled by default to preserve the original fixed camera.
     */
    UPROPERTY(Config, EditAnywhere, Category = "Camera|Stabilization")
    bool bStabilizeCameraRoll;

    /**
     * Cancel aircraft pitch at the camera mount while preserving aircraft
     * heading. Disabled by default to preserve the original fixed camera.
     */
    UPROPERTY(Config, EditAnywhere, Category = "Camera|Stabilization")
    bool bStabilizeCameraPitch;

    UPROPERTY(
        Config,
        EditAnywhere,
        Category = "Camera|Gimbal",
        meta = (Units = "deg"))
    float CameraInitialPitchDegrees;

    UPROPERTY(
        Config,
        EditAnywhere,
        Category = "Camera|Gimbal",
        meta = (Units = "deg"))
    float CameraInitialYawDegrees;

    UPROPERTY(
        Config,
        EditAnywhere,
        Category = "Camera|Gimbal",
        meta = (Units = "deg"))
    float CameraMinimumPitchDegrees;

    UPROPERTY(
        Config,
        EditAnywhere,
        Category = "Camera|Gimbal",
        meta = (Units = "deg"))
    float CameraMaximumPitchDegrees;

    UPROPERTY(
        Config,
        EditAnywhere,
        Category = "Camera|Gimbal",
        meta = (Units = "deg"))
    float CameraMinimumYawDegrees;

    UPROPERTY(
        Config,
        EditAnywhere,
        Category = "Camera|Gimbal",
        meta = (Units = "deg"))
    float CameraMaximumYawDegrees;

    /** Zero applies target angles immediately; positive values rate-limit motion. */
    UPROPERTY(
        Config,
        EditAnywhere,
        Category = "Camera|Gimbal",
        meta = (ClampMin = "0.0"))
    float CameraPitchRateDegreesPerSecond;

    /** Zero applies target angles immediately; positive values rate-limit motion. */
    UPROPERTY(
        Config,
        EditAnywhere,
        Category = "Camera|Gimbal",
        meta = (ClampMin = "0.0"))
    float CameraYawRateDegreesPerSecond;

    /**
     * Drive the two-axis visual mount from ArduPilot SERVO_OUTPUT_RAW.
     * This is a Phase 3 servo bridge, not a MAVLink gimbal-device endpoint.
     */
    UPROPERTY(Config, EditAnywhere, Category = "Camera|MAVLink Servo Gimbal")
    bool bEnableMavlinkServoGimbalControl;

    /** One-based SERVO_OUTPUT_RAW channel used for body-relative yaw/pan. */
    UPROPERTY(
        Config,
        EditAnywhere,
        Category = "Camera|MAVLink Servo Gimbal",
        meta = (ClampMin = "1", ClampMax = "16"))
    int32 MavlinkGimbalYawServoChannel;

    /** One-based SERVO_OUTPUT_RAW channel used for body-relative pitch/tilt. */
    UPROPERTY(
        Config,
        EditAnywhere,
        Category = "Camera|MAVLink Servo Gimbal",
        meta = (ClampMin = "1", ClampMax = "16"))
    int32 MavlinkGimbalPitchServoChannel;

    UPROPERTY(
        Config,
        EditAnywhere,
        Category = "Camera|MAVLink Servo Gimbal",
        meta = (ClampMin = "500", ClampMax = "2500", Units = "us"))
    int32 MavlinkGimbalMinimumPwm;

    /** Startup target before the first fresh, complete servo sample. */
    UPROPERTY(
        Config,
        EditAnywhere,
        Category = "Camera|MAVLink Servo Gimbal",
        meta = (ClampMin = "500", ClampMax = "2500", Units = "us"))
    int32 MavlinkGimbalNeutralPwm;

    UPROPERTY(
        Config,
        EditAnywhere,
        Category = "Camera|MAVLink Servo Gimbal",
        meta = (ClampMin = "500", ClampMax = "2500", Units = "us"))
    int32 MavlinkGimbalMaximumPwm;

    UPROPERTY(
        Config,
        EditAnywhere,
        Category = "Camera|MAVLink Servo Gimbal",
        meta = (Units = "deg"))
    float MavlinkGimbalMinimumYawDegrees;

    UPROPERTY(
        Config,
        EditAnywhere,
        Category = "Camera|MAVLink Servo Gimbal",
        meta = (Units = "deg"))
    float MavlinkGimbalMaximumYawDegrees;

    UPROPERTY(
        Config,
        EditAnywhere,
        Category = "Camera|MAVLink Servo Gimbal",
        meta = (Units = "deg"))
    float MavlinkGimbalMinimumPitchDegrees;

    UPROPERTY(
        Config,
        EditAnywhere,
        Category = "Camera|MAVLink Servo Gimbal",
        meta = (Units = "deg"))
    float MavlinkGimbalMaximumPitchDegrees;

    /**
     * Copy the native bottom-camera world pose to an AirSim external camera.
     * This is a dataset-only adapter and never registers AirSim physics.
     */
    UPROPERTY(Config, EditAnywhere, Category = "Camera|AirSim Dataset")
    bool bEnableAirSimDatasetCameraSync;

    /** Must match a key in AirSim settings.json ExternalCameras. */
    UPROPERTY(Config, EditAnywhere, Category = "Camera|AirSim Dataset")
    FString AirSimDatasetCameraName;

    UPROPERTY(
        Config,
        EditAnywhere,
        Category = "Camera|AirSim Dataset",
        meta = (ClampMin = "0.1"))
    float AirSimDatasetCameraRetrySeconds;

    UPROPERTY(
        Config,
        EditAnywhere,
        Category = "Camera|AirSim Dataset",
        meta = (ClampMin = "0.5"))
    float AirSimDatasetCameraStaleWarningSeconds;

    /** Start the bounded async SceneCapture-to-GStreamer RTP transport. */
    UPROPERTY(Config, EditAnywhere, Category = "Video Streaming")
    bool bEnableVideoStreaming;

    /** gst-launch executable name or an absolute path. */
    UPROPERTY(Config, EditAnywhere, Category = "Video Streaming")
    FString GStreamerExecutable;

    /** RTP destination. Override the port with -FixedWingVideoPort=<1..65535>. */
    UPROPERTY(Config, EditAnywhere, Category = "Video Streaming")
    FString VideoDestinationAddress;

    UPROPERTY(Config, EditAnywhere, Category = "Video Streaming", meta = (ClampMin = "1", ClampMax = "65535"))
    int32 VideoDestinationPort;

    UPROPERTY(Config, EditAnywhere, Category = "Video Streaming", meta = (ClampMin = "1", ClampMax = "60"))
    int32 VideoFramesPerSecond;

    UPROPERTY(Config, EditAnywhere, Category = "Video Streaming", meta = (ClampMin = "250", ClampMax = "50000"))
    int32 VideoBitrateKbps;

    /** In-flight GPU copies are strictly bounded; saturation drops capture requests. */
    UPROPERTY(Config, EditAnywhere, Category = "Video Streaming", meta = (ClampMin = "1", ClampMax = "8"))
    int32 MaximumPendingGpuReadbacks;

    /** CPU-to-encoder FIFO capacity. Full queues discard the oldest frame. */
    UPROPERTY(Config, EditAnywhere, Category = "Video Streaming", meta = (ClampMin = "1", ClampMax = "8"))
    int32 MaximumEncoderQueueFrames;

    /** Optional bounded split-MP4 recording branch beside RTP output. */
    UPROPERTY(Config, EditAnywhere, Category = "Video Streaming|Recording")
    bool bRecordVideo;

    /**
     * Optional output directory. Empty derives the run directory from
     * -FixedWingRunDir, -abslog, or Project/Saved/FixedWingSim/Runs.
     */
    UPROPERTY(Config, EditAnywhere, Category = "Video Streaming|Recording")
    FDirectoryPath VideoRecordingDirectory;
};
