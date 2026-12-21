#include "VTAnimNotify_Hit.h"
#include "VTVendingCharacter.h"
#include "Animation/AnimMontage.h"
#include "Components/SkeletalMeshComponent.h"

UVTAnimNotify_Hit::UVTAnimNotify_Hit(const FObjectInitializer& ObjectInitializer)
    : Super(ObjectInitializer)
{
    bIsNativeBranchingPoint = true;
}

FString UVTAnimNotify_Hit::GetNotifyName_Implementation() const
{
    return TEXT("AN_VT_Hit");
}

void UVTAnimNotify_Hit::BranchingPointNotify(FBranchingPointNotifyPayload& Payload)
{
    if (USkeletalMeshComponent* Mesh = Payload.SkelMeshComponent)
    {
        if (AVTVendingCharacter* Character = Cast<AVTVendingCharacter>(Mesh->GetOwner()))
        {
            Character->HandleAttackNotify(Mesh, Payload.MontageInstanceID);
        }
    }
}

#if WITH_EDITOR
bool UVTAnimNotify_Hit::CanBePlaced(UAnimSequenceBase* Animation) const
{
    return Animation && Animation->IsA<UAnimMontage>();
}
#endif
