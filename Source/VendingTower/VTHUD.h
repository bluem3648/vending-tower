#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "VTHUD.generated.h"

/** Canvas layer under the UMG HUD: HP bars over the fighters and the top item of each tower,
 *  the screen-centre crosshair the skills aim with, and the skill cooldowns. */
UCLASS()
class VENDINGTOWER_API AVTHUD : public AHUD
{
    GENERATED_BODY()

public:
    virtual void DrawHUD() override;

private:
    void DrawWorldBar(const FVector& World, float Fraction, float Width, float Height, const FLinearColor& Fill,
                      const FVector& ViewLocation, const FVector& ViewDirection);
};
