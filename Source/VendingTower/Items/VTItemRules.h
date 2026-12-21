#pragma once

#include "../VTTypes.h"

namespace VTItemRules
{
    inline const FName RowNames[] = {FName(TEXT("Can")), FName(TEXT("Snack")), FName(TEXT("PetBottle")), FName(TEXT("GlassBottle"))};
    inline constexpr EVTItemKind Kinds[] = {EVTItemKind::Can, EVTItemKind::Snack, EVTItemKind::PetBottle, EVTItemKind::GlassBottle};

    inline FVTItemType DefaultType(EVTItemKind Kind)
    {
        FVTItemType Type;
        Type.Kind = Kind;
        Type.Width = 40.f;
        Type.Height = 50.f;
        Type.SpawnWeight = 4.f;
        switch (Kind)
        {
        case EVTItemKind::Snack:
            Type.Width = 70.f;
            Type.Height = 25.f;
            Type.SpawnWeight = 3.f;
            break;
        case EVTItemKind::PetBottle:
            Type.Width = 30.f;
            Type.Height = 80.f;
            Type.SpawnWeight = 2.f;
            break;
        case EVTItemKind::GlassBottle:
            Type.Width = 30.f;
            Type.Height = 75.f;
            Type.SpawnWeight = 1.f;
            break;
        default:
            break;
        }
        return Type;
    }

    inline EVTLandingGrade Grade(float DropOffset, float SupportCenter, float SupportWidth)
    {
        const float Ratio = FMath::Abs(DropOffset - SupportCenter) / SupportWidth;
        if (Ratio <= 0.10f) return EVTLandingGrade::Perfect;
        if (Ratio <= 0.40f) return EVTLandingGrade::Good;
        if (Ratio <= 0.50f) return EVTLandingGrade::Risky;
        return EVTLandingGrade::Miss;
    }

    inline EVTItemKind SelectKind(const TArray<FVTItemType>& Types, double UnitRoll)
    {
        double Total = 0.0;
        for (const FVTItemType& Type : Types)
        {
            Total += Type.SpawnWeight;
        }

        const double Target = UnitRoll * Total;
        double Cumulative = 0.0;
        EVTItemKind LastPositive = EVTItemKind::Can;
        for (const FVTItemType& Type : Types)
        {
            if (Type.SpawnWeight <= 0.f) continue;
            LastPositive = Type.Kind;
            Cumulative += Type.SpawnWeight;
            if (Target < Cumulative) return Type.Kind;
        }
        return LastPositive;
    }
}
