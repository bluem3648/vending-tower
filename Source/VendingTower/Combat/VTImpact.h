#pragma once

#include "CoreMinimal.h"
#include "VTHitPopup.h"
#include "VTImpact.generated.h"

UENUM()
enum class EVTImpact : uint8
{
    Jab, Hook, FrontKick, SpinKick, Kick, Guard
};

namespace VTImpact
{
    struct FProfile
    {
        EVTHitWord Word;
        const TCHAR* Sound;
        float Pitch;
        float FlashSeconds;
        float Strength;
        float RecoilSeconds;
        float AttackerDegrees;
        float TargetDegrees;
    };

    inline constexpr FProfile Profiles[] = {
        {EVTHitWord::Pow,    TEXT("SFX_VT_Impact_Light"), 1.00f, .055f, .45f, .110f, .32f, .42f},
        {EVTHitWord::Bam,    TEXT("SFX_VT_Impact_Light"),  .95f, .065f, .45f, .115f, .40f, .52f},
        {EVTHitWord::Wham,   TEXT("SFX_VT_Impact_Light"),  .90f, .075f, .45f, .120f, .50f, .64f},
        {EVTHitWord::Kaboom, TEXT("SFX_VT_Impact_Heavy"), 1.00f, .095f, .65f, .170f, .95f, 1.15f},
        {EVTHitWord::Wham,   TEXT("SFX_VT_Impact_Kick"),  1.00f, .085f, .65f, .150f, .75f, .92f},
        {EVTHitWord::Block,  TEXT("SFX_VT_Impact_Guard"), 1.00f, .050f, .95f, .050f, .06f, 0.f},
    };
    static_assert(UE_ARRAY_COUNT(Profiles) == static_cast<uint8>(EVTImpact::Guard) + 1);

    constexpr EVTImpact Select(bool bKick, uint8 Stage)
    {
        return bKick ? EVTImpact::Kick : static_cast<EVTImpact>(FMath::Min<uint8>(Stage, 3));
    }

    constexpr const FProfile& Get(EVTImpact Kind)
    {
        return Profiles[static_cast<uint8>(Kind)];
    }

    // A sharp kick and one smaller rebound. Keep the short guard tap unipolar.
    inline float Pulse(float Age, float Duration)
    {
        if (Age < 0.f || Age >= Duration) return 0.f;
        const float Rise = FMath::Min(.020f, Duration * .3f);
        if (Age < Rise) return FMath::SmoothStep(0.f, Rise, Age);
        if (Duration <= .05f) return 1.f - FMath::SmoothStep(Rise, Duration, Age);
        const float Rebound = Duration * .59f;
        if (Age < Rebound) return FMath::Lerp(1.f, -.24f, FMath::SmoothStep(Rise, Rebound, Age));
        return FMath::Lerp(-.24f, 0.f, FMath::SmoothStep(Rebound, Duration, Age));
    }
}
