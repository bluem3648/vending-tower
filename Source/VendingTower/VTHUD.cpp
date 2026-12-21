#include "VTHUD.h"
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
    const FLinearColor HudBarMine(0.35f, 0.9f, 0.4f);
    const FLinearColor HudBarTheirs(0.95f, 0.28f, 0.22f);
    const FLinearColor HudBarItem(1.f, 0.76f, 0.2f);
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

    // skill slots, bottom right: dash, throw, hook
    const float Size = 68.f, Gap = 14.f, Margin = 26.f, KeyH = 22.f;
    const float Top = Canvas->ClipY - Margin - KeyH - 6.f - Size;
    const float Left = Canvas->ClipX - Margin - (3.f * Size + 2.f * Gap);
    for (int32 Skill = 0; Skill < 3; ++Skill)
    {
        DrawSkillSlot(Skill, Left + Skill * (Size + Gap), Top, Size, Me->GetSkillCooldownLeft(Skill), Me->GetSkillCooldown(Skill));
    }

    DrawEmoteSlots(Me->GetEmoteIndex());
}

void AVTHUD::DrawEmoteSlots(int32 Playing)
{
    // smaller than the skill slots, lavender rims, the key number on a cream tag under each
    const float Size = 52.f, Gap = 10.f, Margin = 26.f, B = 3.f;
    const FLinearColor Rim(0.81f, 0.80f, 0.96f);
    const FLinearColor Lit(1.f, 0.86f, 0.42f);
    UFont* Font = GEngine ? GEngine->GetMediumFont() : nullptr;
    for (int32 i = 0; i < 4; ++i)
    {
        const bool bOn = Playing == i + 1;
        const float X = Margin + i * (Size + Gap), Y = Margin;
        DrawRect(bOn ? Lit : Rim, X - B, Y - B, Size + 2.f * B, Size + 2.f * B);
        DrawRect(bOn ? FLinearColor(0.24f, 0.2f, 0.3f, 0.95f) : FLinearColor(0.12f, 0.137f, 0.15f, 0.92f), X, Y, Size, Size);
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
        DrawRect(bOn ? Lit : FLinearColor(0.91f, 0.89f, 0.81f), TagX, TagY, TagW, TagH);
        DrawText(Key, FLinearColor(0.12f, 0.137f, 0.15f), TagX + (TagW - KW) * 0.5f, TagY + (TagH - KH) * 0.5f, Font);
    }
}

namespace
{
    const FLinearColor SkillCream(0.91f, 0.89f, 0.81f);
    const FLinearColor SkillSlotBack(0.12f, 0.137f, 0.15f, 0.92f);
    const FLinearColor SkillRims[3] = { FLinearColor(0.94f, 0.58f, 0.58f), FLinearColor(0.98f, 0.78f, 0.46f), FLinearColor(0.52f, 0.72f, 0.92f) };
    const TCHAR* SkillKeys[3] = { TEXT("SHIFT"), TEXT("E"), TEXT("Q") };
}

void AVTHUD::DrawSkillSlot(int32 Skill, float X, float Y, float Size, float Wait, float Total)
{
    const bool bReady = Wait <= 0.f;
    const FLinearColor Rim = bReady ? SkillRims[Skill] : FLinearColor(0.45f, 0.45f, 0.45f);
    const float B = 3.f;
    DrawRect(Rim, X - B, Y - B, Size + 2.f * B, Size + 2.f * B);
    DrawRect(SkillSlotBack, X, Y, Size, Size);
    DrawSkillIcon(Skill, X + Size * 0.5f, Y + Size * 0.5f, Size / 52.f * 0.78f);

    UFont* Font = GEngine ? GEngine->GetMediumFont() : nullptr;
    if (!bReady)
    {
        // the shade drains from the top as the skill recharges
        const float Fill = Size * FMath::Clamp(Wait / FMath::Max(Total, 0.01f), 0.f, 1.f);
        DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.62f), X, Y + Size - Fill, Size, Fill);
        UFont* Big = GEngine ? GEngine->GetLargeFont() : nullptr;
        const FString Secs = FString::FromInt(FMath::CeilToInt(Wait));
        float TW = 0.f, TH = 0.f;
        GetTextSize(Secs, TW, TH, Big, 1.4f);
        DrawText(Secs, FLinearColor(0.f, 0.f, 0.f, 0.8f), X + (Size - TW) * 0.5f + 2.f, Y + (Size - TH) * 0.5f + 2.f, Big, 1.4f);
        DrawText(Secs, FLinearColor::White, X + (Size - TW) * 0.5f, Y + (Size - TH) * 0.5f, Big, 1.4f);
    }

    // key name on a cream tag under the slot
    const FString Key = SkillKeys[Skill];
    float KW = 0.f, KH = 0.f;
    GetTextSize(Key, KW, KH, Font);
    const float TagW = FMath::Max(46.f, KW + 16.f), TagH = 22.f;
    const float TagX = X + (Size - TagW) * 0.5f, TagY = Y + Size + B + 5.f;
    DrawRect(bReady ? SkillCream : FLinearColor(0.6f, 0.6f, 0.58f), TagX, TagY, TagW, TagH);
    DrawText(Key, FLinearColor(0.12f, 0.137f, 0.15f), TagX + (TagW - KW) * 0.5f, TagY + (TagH - KH) * 0.5f, Font);
}

void AVTHUD::DrawSkillIcon(int32 Skill, float CX, float CY, float S)
{
    // icons are laid out on a 52x52 grid centred on (26, 26), like the approved mock-up
    auto P = [&](float GX, float GY) { return FVector2D(CX + (GX - 26.f) * S, CY + (GY - 26.f) * S); };
    auto Line = [&](float AX, float AY, float BX, float BY, const FLinearColor& C, float W)
    {
        const FVector2D A = P(AX, AY), Bv = P(BX, BY);
        DrawLine(A.X, A.Y, Bv.X, Bv.Y, C, W * S);
    };
    auto Box = [&](float GX, float GY, float W, float H, const FLinearColor& C)
    {
        const FVector2D A = P(GX, GY);
        DrawRect(C, A.X, A.Y, W * S, H * S);
    };
    const FLinearColor White(1.f, 1.f, 1.f);

    if (Skill == 0)
    {
        // dash: a running vending machine with speed lines behind it
        Box(25.f, 9.f, 20.f, 32.f, White);
        Box(26.f, 10.f, 18.f, 30.f, FLinearColor(0.89f, 0.29f, 0.29f));
        Box(30.f, 15.f, 10.f, 9.f, FLinearColor(0.62f, 0.83f, 0.94f));
        Box(30.f, 30.f, 10.f, 3.f, FLinearColor(0.2f, 0.2f, 0.2f));
        Line(4.f, 16.f, 20.f, 16.f, White, 3.f);
        Line(8.f, 25.f, 22.f, 25.f, FLinearColor(0.94f, 0.58f, 0.58f), 3.f);
        Line(4.f, 34.f, 20.f, 34.f, White, 3.f);
    }
    else if (Skill == 1)
    {
        // throw: a can flying off along a dashed arc
        FVector2D Prev(6.f, 42.f);
        for (int32 i = 1; i <= 10; ++i)
        {
            const float T = i / 10.f;
            const FVector2D Q = (1 - T) * (1 - T) * FVector2D(6.f, 42.f) + 2 * (1 - T) * T * FVector2D(16.f, 8.f) + T * T * FVector2D(36.f, 16.f);
            if (i % 2) Line(Prev.X, Prev.Y, Q.X, Q.Y, FLinearColor(0.98f, 0.78f, 0.46f), 3.f);
            Prev = Q;
        }
        // tilted can: a thick red stroke with a white band and a grey lid
        const FVector2D Axis = FVector2D(0.5f, 0.866f);       // 30 degrees off vertical
        const FVector2D Mid(40.f, 17.f);
        const FVector2D A = Mid - Axis * 11.f, Bc = Mid + Axis * 11.f;
        Line(A.X, A.Y, Bc.X, Bc.Y, White, 17.f);
        Line(A.X + Axis.X, A.Y + Axis.Y, Bc.X - Axis.X, Bc.Y - Axis.Y, FLinearColor(0.89f, 0.29f, 0.29f), 14.f);
        Line(Mid.X - Axis.X * 2.f, Mid.Y - Axis.Y * 2.f, Mid.X + Axis.X * 2.f, Mid.Y + Axis.Y * 2.f, White, 14.f);
        Line(A.X - Axis.X * 2.f, A.Y - Axis.Y * 2.f, A.X, A.Y, FLinearColor(0.8f, 0.8f, 0.8f), 9.f);
    }
    else
    {
        // hook: chain links ending in an arrow tip, aimed up-right
        const FVector2D Dir = FVector2D(1.f, -1.f).GetSafeNormal();
        const FVector2D Side(-Dir.Y, Dir.X);
        const FVector2D Links[3] = { FVector2D(14.f, 40.f), FVector2D(22.f, 32.f), FVector2D(30.f, 24.f) };
        for (int32 L = 0; L < 3; ++L)
        {
            const FLinearColor C = L % 2 ? FLinearColor(0.87f, 0.87f, 0.87f) : FLinearColor(0.73f, 0.73f, 0.73f);
            FVector2D Prev;
            for (int32 i = 0; i <= 12; ++i)
            {
                const float Ang = i / 12.f * 2.f * PI;
                const FVector2D Q = Links[L] + Dir * (6.f * FMath::Cos(Ang)) + Side * (4.f * FMath::Sin(Ang));
                if (i) Line(Prev.X, Prev.Y, Q.X, Q.Y, C, 3.f);
                Prev = Q;
            }
        }
        Line(36.f, 18.f, 46.f, 8.f, White, 4.f);
        Line(46.f, 8.f, 37.f, 8.f, White, 4.f);
        Line(46.f, 8.f, 46.f, 17.f, White, 4.f);
    }
}
