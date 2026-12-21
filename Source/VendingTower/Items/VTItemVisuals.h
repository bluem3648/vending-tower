#pragma once

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"

namespace VTItemVisuals
{
    // Engine primitives are centered. Fit them to the row and move the mesh above the actor pivot.
    inline void FitPrimitive(UStaticMeshComponent& Component, float Width, float Height)
    {
        if (const UStaticMesh* Mesh = Component.GetStaticMesh())
        {
            const FBoxSphereBounds Bounds = Mesh->GetBounds();
            const FVector Size = Bounds.BoxExtent * 2.0;
            const FVector Scale(Width / Size.X, Width / Size.Y, Height / Size.Z);
            Component.SetRelativeScale3D(Scale);
            Component.SetRelativeLocation(FVector(0.0, 0.0, Height * 0.5) - Bounds.Origin * Scale);
        }
    }
}
