#include "VTHUD.h"
#include "VTTowerReveal.h"
#include "VTPlayerController.h"

#include "VTGameState.h"
#include "Combat/VTVendingCharacter.h"
#include "Items/VTStackItem.h"
#include "Items/VTTower.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Engine/Texture2D.h"
#include "UObject/ConstructorHelpers.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"

namespace
{
    constexpr float HudBarRange = 6000.f;
    // VTCartoon palette (VTWidgetUtils.cpp): Mint, Coral, Honey on the navy ink
    const FLinearColor HudBarMine = FLinearColor::FromSRGBColor(FColor(0x5C, 0xC9, 0x8A));
    const FLinearColor HudBarTheirs = FLinearColor::FromSRGBColor(FColor(0xFF, 0x6B, 0x5B));
    const FLinearColor HudBarItem = FLinearColor::FromSRGBColor(FColor(0xFF, 0xB8, 0x2E));
    const FLinearColor HudInk = FLinearColor::FromSRGBColor(FColor(0x1B, 0x22, 0x3D));
    const FLinearColor HudGroove = FLinearColor::FromSRGBColor(FColor(0x3A, 0x42, 0x5E));
}

AVTHUD::AVTHUD()
{
    for (int32 i = 1; i <= 4; ++i)
    {
        ConstructorHelpers::FObjectFinder<UTexture2D> Sil(*FString::Printf(TEXT("/Game/VendingTower/UI/Icons/T_VT_Emote%d_Sil.T_VT_Emote%d_Sil"), i, i));
        ConstructorHelpers::FObjectFinder<UTexture2D> Color(*FString::Printf(TEXT("/Game/VendingTower/UI/Icons/T_VT_Emote%d_Color.T_VT_Emote%d_Color"), i, i));
        EmoteIcons.Add(Sil.Object);
        EmoteIconsPlaying.Add(Color.Object);
    }
}

void AVTHUD::DrawWorldBar(const FVector& World, float Fraction, float Width, float Height, const FLinearColor& Fill,
                          const FVector& ViewLocation, const FVector& ViewDirection)
{
    if (FVector::DotProduct(World - ViewLocation, ViewDirection) <= 0.f || FVector::DistSquared(World, ViewLocation) > HudBarRange * HudBarRange)
    {
        return;
    }
    const FVector Screen = Project(World);
    const float X = FMath::RoundToFloat(Screen.X - Width * 0.5f);
    const float Y = FMath::RoundToFloat(Screen.Y - Height * 0.5f);
    const float Filled = Width * FMath::Clamp(Fraction, 0.f, 1.f);
    // cartoon sticker bar, like the HP plate: ink rim, dark groove, colour fill with a shine, quarter ticks
    DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.35f), X - 3.f, Y - 1.f, Width + 6.f, Height + 6.f);   // drop shadow
    DrawRect(HudInk, X - 3.f, Y - 3.f, Width + 6.f, Height + 6.f);
    DrawRect(FLinearColor(1.f, 1.f, 1.f, 0.9f), X - 1.f, Y - 1.f, Width + 2.f, Height + 2.f);
    DrawRect(HudGroove, X, Y, Width, Height);
    if (Filled > 0.f)
    {
        DrawRect(Fill, X, Y, Filled, Height);
        DrawRect(FLinearColor(1.f, 1.f, 1.f, 0.32f), X, Y, Filled, FMath::Max(1.f, FMath::RoundToFloat(Height * 0.32f)));
        DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.18f), X, Y + Height - FMath::Max(1.f, FMath::RoundToFloat(Height * 0.22f)), Filled, FMath::Max(1.f, FMath::RoundToFloat(Height * 0.22f)));
    }
    for (int32 Quarter = 1; Quarter < 4; ++Quarter)
    {
        DrawRect(FLinearColor(HudInk.R, HudInk.G, HudInk.B, 0.5f), FMath::RoundToFloat(X + Width * Quarter * 0.25f) - 1.f, Y, 2.f, Height);
    }
}

void AVTHUD::DrawHUD()
{
    Super::DrawHUD();
    APlayerController* PC = GetOwningPlayerController();
    const AVTGameState* GS = GetWorld() ? GetWorld()->GetGameState<AVTGameState>() : nullptr;
    if (!Canvas || !PC || !GS) return;
    if (const AVTPlayerController* Mine = Cast<AVTPlayerController>(PC); Mine && Mine->GetTowerReveal())
    {
        // the match is over: only the towers, no HP bars
        Mine->GetTowerReveal()->DrawSplit(*this, Canvas->ClipX, Canvas->ClipY);
        return;
    }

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
            DrawWorldBar(Fighter->GetActorLocation() + FVector(0.f, 0.f, 135.f), Fraction, 104.f, 12.f,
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
    if ((Phase != EVTMatchPhase::Fight && Phase != EVTMatchPhase::Explore) || !Me || Me->IsDead()) return;

    // crosshair: the throw and the hook go where this points, and the tower while exploring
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
    // the skill slots and my HP plate are in the UMG HUD (UVTHUDWidget, bottom left)
    if (Phase == EVTMatchPhase::Fight) DrawEmoteSlots(Me->GetEmoteIndex());
}

void AVTHUD::DrawEmoteSlots(int32 Playing)
{
    // cartoon stickers like the UMG HUD: navy ink slot with a white rim, honey when that emote is playing,
    // the key number on a paper tag under each
    const float Size = 52.f, Gap = 10.f, Margin = 28.f, B = 3.f;
    const FLinearColor TagPaper = FLinearColor::FromSRGBColor(FColor(0xFF, 0xF6, 0xE0));
    UFont* Font = GEngine ? GEngine->GetMediumFont() : nullptr;
    const AVTPlayerController* PC = Cast<AVTPlayerController>(PlayerOwner);
    const bool bPad = PC && PC->IsUsingGamepad();
    for (int32 i = 0; i < 4; ++i)
    {
        const bool bOn = Playing == i + 1;
        const float X = Margin + i * (Size + Gap), Y = Margin;
        DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.35f), X - B, Y - B + 3.f, Size + 2.f * B, Size + 2.f * B);   // drop shadow
        DrawRect(bOn ? HudBarItem : FLinearColor::White, X - B, Y - B, Size + 2.f * B, Size + 2.f * B);
        DrawRect(bOn ? HudGroove : FLinearColor(HudInk.R, HudInk.G, HudInk.B, 0.92f), X, Y, Size, Size);
        UTexture2D* Icon = bOn && EmoteIconsPlaying.IsValidIndex(i) ? EmoteIconsPlaying[i] : EmoteIcons.IsValidIndex(i) ? EmoteIcons[i] : nullptr;
        if (Icon)
        {
            DrawTexture(Icon, X + 2.f, Y + 2.f, Size - 4.f, Size - 4.f, 0.f, 0.f, 1.f, 1.f, FLinearColor::White, BLEND_Translucent);
        }
        const FString Key = FString::FromInt(i + 1);
        float KW = 0.f, KH = 0.f;
        GetTextSize(Key, KW, KH, Font);
        const float TagW = 26.f, TagH = 20.f;
        const float TagX = X + (Size - TagW) * 0.5f, TagY = Y + Size + B + 4.f;
        DrawRect(HudInk, TagX - 2.f, TagY - 2.f, TagW + 4.f, TagH + 4.f);
        DrawRect(bOn ? HudBarItem : TagPaper, TagX, TagY, TagW, TagH);
        if (bPad)
        {
            // gamepad: a small d-pad with the arm to press in ink (up, right, down, left)
            const FVector2D Arms[4] = { { 0.0, -1.0 }, { 1.0, 0.0 }, { 0.0, 1.0 }, { -1.0, 0.0 } };
            const float Arm = 5.f, PX = TagX + TagW * 0.5f, PY = TagY + TagH * 0.5f;
            const FLinearColor Dim = FLinearColor::FromSRGBColor(FColor(0xB9, 0xB4, 0xA6));
            DrawRect(Dim, PX - Arm * 0.5f, PY - Arm * 0.5f, Arm, Arm);
            for (int32 Side = 0; Side < 4; ++Side)
            {
                DrawRect(Side == i ? HudInk : Dim, PX + Arms[Side].X * Arm - Arm * 0.5f, PY + Arms[Side].Y * Arm - Arm * 0.5f, Arm, Arm);
            }
            continue;
        }
        DrawText(Key, HudInk, TagX + (TagW - KW) * 0.5f, TagY + (TagH - KH) * 0.5f, Font);
    }
}
