#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "FixedWingSimWorldSubsystem.generated.h"

/**
 * Optional command-line bootstrap.
 *
 * The plugin may remain enabled for manually placed pawns, but it only spawns a
 * pawn automatically when the process command line contains -FixedWingSim.
 */
UCLASS()
class FIXEDWINGSIM_API UFixedWingSimWorldSubsystem final : public UWorldSubsystem
{
    GENERATED_BODY()

public:
    virtual void OnWorldBeginPlay(UWorld& InWorld) override;
};
