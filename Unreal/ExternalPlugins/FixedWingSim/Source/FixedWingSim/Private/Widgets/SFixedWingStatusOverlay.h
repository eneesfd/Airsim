#pragma once

#include "CoreMinimal.h"
#include "Styling/SlateBrush.h"
#include "Widgets/SCompoundWidget.h"

class AFixedWingVisualPawn;
class UTextureRenderTarget2D;

/** Viewport-only PIP and status; it is never burned into the camera render target. */
class SFixedWingStatusOverlay final : public SCompoundWidget
{
public:
    SLATE_BEGIN_ARGS(SFixedWingStatusOverlay)
    {
    }
        SLATE_ARGUMENT(TWeakObjectPtr<AFixedWingVisualPawn>, Pawn)
        SLATE_ARGUMENT(UTextureRenderTarget2D*, RenderTarget)
    SLATE_END_ARGS()

    void Construct(const FArguments& InArgs);

private:
    FText GetStatusText() const;
    FSlateColor GetStatusColor() const;

    TWeakObjectPtr<AFixedWingVisualPawn> Pawn;
    FSlateBrush CameraBrush;
};
