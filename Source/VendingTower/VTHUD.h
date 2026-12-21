#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "VTHUD.generated.h"

/** Canvas layer under the UMG HUD: HP bars over the fighters and the top item of each tower,
 *  the crosshair the skills aim with, the skill slots at the bottom right and the emote slots at the top left. */
UCLASS()
class VENDINGTOWER_API AVTHUD : public AHUD
{
    GENERATED_BODY()

public:
    AVTHUD();

    /** Crosshair height on screen (0 top, 1 bottom): a bit above the middle, clear of the character. */
    static constexpr float CrosshairHeight = 0.4f;

    virtual void DrawHUD() override;

private:
    void DrawWorldBar(const FVector& World, float Fraction, float Width, float Height, const FLinearColor& Fill,
                      const FVector& ViewLocation, const FVector& ViewDirection);
    /** One square skill slot (icon, cooldown shade and seconds) with its key name under it. */
    void DrawSkillSlot(int32 Skill, float X, float Y, float Size, float Wait, float Total);
    void DrawSkillIcon(int32 Skill, float CX, float CY, float S);
    /** Emote slots 1-4 at the top left: cream silhouettes, the playing one in colour. */
    void DrawEmoteSlots(int32 Playing);

    UPROPERTY()
    TArray<TObjectPtr<class UTexture2D>> EmoteIcons;
    UPROPERTY()
    TArray<TObjectPtr<class UTexture2D>> EmoteIconsPlaying;
};
