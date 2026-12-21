#include "VTHUD.h"
#include "VTPlayerController.h"

#include "VTGameState.h"
#include "Combat/VTVendingCharacter.h"
#include "Items/VTStackItem.h"
#include "Items/VTTower.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"

namespace
{
    constexpr float HudBarRange = 6000.f;
    const FLinearColor HudBarMine(0.35f, 0.9f, 0.4f);
    const FLinearColor HudBarTheirs(0.95f, 0.28f, 0.22f);
    const FLinearColor HudBarItem(1.f, 0.76f, 0.2f);
}

void AVTHUD::DrawWorldBar(const FVector& World, float Fraction, float Width, float Height, const FLinearColor& Fill,
                          const FVector& ViewLocation, const FVector& ViewDirection)
{
    if (FVector::DotProduct(World - ViewLocation, ViewDirection) <= 0.f || FVector::DistSquared(World, ViewLocation) > HudBarRange * HudBarRange)
    {
        return;
    }
    const FVector Screen = Project(World);
    const float X = Screen.X - Width * 0.5f;
    const float Y = Screen.Y - Height * 0.5f;
    DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.8f), X - 2.f, Y - 2.f, Width + 4.f, Height + 4.f);
    DrawRect(FLinearColor(0.22f, 0.22f, 0.22f, 0.9f), X, Y, Width, Height);
    DrawRect(Fill, X, Y, Width * FMath::Clamp(Fraction, 0.f, 1.f), Height);
}

void AVTHUD::DrawHUD()
{
    Super::DrawHUD();
    APlayerController* PC = GetOwningPlayerController();
    const AVTGameState* GS = GetWorld() ? GetWorld()->GetGameState<AVTGameState>() : nullptr;
    if (!Canvas || !PC || !GS) return;

    const EVTMatchPhase Phase = GS->CurrentPhase;
    const bool bFight = Phase == EVTMatchPhase::Fight || Phase == EVTMatchPhase::Result;
    const bool bTowers = bFight;   // item HP only matters once the fight starts
    FVector ViewLocation;
    FRotator ViewRotation;
    PC->GetPlayerViewPoint(ViewLocation, ViewRotation);
    const FVector ViewDirection = ViewRotation.Vector();

    if (bFight)
    {
        for (TActorIterator<AVTVendingCharacter> It(GetWorld()); It; ++It)
        {
            const AVTVendingCharacter* Fighter = *It;
            const float Fraction = Fighter->GetHealth() / FMath::Max(1.f, Fighter->GetMaxHealth());
            DrawWorldBar(Fighter->GetActorLocation() + FVector(0.f, 0.f, 135.f), Fraction, 96.f, 10.f,
                Fighter == PC->GetPawn() ? HudBarMine : HudBarTheirs, ViewLocation, ViewDirection);
        }
    }
    if (bTowers)
    {
        // the top item is the one that takes the hits: show how broken it is
        for (TActorIterator<AVTTower> It(GetWorld()); It; ++It)
        {
            if (const AVTStackItem* Top = It->GetTopItem())
            {
                const FBox Bounds = Top->GetComponentsBoundingBox();
                if (!Bounds.IsValid) continue;
                const FVector Above(Bounds.GetCenter().X, Bounds.GetCenter().Y, Bounds.Max.Z + 22.f);
                // someone else's tower: shown for a few seconds after each of my hits
                const AVTPlayerController* VTPC = Cast<AVTPlayerController>(PC);
                if (It->GetOwner() != PC && !It->IsPracticeStack() && !(VTPC && VTPC->HasHitTower(*It)))
                {
                    continue;
                }
                DrawWorldBar(Above, Top->GetCurrentHP() / FMath::Max(1.f, Top->GetMaxHP()), 70.f, 7.f, HudBarItem, ViewLocation, ViewDirection);
            }
        }
    }

    const AVTVendingCharacter* Me = Cast<AVTVendingCharacter>(PC->GetPawn());
    if (Phase == EVTMatchPhase::Fight && Me && Me->IsDead())
    {
        // knocked out: count down to the respawn at the centre
        UFont* Big = GEngine ? GEngine->GetLargeFont() : nullptr;
        const FString Text = FString::Printf(TEXT("RESPAWN  %d"), FMath::CeilToInt(Me->GetRespawnLeft()));
        float TW = 0.f, TH = 0.f;
        GetTextSize(Text, TW, TH, Big, 2.f);
        DrawText(Text, FLinearColor(0.f, 0.f, 0.f, 0.7f), (Canvas->ClipX - TW) * 0.5f + 2.f, Canvas->ClipY * 0.4f + 2.f, Big, 2.f);
        DrawText(Text, FLinearColor(1.f, 0.85f, 0.3f), (Canvas->ClipX - TW) * 0.5f, Canvas->ClipY * 0.4f, Big, 2.f);
        return;
    }
    if (Phase != EVTMatchPhase::Fight || !Me || Me->IsDead()) return;

    // crosshair: the throw and the hook go where this points
    const float CX = Canvas->ClipX * 0.5f;
    const float CY = Canvas->ClipY * CrosshairHeight;
    const FLinearColor Shadow(0.f, 0.f, 0.f, 0.7f);
    const FLinearColor White(1.f, 1.f, 1.f, 0.95f);
    for (int32 Pass = 0; Pass < 2; ++Pass)
    {
        const FLinearColor& Color = Pass == 0 ? Shadow : White;
        const float Thick = Pass == 0 ? 4.f : 2.f;
        DrawLine(CX - 14.f, CY, CX - 5.f, CY, Color, Thick);
        DrawLine(CX + 5.f, CY, CX + 14.f, CY, Color, Thick);
        DrawLine(CX, CY - 14.f, CX, CY - 5.f, Color, Thick);
        DrawLine(CX, CY + 5.f, CX, CY + 14.f, Color, Thick);
    }
    DrawRect(White, CX - 1.f, CY - 1.f, 2.f, 2.f);

    // skill cooldowns, bottom centre
    UFont* Font = GEngine ? GEngine->GetMediumFont() : nullptr;
    const TCHAR* Keys[] = { TEXT("SHIFT"), TEXT("E"), TEXT("Q") };
    const float BoxW = 92.f, BoxH = 40.f, Gap = 10.f;
    const float Left = CX - (3.f * BoxW + 2.f * Gap) * 0.5f;
    const float Top = Canvas->ClipY - 150.f;
    for (int32 Skill = 0; Skill < 3; ++Skill)
    {
        const float Left_i = Left + Skill * (BoxW + Gap);
        const float Wait = Me->GetSkillCooldownLeft(Skill);
        DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.55f), Left_i, Top, BoxW, BoxH);
        if (Wait > 0.f)
        {
            DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.45f), Left_i, Top, BoxW, BoxH);
        }
        else
        {
            DrawRect(FLinearColor(1.f, 0.78f, 0.2f, 0.9f), Left_i, Top + BoxH - 4.f, BoxW, 4.f);
        }
        const FString Label = Wait > 0.f ? FString::Printf(TEXT("%s  %.1f"), Keys[Skill], Wait) : FString(Keys[Skill]);
        float TW = 0.f, TH = 0.f;
        GetTextSize(Label, TW, TH, Font);
        DrawText(Label, Wait > 0.f ? FLinearColor(0.7f, 0.7f, 0.7f) : White, Left_i + (BoxW - TW) * 0.5f, Top + (BoxH - TH) * 0.5f - 2.f, Font);
    }
}
