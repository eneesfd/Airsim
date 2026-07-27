#include "FixedWingSimSettings.h"

#define LOCTEXT_NAMESPACE "FixedWingSimSettings"

UFixedWingSimSettings::UFixedWingSimSettings()
    : BindAddress(TEXT("127.0.0.1"))
    , ListenPort(14551)
    , TargetSystemId(0)
    , TargetComponentId(1)
    , bRequireFixedWingHeartbeat(true)
    , StaleTimeoutSeconds(1.0f)
    , InterpolationDelaySeconds(0.10f)
    , MaximumPoseSamples(256)
    , CameraWidth(1280)
    , CameraHeight(720)
    , CameraFieldOfViewDegrees(75.0f)
    , bShowPictureInPictureOverlay(true)
    , bStabilizeCameraRoll(false)
    , bStabilizeCameraPitch(false)
    , CameraInitialPitchDegrees(0.0f)
    , CameraInitialYawDegrees(0.0f)
    , CameraMinimumPitchDegrees(-90.0f)
    , CameraMaximumPitchDegrees(90.0f)
    , CameraMinimumYawDegrees(-180.0f)
    , CameraMaximumYawDegrees(180.0f)
    , CameraPitchRateDegreesPerSecond(90.0f)
    , CameraYawRateDegreesPerSecond(120.0f)
    , bEnableMavlinkServoGimbalControl(true)
    , MavlinkGimbalYawServoChannel(9)
    , MavlinkGimbalPitchServoChannel(10)
    , MavlinkGimbalMinimumPwm(1100)
    , MavlinkGimbalNeutralPwm(1500)
    , MavlinkGimbalMaximumPwm(1900)
    , MavlinkGimbalMinimumYawDegrees(-90.0f)
    , MavlinkGimbalMaximumYawDegrees(90.0f)
    , MavlinkGimbalMinimumPitchDegrees(-90.0f)
    , MavlinkGimbalMaximumPitchDegrees(30.0f)
    , bEnableAirSimDatasetCameraSync(false)
    , AirSimDatasetCameraName(TEXT("FixedWingDatasetCamera"))
    , AirSimDatasetCameraRetrySeconds(1.0f)
    , AirSimDatasetCameraStaleWarningSeconds(5.0f)
    , bEnableVideoStreaming(true)
    , GStreamerExecutable(TEXT("gst-launch-1.0"))
    , VideoDestinationAddress(TEXT("127.0.0.1"))
    , VideoDestinationPort(5600)
    , VideoFramesPerSecond(30)
    , VideoBitrateKbps(5000)
    , MaximumPendingGpuReadbacks(2)
    , MaximumEncoderQueueFrames(2)
    , bRecordVideo(false)
{
}

FName UFixedWingSimSettings::GetCategoryName() const
{
    return TEXT("Plugins");
}

FText UFixedWingSimSettings::GetSectionText() const
{
    return LOCTEXT("SectionText", "Fixed-Wing Simulation");
}

#undef LOCTEXT_NAMESPACE
