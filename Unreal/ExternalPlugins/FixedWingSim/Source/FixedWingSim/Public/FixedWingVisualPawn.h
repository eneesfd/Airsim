#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"

#include "FixedWingAirSimCameraAdapterComponent.h"
#include "FixedWingCameraMountComponent.h"
#include "FixedWingTelemetryTypes.h"
#include "FixedWingVideoStreamingComponent.h"

#include "FixedWingVisualPawn.generated.h"

class UMavlinkTelemetryReceiverComponent;
class USceneCaptureComponent2D;
class USceneComponent;
class UStaticMeshComponent;
class UTextureRenderTarget2D;
class SWidget;

/**
 * Render-only conventional fixed-wing pawn.
 *
 * No Unreal movement component, rigid-body simulation, gravity or collision is
 * used. Actor pose is a visualization of the received JSBSim/ArduPilot state.
 */
UCLASS(Blueprintable)
class FIXEDWINGSIM_API AFixedWingVisualPawn : public APawn
{
    GENERATED_BODY()

public:
    AFixedWingVisualPawn();

    virtual void Tick(float DeltaSeconds) override;
    virtual void OnConstruction(const FTransform& Transform) override;

    UFUNCTION(BlueprintPure, Category = "FixedWingSim|Telemetry")
    bool GetTelemetrySnapshot(FFixedWingTelemetrySnapshot& OutSnapshot) const;

    UFUNCTION(BlueprintPure, Category = "FixedWingSim|Camera")
    UTextureRenderTarget2D* GetBottomCameraRenderTarget() const;

    UFUNCTION(BlueprintPure, Category = "FixedWingSim|MAVLink")
    FString GetMavlinkListenEndpoint() const;

    UFUNCTION(BlueprintPure, Category = "FixedWingSim|MAVLink")
    bool IsMavlinkReceiverOpen() const;

    UFUNCTION(BlueprintPure, Category = "FixedWingSim|Video")
    FFixedWingVideoStreamStatus GetVideoStreamStatus() const;

    UFUNCTION(BlueprintPure, Category = "FixedWingSim|Camera")
    FFixedWingCameraMountState GetCameraMountState() const;

    UFUNCTION(BlueprintPure, Category = "FixedWingSim|Camera")
    FFixedWingAirSimCameraSyncStatus GetAirSimDatasetCameraSyncStatus() const;

    /** Captured once at BeginPlay; local NED (0,0,0) maps to this UE location. */
    UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "FixedWingSim|Coordinates")
    FVector NedOriginUnrealCentimeters = FVector::ZeroVector;

    /**
     * Visual-asset correction kept separate from the navigation transform.
     * Camera and telemetry axes remain attached to the unmodified body frame.
     */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FixedWingSim|Visual")
    FTransform MeshAlignmentOffset = FTransform::Identity;

    /** Hide proxy geometry when an override mesh is assigned. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FixedWingSim|Visual")
    bool bHideDefaultGeometryWhenCustomMeshIsSet = true;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "FixedWingSim")
    TObjectPtr<USceneComponent> AircraftFrameRoot;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "FixedWingSim")
    TObjectPtr<USceneComponent> MeshAlignmentRoot;

    /** Assign a project aircraft asset here; it never participates in physics. */
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "FixedWingSim|Visual")
    TObjectPtr<UStaticMeshComponent> AircraftMesh;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "FixedWingSim|Visual")
    TObjectPtr<UStaticMeshComponent> ProxyFuselage;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "FixedWingSim|Visual")
    TObjectPtr<UStaticMeshComponent> ProxyMainWing;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "FixedWingSim|Visual")
    TObjectPtr<UStaticMeshComponent> ProxyHorizontalTail;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "FixedWingSim|Visual")
    TObjectPtr<UStaticMeshComponent> ProxyVerticalTail;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "FixedWingSim|MAVLink")
    TObjectPtr<UMavlinkTelemetryReceiverComponent> TelemetryReceiver;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "FixedWingSim|Camera")
    TObjectPtr<UFixedWingCameraMountComponent> BottomCameraMount;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "FixedWingSim|Camera")
    TObjectPtr<USceneCaptureComponent2D> BottomCamera;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "FixedWingSim|Camera")
    TObjectPtr<UFixedWingAirSimCameraAdapterComponent> AirSimDatasetCameraAdapter;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "FixedWingSim|Video")
    TObjectPtr<UFixedWingVideoStreamingComponent> VideoStreaming;

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
    void InitializeCameraMountAndDatasetAdapter();
    void ApplyMavlinkServoGimbalCommand();
    void InitializeCamera();
    void AddPictureInPictureOverlay();
    void RemovePictureInPictureOverlay();
    void ApplyVisualOnlySettings(UStaticMeshComponent* MeshComponent) const;

    UPROPERTY(Transient)
    TObjectPtr<UTextureRenderTarget2D> BottomCameraRenderTarget;

    FFixedWingServoGimbalMapping ServoGimbalMapping;
    bool bEnableMavlinkServoGimbalControl = false;
    bool bServoGimbalCommandWasFresh = false;
    int32 LastAppliedGimbalYawPwm = 0;
    int32 LastAppliedGimbalPitchPwm = 0;

    TSharedPtr<SWidget> PictureInPictureOverlay;
};
