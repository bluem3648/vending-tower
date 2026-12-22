#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "VTMenuNav.generated.h"

class SWidget;

/**
 * 게임패드로 메뉴 다루기. 메뉴가 떠 있는데 고른 버튼이 없으면 방향키나 A 를 누를 때 첫 버튼을 고르고,
 * 고른 버튼을 살짝 키워 어디에 있는지 보이게 한다. 버튼 사이 이동과 A 누르기는 엔진 기본 기능이다.
 */
UCLASS()
class VENDINGTOWER_API UVTMenuNavSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** 이 위젯 아래에서 고를 수 있는 첫 버튼 */
	static TSharedPtr<SWidget> FindFirstButton(const TSharedRef<SWidget>& Root);

	/** 마지막에 쓴 것이 게임패드인지. 매치가 시작될 때 안내 글을 맞추는 데도 쓴다 */
	bool IsUsingGamepad() const { return bPad; }

private:
	friend class FVTMenuNavInput;
	bool HandleTick(float DeltaTime);
	void Highlight(const TSharedPtr<SWidget>& Button);

	TSharedPtr<class FVTMenuNavInput> Input;
	FTSTicker::FDelegateHandle Ticker;
	TWeakPtr<SWidget> Highlighted;
	bool bPad = false;
};
