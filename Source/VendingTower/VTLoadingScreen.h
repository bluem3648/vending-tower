#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

class SBorder;
class SBox;
class STextBlock;
struct FCompositeFont;

/**
 * 게임 시작·맵 이동·본게임 진입 때 쓰는 카툰풍 Slate 로딩 화면.
 * UUserWidget 이 아니라 순수 Slate 위젯이라 OpenLevel / ClientTravel 중에도 GC 없이 유지되고,
 * MoviePlayer 스레드와 게임 스레드 양쪽에서 안전하게 동작한다.
 */
class VENDINGTOWER_API SVTLoadingScreen : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SVTLoadingScreen)
		: _bForMoviePlayer(false)
		, _InitialTitle(FText::FromString(TEXT("Vending Tower")))
		, _InitialStatus(NSLOCTEXT("VTLoading", "LoadingDefault", "불러오는 중..."))
		, _InitialTip(FText::GetEmpty())
	{}
		SLATE_ARGUMENT(bool, bForMoviePlayer)
		SLATE_ARGUMENT(FText, InitialTitle)
		SLATE_ARGUMENT(FText, InitialStatus)
		SLATE_ARGUMENT(FText, InitialTip)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	/** 투명도(0..1), 진행률(0..1), 상태 문구, 카드 표시 여부를 갱신 */
	void UpdateVisuals(float InOpacity, float InProgress, const FText& InStatus, bool bShowCard, float InAnimTime);

	/** 상단 팁 문구 교체 */
	void SetTip(const FText& InTip);

	/** 현재 표시 중인 제목/진행률(테스트·디버그용) */
	float GetDisplayedProgress() const { return DisplayedProgress; }
	float GetDisplayedOpacity() const { return DisplayedOpacity; }

private:
	FSlateFontInfo MakeLoadingFont(float Size, FName Typeface) const;
	TSharedPtr<const FCompositeFont> ThreadSafeFont;

	TSharedPtr<SWidget> CardRoot;
	TSharedPtr<SBorder> BackdropBorder;
	TSharedPtr<SBorder> ProgressFill;
	TSharedPtr<SBox> ProgressTrackBox;
	TSharedPtr<STextBlock> StatusText;
	TSharedPtr<STextBlock> PercentText;
	TSharedPtr<STextBlock> TipText;
	TSharedPtr<SWidget> Dots[3];

	bool bForMoviePlayer = false;
	float DisplayedProgress = 0.f;
	float DisplayedOpacity = 1.f;
	bool bCardVisible = true;
};
