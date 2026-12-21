#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "VTHUD.generated.h"

/** Canvas layer under the UMG HUD: HP bars over the fighters and the top item of each tower,
 *  and the crosshair the skills aim with. The skill slots and my HP plate are in UVTHUDWidget. */
UCLASS()
class VENDINGTOWER_API AVTHUD : public AHUD
{
    GENERATED_BODY()

public:
    /** Crosshair height on screen (0 top, 1 bottom): a bit above the middle, clear of the character. */
    static constexpr float CrosshairHeight = 0.4f;

    virtual void DrawHUD() override;

private:
    void DrawWorldBar(const FVector& World, float Fraction, float Width, float Height, const FLinearColor& Fill,
                      const FVector& ViewLocation, const FVector& ViewDirection);
};
