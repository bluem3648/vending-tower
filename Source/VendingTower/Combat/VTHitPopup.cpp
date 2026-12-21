#include "VTHitPopup.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Camera/PlayerCameraManager.h"

namespace
{
    constexpr float PopupPopTime = 0.09f;     // grow past full size
    constexpr float PopupSettleTime = 0.16f;  // back to full size
    constexpr float PopupLife = 0.75f;
    constexpr float PopupFadeTime = 0.25f;
    constexpr float PopupBaseSize = 1.3f;     // plane is 100cm: 130cm sticker

    // Art/Source/FX/HitPopups (T_VT_Hit_*), material M_VT_HitPopup: see vt_build_content.py "fx" step.
    constexpr const TCHAR* HitPopupWords[] = {
        TEXT("/Game/VendingTower/FX/T_VT_Hit_Pow.T_VT_Hit_Pow"),
        TEXT("/Game/VendingTower/FX/T_VT_Hit_Bam.T_VT_Hit_Bam"),
        TEXT("/Game/VendingTower/FX/T_VT_Hit_Wham.T_VT_Hit_Wham"),
        TEXT("/Game/VendingTower/FX/T_VT_Hit_Kaboom.T_VT_Hit_Kaboom"),
        TEXT("/Game/VendingTower/FX/T_VT_Hit_Block.T_VT_Hit_Block"),
    };
    static_assert(UE_ARRAY_COUNT(HitPopupWords) == static_cast<int32>(EVTHitWord::Block) + 1);
}

AVTHitPopup::AVTHitPopup()
{
    PrimaryActorTick.bCanEverTick = true;
    SetReplicates(false);
    Card = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Card"));
    RootComponent = Card;
    Card->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Card->SetCastShadow(false);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Plane(TEXT("/Engine/BasicShapes/Plane.Plane"));
    if (Plane.Succeeded())
    {
        Card->SetStaticMesh(Plane.Object);
    }
}

void AVTHitPopup::Spawn(const UObject* WorldContext, const FVector& Location, EVTHitWord Word)
{
    UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
    if (!World || World->GetNetMode() == NM_DedicatedServer) return;

    UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/VendingTower/FX/M_VT_HitPopup.M_VT_HitPopup"));
    const int32 Index = static_cast<int32>(Word);
    if (Index >= UE_ARRAY_COUNT(HitPopupWords)) return;
    UTexture2D* Texture = LoadObject<UTexture2D>(nullptr, HitPopupWords[Index]);
    if (!Base || !Texture) return;

    FActorSpawnParameters Params;
    Params.ObjectFlags |= RF_Transient;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    AVTHitPopup* Popup = World->SpawnActor<AVTHitPopup>(Location, FRotator::ZeroRotator, Params);
    if (!Popup) return;
    Popup->Material = UMaterialInstanceDynamic::Create(Base, Popup);
    Popup->Material->SetTextureParameterValue(TEXT("Tex"), Texture);
    Popup->Material->SetScalarParameterValue(TEXT("Fade"), 1.f);
    Popup->Card->SetMaterial(0, Popup->Material);
    Popup->Roll = FMath::FRandRange(-18.f, 18.f);
    Popup->Size = Word == EVTHitWord::Kaboom ? 1.25f : 1.f;   // KABOOM is a wider word
    Popup->Origin = Location + FVector(0.0, 0.0, 60.0);
    Popup->Card->SetWorldScale3D(FVector(0.01f));
    Popup->SetLifeSpan(PopupLife + 0.05f);
}

void AVTHitPopup::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    Age += DeltaSeconds;

    // pop: 0 -> 1.25 -> 1, then hold and fade
    float Scale = 1.f;
    if (Age < PopupPopTime) Scale = FMath::InterpEaseOut(0.f, 1.25f, Age / PopupPopTime, 2.f);
    else if (Age < PopupSettleTime) Scale = FMath::Lerp(1.25f, 1.f, (Age - PopupPopTime) / (PopupSettleTime - PopupPopTime));
    const float Fade = FMath::Clamp((PopupLife - Age) / PopupFadeTime, 0.f, 1.f);
    if (Material) Material->SetScalarParameterValue(TEXT("Fade"), Fade);

    // face the camera (plane normal is +Z) and drift up a little
    FVector ToCamera = FVector::BackwardVector;
    if (APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0))
    {
        ToCamera = (Camera->GetCameraLocation() - Origin).GetSafeNormal();
    }
    const FVector Location = Origin + FVector(0.0, 0.0, 25.0 * Age) + ToCamera * 40.0;
    // Engine plane: U runs +X, V runs +Y (V=0 is the image top), so local -Y is the image's up.
    const FRotator Facing = FRotationMatrix::MakeFromZY(ToCamera, -FVector::UpVector).Rotator();
    const FQuat Spin(ToCamera, FMath::DegreesToRadians(Roll));
    SetActorLocationAndRotation(Location, Spin * Facing.Quaternion());
    Card->SetWorldScale3D(FVector(FMath::Max(0.01f, PopupBaseSize * Size * Scale)));
}
