#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "VTCreditsWidget.generated.h"

class UScrollBox;

/** 메인 메뉴의 크레딧 창. 천천히 저절로 올라가고, 휠이나 방향키로 직접 움직이면 멈춘다 */
UCLASS()
class VENDINGTOWER_API UVTCreditsWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	virtual bool Initialize() override;
	/** 화면에 띄운 뒤: 맨 위에서 다시 시작 */
	void PrepareForOpen();

	FSimpleMulticastDelegate OnClosed;

protected:
	virtual void NativeTick(const FGeometry& Geometry, float DeltaSeconds) override;
	virtual FReply NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;

	UFUNCTION() void HandleClose();
	UFUNCTION() void HandleScrolled(float Offset);

	UPROPERTY(Transient) TObjectPtr<UScrollBox> Scroll;
	UPROPERTY(Transient) TObjectPtr<class UButton> CloseButton;
	float Age = 0.f;
	bool bAuto = true;
	float AutoOffset = 0.f;
};
