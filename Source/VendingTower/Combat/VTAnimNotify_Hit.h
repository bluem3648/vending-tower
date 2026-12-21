#pragma once

#include "Animation/AnimNotifies/AnimNotify.h"
#include "VTAnimNotify_Hit.generated.h"

UCLASS(meta=(DisplayName="AN_VT_Hit"))
class VENDINGTOWER_API UVTAnimNotify_Hit : public UAnimNotify
{
    GENERATED_BODY()

public:
    UVTAnimNotify_Hit(const FObjectInitializer& ObjectInitializer);

    virtual FString GetNotifyName_Implementation() const override;
    virtual void BranchingPointNotify(FBranchingPointNotifyPayload& Payload) override;

#if WITH_EDITOR
    virtual bool CanBePlaced(UAnimSequenceBase* Animation) const override;
#endif
};
