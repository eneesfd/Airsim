#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"

#include "FixedWingTelemetryTypes.h"

#include <memory>

#include "MavlinkTelemetryReceiverComponent.generated.h"

namespace mavlinkcom
{
class MavLinkConnection;
}

struct FFixedWingMavlinkReceiverState;

/**
 * Passive MAVLink UDP receiver.
 *
 * MavLinkCom invokes the subscription callback on its publishing thread. That
 * callback only decodes into a bounded, mutex-protected shared state. UObject,
 * Actor and Slate state are accessed exclusively from the game thread.
 */
UCLASS(ClassGroup = "FixedWingSim", meta = (BlueprintSpawnableComponent))
class FIXEDWINGSIM_API UMavlinkTelemetryReceiverComponent final : public UActorComponent
{
    GENERATED_BODY()

public:
    UMavlinkTelemetryReceiverComponent();

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MAVLink")
    bool bAutoStartReceiver = true;

    UFUNCTION(BlueprintCallable, Category = "FixedWingSim|MAVLink")
    bool StartReceiver();

    UFUNCTION(BlueprintCallable, Category = "FixedWingSim|MAVLink")
    void StopReceiver();

    UFUNCTION(BlueprintPure, Category = "FixedWingSim|MAVLink")
    bool IsReceiverOpen() const;

    UFUNCTION(BlueprintPure, Category = "FixedWingSim|MAVLink")
    FString GetListenEndpoint() const;

    UFUNCTION(BlueprintPure, Category = "FixedWingSim|MAVLink")
    bool GetLatestSnapshot(FFixedWingTelemetrySnapshot& OutSnapshot) const;

    bool GetInterpolatedPose(double NowSeconds, FFixedWingInterpolatedPose& OutPose) const;

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
    std::shared_ptr<FFixedWingMavlinkReceiverState> SharedState;
    std::shared_ptr<mavlinkcom::MavLinkConnection> Connection;
    int32 SubscriptionId = INDEX_NONE;
    FString ActiveBindAddress;
    int32 ActiveListenPort = 0;
};
