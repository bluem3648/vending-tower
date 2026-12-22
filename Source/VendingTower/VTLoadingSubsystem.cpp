#include "VTLoadingSubsystem.h"

#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "MoviePlayer.h"
#include "Misc/CoreDelegates.h"
#include "Misc/CoreMisc.h"
#include "UObject/UObjectGlobals.h"
#include "VTCartoonFilter.h"
#include "VTLoadingScreen.h"
#include "VTPlayerController.h"
#include "VTWidgetUtils.h"

#if WITH_EDITOR
#include "ShaderCompiler.h"
#endif

#define LOCTEXT_NAMESPACE "VTLoading"

namespace
{
	constexpr int32 LoadingZOrder = 1000;
	constexpr float FadeInDuration = 0.26f;
	constexpr float MatchFadeInDuration = 0.16f;
	constexpr float HoldFullDuration = 0.22f;
	constexpr float MatchHoldFullDuration = 0.16f;
	constexpr float FadeOutDuration = 0.42f;
	constexpr float MatchFadeOutDuration = 0.30f;
	constexpr float MaxShaderWaitSeconds = 5.0f;
	constexpr float MaxLoadingSafetySeconds = 12.0f;

	float EaseOutCubic(float T)
	{
		const float Inv = 1.f - FMath::Clamp(T, 0.f, 1.f);
		return 1.f - Inv * Inv * Inv;
	}

	float EaseInOutQuad(float T)
	{
		const float X = FMath::Clamp(T, 0.f, 1.f);
		return X < 0.5f ? 2.f * X * X : 1.f - FMath::Pow(-2.f * X + 2.f, 2.f) * 0.5f;
	}

	void AddPaths(TArray<FSoftObjectPath>& Out, std::initializer_list<const TCHAR*> Paths)
	{
		for (const TCHAR* Path : Paths)
		{
			Out.Emplace(Path);
		}
	}

	const TArray<FText>& GetGameplayTips()
	{
		static const TArray<FText> Tips = {
			LOCTEXT("Tip1", "팁: 캔을 정중앙에 정확히 놓으면 내구도가 1.5배가 됩니다"),
			LOCTEXT("Tip2", "팁: 우클릭 가드를 유지하면 피격 넉백이 크게 줄어듭니다"),
			LOCTEXT("Tip3", "팁: 탐색 단계에서는 상대 고스트가 서로 보이지 않습니다"),
			LOCTEXT("Tip4", "팁: 경기가 끝나면 같은 방으로 바로 돌아가 재대결할 수 있습니다"),
			LOCTEXT("Tip5", "팁: 좌클릭을 연타하면 4단계 콤보 공격이 나갑니다"),
			LOCTEXT("Tip6", "팁: 방 만들기에서 '혼자'를 고르면 AI와 대전하거나 연습할 수 있어요"),
			LOCTEXT("Tip7", "팁: 물건을 하나도 못 쌓으면 싸움이 시작될 때 바로 탈락해요"),
			LOCTEXT("Tip8", "팁: 지하철역에서 안내음이 울리면 곧 열차가 지나가요. 선로에서 얼른 나오세요"),
		};
		return Tips;
	}
}

TArray<FSoftObjectPath> UVTLoadingSubsystem::GetManifestForMap(const FString& MapName)
{
	TArray<FSoftObjectPath> Assets;

	// 공통: 카툰 포스트 프로세스 필터 + 메인 UI + 캐릭터 기본 에셋 + UI 사운드
	AddPaths(Assets, {
		TEXT("/Game/VendingTower/FX/M_VT_CartoonPost.M_VT_CartoonPost"),
		TEXT("/Game/VendingTower/FX/MI_VT_Cartoon_Anime.MI_VT_Cartoon_Anime"),
		TEXT("/Game/VendingTower/FX/MI_VT_Cartoon_Comic.MI_VT_Cartoon_Comic"),
		TEXT("/Game/VendingTower/UI/WBP_VT_MainMenu.WBP_VT_MainMenu_C"),
		TEXT("/Game/VendingTower/Characters/Art/SK_VT_Vending.SK_VT_Vending"),
		TEXT("/Game/VendingTower/Characters/Art/MI_VT_Vending_Red.MI_VT_Vending_Red"),
		TEXT("/Game/VendingTower/Characters/Art/MI_VT_Vending_Blue.MI_VT_Vending_Blue"),
		TEXT("/Game/VendingTower/Characters/Art/MI_VT_Vending_Green.MI_VT_Vending_Green"),
		TEXT("/Game/VendingTower/Audio/BGM_VT_Menu.BGM_VT_Menu"),
		TEXT("/Game/VendingTower/Audio/SFX_VT_UI_Click.SFX_VT_UI_Click"),
		TEXT("/Game/VendingTower/Audio/SFX_VT_UI_Hover.SFX_VT_UI_Hover"),
		TEXT("/Game/VendingTower/Audio/SFX_VT_PauseOpen.SFX_VT_PauseOpen"),
		TEXT("/Game/VendingTower/Audio/SFX_VT_PauseClose.SFX_VT_PauseClose"),
		TEXT("/Game/VendingTower/Audio/SFX_VT_MatchFound.SFX_VT_MatchFound"),
		TEXT("/Game/VendingTower/Audio/SFX_VT_AnchorInvalid.SFX_VT_AnchorInvalid"),
	});

	const bool bIsMenuOnly = MapName.Contains(TEXT("L_MainMenu"));
	if (bIsMenuOnly)
	{
		return Assets;
	}

	// 아레나(본게임): HUD·결과 UI, 모든 캐릭터 모션, 크레인, 아이템 4종+16 디자인, 경기 오디오
	AddPaths(Assets, {
		TEXT("/Game/VendingTower/UI/WBP_VT_HUD.WBP_VT_HUD_C"),
		TEXT("/Game/VendingTower/UI/WBP_VT_Result.WBP_VT_Result_C"),
		TEXT("/Game/VendingTower/Characters/Art/A_VT_Idle.A_VT_Idle"),
		TEXT("/Game/VendingTower/Characters/Art/A_VT_Walk.A_VT_Walk"),
		TEXT("/Game/VendingTower/Characters/Art/A_VT_JumpStart.A_VT_JumpStart"),
		TEXT("/Game/VendingTower/Characters/Art/A_VT_JumpLoop.A_VT_JumpLoop"),
		TEXT("/Game/VendingTower/Characters/Art/A_VT_JumpLand.A_VT_JumpLand"),
		TEXT("/Game/VendingTower/Characters/Art/A_VT_Combo1.A_VT_Combo1"),
		TEXT("/Game/VendingTower/Characters/Art/A_VT_Combo2.A_VT_Combo2"),
		TEXT("/Game/VendingTower/Characters/Art/A_VT_Combo3.A_VT_Combo3"),
		TEXT("/Game/VendingTower/Characters/Art/A_VT_Combo4.A_VT_Combo4"),
		TEXT("/Game/VendingTower/Characters/Art/A_VT_Guard.A_VT_Guard"),
		TEXT("/Game/VendingTower/Characters/Art/A_VT_Kick.A_VT_Kick"),
		TEXT("/Game/VendingTower/Characters/Art/A_VT_HitReact.A_VT_HitReact"),
		TEXT("/Game/VendingTower/Characters/Art/A_VT_Victory.A_VT_Victory"),
		TEXT("/Game/VendingTower/Crane/Art/SM_VT_Crane.SM_VT_Crane"),
		TEXT("/Game/VendingTower/Crane/Art/SM_VT_Crane_Arm.SM_VT_Crane_Arm"),
		TEXT("/Game/VendingTower/Crane/Art/SM_VT_Crane_Hook.SM_VT_Crane_Hook"),
		TEXT("/Game/VendingTower/Crane/Art/M_VT_Crane_Dark.M_VT_Crane_Dark"),
		TEXT("/Game/VendingTower/Crane/Art/M_VT_Crane_Metal.M_VT_Crane_Metal"),
		TEXT("/Game/VendingTower/Crane/Art/M_VT_Crane_Red.M_VT_Crane_Red"),
		TEXT("/Game/VendingTower/Crane/Art/M_VT_Crane_Yellow.M_VT_Crane_Yellow"),
		TEXT("/Game/VendingTower/Items/DT_VT_ItemTypes.DT_VT_ItemTypes"),
		TEXT("/Game/VendingTower/Items/Art/M_VT_Item.M_VT_Item"),
		TEXT("/Game/VendingTower/Items/Art/SM_VT_Item_Can.SM_VT_Item_Can"),
		TEXT("/Game/VendingTower/Items/Art/SM_VT_Item_Snack.SM_VT_Item_Snack"),
		TEXT("/Game/VendingTower/Items/Art/SM_VT_Item_PetBottle.SM_VT_Item_PetBottle"),
		TEXT("/Game/VendingTower/Items/Art/SM_VT_Item_GlassBottle.SM_VT_Item_GlassBottle"),
		TEXT("/Game/VendingTower/Items/Art/MI_VT_Item_Can_01.MI_VT_Item_Can_01"),
		TEXT("/Game/VendingTower/Items/Art/MI_VT_Item_Can_02.MI_VT_Item_Can_02"),
		TEXT("/Game/VendingTower/Items/Art/MI_VT_Item_Can_03.MI_VT_Item_Can_03"),
		TEXT("/Game/VendingTower/Items/Art/MI_VT_Item_Can_04.MI_VT_Item_Can_04"),
		TEXT("/Game/VendingTower/Items/Art/MI_VT_Item_Snack_01.MI_VT_Item_Snack_01"),
		TEXT("/Game/VendingTower/Items/Art/MI_VT_Item_Snack_02.MI_VT_Item_Snack_02"),
		TEXT("/Game/VendingTower/Items/Art/MI_VT_Item_Snack_03.MI_VT_Item_Snack_03"),
		TEXT("/Game/VendingTower/Items/Art/MI_VT_Item_Snack_04.MI_VT_Item_Snack_04"),
		TEXT("/Game/VendingTower/Items/Art/MI_VT_Item_PetBottle_01.MI_VT_Item_PetBottle_01"),
		TEXT("/Game/VendingTower/Items/Art/MI_VT_Item_PetBottle_02.MI_VT_Item_PetBottle_02"),
		TEXT("/Game/VendingTower/Items/Art/MI_VT_Item_PetBottle_03.MI_VT_Item_PetBottle_03"),
		TEXT("/Game/VendingTower/Items/Art/MI_VT_Item_PetBottle_04.MI_VT_Item_PetBottle_04"),
		TEXT("/Game/VendingTower/Items/Art/MI_VT_Item_GlassBottle_01.MI_VT_Item_GlassBottle_01"),
		TEXT("/Game/VendingTower/Items/Art/MI_VT_Item_GlassBottle_02.MI_VT_Item_GlassBottle_02"),
		TEXT("/Game/VendingTower/Items/Art/MI_VT_Item_GlassBottle_03.MI_VT_Item_GlassBottle_03"),
		TEXT("/Game/VendingTower/Items/Art/MI_VT_Item_GlassBottle_04.MI_VT_Item_GlassBottle_04"),
		TEXT("/Game/VendingTower/Audio/AMB_VT_Arena.AMB_VT_Arena"),
		TEXT("/Game/VendingTower/Audio/ATT_VT_World.ATT_VT_World"),
		TEXT("/Game/VendingTower/Audio/BGM_VT_Explore.BGM_VT_Explore"),
		TEXT("/Game/VendingTower/Audio/BGM_VT_Stack.BGM_VT_Stack"),
		TEXT("/Game/VendingTower/Audio/BGM_VT_Fight.BGM_VT_Fight"),
		TEXT("/Game/VendingTower/Audio/SFX_VT_PhaseChange.SFX_VT_PhaseChange"),
		TEXT("/Game/VendingTower/Audio/SFX_VT_CountdownTick.SFX_VT_CountdownTick"),
		TEXT("/Game/VendingTower/Audio/SFX_VT_VendingDispense.SFX_VT_VendingDispense"),
		TEXT("/Game/VendingTower/Audio/SFX_VT_CraneDrop.SFX_VT_CraneDrop"),
		TEXT("/Game/VendingTower/Audio/SFX_VT_AnchorConfirm.SFX_VT_AnchorConfirm"),
		TEXT("/Game/VendingTower/Audio/SFX_VT_Grade_Perfect.SFX_VT_Grade_Perfect"),
		TEXT("/Game/VendingTower/Audio/SFX_VT_Grade_Good.SFX_VT_Grade_Good"),
		TEXT("/Game/VendingTower/Audio/SFX_VT_Grade_Risky.SFX_VT_Grade_Risky"),
		TEXT("/Game/VendingTower/Audio/SFX_VT_Grade_Miss.SFX_VT_Grade_Miss"),
		TEXT("/Game/VendingTower/Audio/SFX_VT_Win.SFX_VT_Win"),
		TEXT("/Game/VendingTower/Audio/SFX_VT_Lose.SFX_VT_Lose"),
		TEXT("/Game/VendingTower/Audio/SFX_VT_Draw.SFX_VT_Draw"),
		TEXT("/Game/VendingTower/Audio/SFX_VT_Swing_Punch.SFX_VT_Swing_Punch"),
		TEXT("/Game/VendingTower/Audio/SFX_VT_Swing_Kick.SFX_VT_Swing_Kick"),
		TEXT("/Game/VendingTower/Audio/SFX_VT_Swing_SpinKick.SFX_VT_Swing_SpinKick"),
		TEXT("/Game/VendingTower/Audio/SFX_VT_Hit_Tower_Can.SFX_VT_Hit_Tower_Can"),
		TEXT("/Game/VendingTower/Audio/SFX_VT_Heavy_Tower_Can.SFX_VT_Heavy_Tower_Can"),
		TEXT("/Game/VendingTower/Audio/SFX_VT_Break_Can.SFX_VT_Break_Can"),
		TEXT("/Game/VendingTower/Audio/SFX_VT_Hit_Tower_Snack.SFX_VT_Hit_Tower_Snack"),
		TEXT("/Game/VendingTower/Audio/SFX_VT_Heavy_Tower_Snack.SFX_VT_Heavy_Tower_Snack"),
		TEXT("/Game/VendingTower/Audio/SFX_VT_Break_Snack.SFX_VT_Break_Snack"),
		TEXT("/Game/VendingTower/Audio/SFX_VT_Hit_Tower_PetBottle.SFX_VT_Hit_Tower_PetBottle"),
		TEXT("/Game/VendingTower/Audio/SFX_VT_Heavy_Tower_PetBottle.SFX_VT_Heavy_Tower_PetBottle"),
		TEXT("/Game/VendingTower/Audio/SFX_VT_Break_PetBottle.SFX_VT_Break_PetBottle"),
		TEXT("/Game/VendingTower/Audio/SFX_VT_Hit_Tower_GlassBottle.SFX_VT_Hit_Tower_GlassBottle"),
		TEXT("/Game/VendingTower/Audio/SFX_VT_Heavy_Tower_GlassBottle.SFX_VT_Heavy_Tower_GlassBottle"),
		TEXT("/Game/VendingTower/Audio/SFX_VT_Break_GlassBottle.SFX_VT_Break_GlassBottle"),
		TEXT("/Game/VendingTower/Audio/SFX_VT_Impact_Light.SFX_VT_Impact_Light"),
		TEXT("/Game/VendingTower/Audio/SFX_VT_Impact_Heavy.SFX_VT_Impact_Heavy"),
		TEXT("/Game/VendingTower/Audio/SFX_VT_Impact_Kick.SFX_VT_Impact_Kick"),
		TEXT("/Game/VendingTower/Audio/SFX_VT_Impact_Guard.SFX_VT_Impact_Guard"),
		TEXT("/Game/VendingTower/FX/M_VT_Impact.M_VT_Impact"),
		TEXT("/Game/VendingTower/FX/M_VT_HitPopup.M_VT_HitPopup"),
		TEXT("/Game/VendingTower/FX/T_VT_Hit_Pow.T_VT_Hit_Pow"),
		TEXT("/Game/VendingTower/FX/T_VT_Hit_Bam.T_VT_Hit_Bam"),
		TEXT("/Game/VendingTower/FX/T_VT_Hit_Wham.T_VT_Hit_Wham"),
		TEXT("/Game/VendingTower/FX/T_VT_Hit_Kaboom.T_VT_Hit_Kaboom"),
		TEXT("/Game/VendingTower/FX/T_VT_Hit_Block.T_VT_Hit_Block"),
		TEXT("/Game/VendingTower/Audio/SFX_VT_Jump.SFX_VT_Jump"),
		TEXT("/Game/VendingTower/Audio/SFX_VT_Land.SFX_VT_Land"),
		TEXT("/Game/VendingTower/Audio/SFX_VT_Footstep.SFX_VT_Footstep"),
	});
	return Assets;
}

bool UVTLoadingSubsystem::ShouldUseLoadingUI() const
{
	return !IsRunningDedicatedServer()
		&& !IsRunningCommandlet()
		&& !GIsAutomationTesting
		&& FSlateApplication::IsInitialized();
}

void UVTLoadingSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	if (!ShouldUseLoadingUI())
	{
		return;
	}

	PreLoadMapHandle = FCoreUObjectDelegates::PreLoadMap.AddUObject(this, &ThisClass::HandlePreLoadMap);
	PostLoadMapHandle = FCoreUObjectDelegates::PostLoadMapWithWorld.AddUObject(this, &ThisClass::HandlePostLoadMap);
	TickerHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &ThisClass::HandleTick));

	// 첫 부팅/PIE 시작 시 raw 씬·UI·필터가 보이지 않도록 프레임 0부터 가리고 프리로드한다
	bPendingBootLoad = true;
	ActiveStatus = LOCTEXT("Booting", "게임 준비 중...");
	ActiveTip = PickRandomTip();
	CurrentAlpha = 1.f;
	DisplayedProgress = 0.f;
	TargetProgress = 0.05f;
	bShowCard = true;
	State = ELoadState::Loading;

	// Viewport 가 이미 열려 있다면 즉시 붙인다
	if (GetGameInstance() && GetGameInstance()->GetGameViewportClient())
	{
		EnsureOverlayAttached();
		if (OverlayWidget.IsValid())
		{
			OverlayWidget->UpdateVisuals(CurrentAlpha, DisplayedProgress, ActiveStatus, true, AnimTime);
		}
	}
}

void UVTLoadingSubsystem::Deinitialize()
{
	if (TickerHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(TickerHandle);
		TickerHandle.Reset();
	}
	if (PreLoadMapHandle.IsValid())
	{
		FCoreUObjectDelegates::PreLoadMap.Remove(PreLoadMapHandle);
		PreLoadMapHandle.Reset();
	}
	if (PostLoadMapHandle.IsValid())
	{
		FCoreUObjectDelegates::PostLoadMapWithWorld.Remove(PostLoadMapHandle);
		PostLoadMapHandle.Reset();
	}
	CancelActiveLoad();
	PendingTravelAction = nullptr;
	RemoveOverlay();
	Super::Deinitialize();
}

FText UVTLoadingSubsystem::PickRandomTip() const
{
	const int32 Idx = FMath::RandRange(0, GetGameplayTips().Num() - 1);
	return GetGameplayTips()[Idx];
}

FText UVTLoadingSubsystem::DefaultStatusForMap(const FString& MapName)
{
	if (MapName.Contains(TEXT("L_Arena")))
	{
		return LOCTEXT("LoadingArena", "아레나 불러오는 중...");
	}
	if (MapName.Contains(TEXT("L_MainMenu")))
	{
		return LOCTEXT("LoadingMenu", "메인 메뉴 준비 중...");
	}
	return LOCTEXT("LoadingDefault", "불러오는 중...");
}

void UVTLoadingSubsystem::EnsureOverlayAttached()
{
	UGameInstance* GI = GetGameInstance();
	UGameViewportClient* Viewport = GI ? GI->GetGameViewportClient() : nullptr;
	if (!Viewport)
	{
		return;
	}

	if (!OverlayWidget.IsValid())
	{
		OverlayWidget = SNew(SVTLoadingScreen)
			.bForMoviePlayer(false)
			.InitialTitle(FText::FromString(TEXT("Vending Tower")))
			.InitialStatus(ActiveStatus.IsEmpty() ? LOCTEXT("LoadingDefault", "불러오는 중...") : ActiveStatus)
			.InitialTip(ActiveTip.IsEmpty() ? PickRandomTip() : ActiveTip);
	}

	if (AttachedViewport.Get() != Viewport)
	{
		RemoveOverlay();
		if (!OverlayWidget.IsValid())
		{
			OverlayWidget = SNew(SVTLoadingScreen)
				.bForMoviePlayer(false)
				.InitialTitle(FText::FromString(TEXT("Vending Tower")))
				.InitialStatus(ActiveStatus)
				.InitialTip(ActiveTip);
		}
		Viewport->AddViewportWidgetContent(OverlayWidget.ToSharedRef(), LoadingZOrder);
		AttachedViewport = Viewport;
	}
}

void UVTLoadingSubsystem::RemoveOverlay(bool bRestoreGameplayInput)
{
	if (OverlayWidget.IsValid())
	{
		if (UGameViewportClient* Viewport = AttachedViewport.Get())
		{
			Viewport->RemoveViewportWidgetContent(OverlayWidget.ToSharedRef());
		}
		OverlayWidget->SetVisibility(EVisibility::Collapsed);
	}
	AttachedViewport.Reset();
	if (bRestoreGameplayInput)
	{
		NotifyGameplayInputRestore();
	}
}

void UVTLoadingSubsystem::NotifyGameplayInputRestore()
{
	UGameInstance* GI = GetGameInstance();
	if (!GI)
	{
		return;
	}
	if (AVTPlayerController* PC = Cast<AVTPlayerController>(GI->GetFirstLocalPlayerController()))
	{
		if (IsValid(PC) && PC->GetWorld() && !PC->GetWorld()->bIsTearingDown)
		{
			PC->RestoreGameplayInputMode();
		}
	}
}

void UVTLoadingSubsystem::SetupMoviePlayerScreen(const FText& StatusText)
{
#if !WITH_EDITOR
	if (IsMoviePlayerEnabled() && GetMoviePlayer())
	{
		FLoadingScreenAttributes LoadingScreen;
		LoadingScreen.bAutoCompleteWhenLoadingCompletes = true;
		LoadingScreen.bMoviesAreSkippable = false;
		LoadingScreen.MinimumLoadingScreenDisplayTime = 0.f;
		LoadingScreen.WidgetLoadingScreen = SNew(SVTLoadingScreen)
			.bForMoviePlayer(true)
			.InitialTitle(FText::FromString(TEXT("Vending Tower")))
			.InitialStatus(StatusText)
			.InitialTip(ActiveTip.IsEmpty() ? PickRandomTip() : ActiveTip);
		GetMoviePlayer()->SetupLoadingScreen(LoadingScreen);
	}
#endif
}

void UVTLoadingSubsystem::CancelActiveLoad()
{
	if (ActiveLoadHandle.IsValid())
	{
		ActiveLoadHandle->CancelHandle();
		ActiveLoadHandle.Reset();
	}
}

void UVTLoadingSubsystem::BeginTravel(const FText& StatusText, const FString& TargetMapHint, TFunction<void()> TravelAction)
{
	if (!ShouldUseLoadingUI())
	{
		if (TravelAction)
		{
			TravelAction();
		}
		return;
	}

	CancelActiveLoad();
	PendingTravelAction = MoveTemp(TravelAction);
	PendingMapHint = TargetMapHint;
	ActiveStatus = StatusText.IsEmpty() ? DefaultStatusForMap(TargetMapHint) : StatusText;
	ActiveTip = PickRandomTip();
	bShowCard = true;
	bAwaitingMapLoad = true;
	bQuickMatchStartMode = false;
	DisplayedProgress = 0.0f;
	TargetProgress = 0.06f;
	StateElapsed = 0.f;
	SettleFramesRemaining = 4;

	EnsureOverlayAttached();
	if (OverlayWidget.IsValid())
	{
		OverlayWidget->SetTip(ActiveTip);
		OverlayWidget->UpdateVisuals(CurrentAlpha, DisplayedProgress, ActiveStatus, true, AnimTime);
	}
	State = ELoadState::FadingInToTravel;
}

void UVTLoadingSubsystem::CancelTravel()
{
	CancelActiveLoad();
	PendingTravelAction = nullptr;
	bAwaitingMapLoad = false;
	bQuickMatchStartMode = false;
	CurrentAlpha = 0.f;
	StateElapsed = 0.f;
	State = ELoadState::Idle;
	RemoveOverlay(false);
}

void UVTLoadingSubsystem::BeginMatchStartTransition(const FText& StatusText)
{
	if (!ShouldUseLoadingUI())
	{
		return;
	}

	// 이미 맵 로딩 화면이 덮고 있다면 그 로딩을 그대로 이어간다
	if (State == ELoadState::Loading || State == ELoadState::FadingInToTravel)
	{
		ActiveStatus = StatusText;
		return;
	}

	CancelActiveLoad();
	PendingTravelAction = nullptr;
	ActiveStatus = StatusText.IsEmpty() ? LOCTEXT("MatchStart", "매치 준비 중...") : StatusText;
	ActiveTip = PickRandomTip();
	bShowCard = true;
	bAwaitingMapLoad = false;
	bQuickMatchStartMode = true;
	DisplayedProgress = 0.f;
	TargetProgress = 0.15f;
	StateElapsed = 0.f;
	SettleFramesRemaining = 3;

	EnsureOverlayAttached();
	if (OverlayWidget.IsValid())
	{
		OverlayWidget->SetTip(ActiveTip);
		OverlayWidget->UpdateVisuals(CurrentAlpha, DisplayedProgress, ActiveStatus, true, AnimTime);
	}
	State = ELoadState::FadingInToMatchStart;
}

void UVTLoadingSubsystem::TriggerCameraCutFade(float TotalDuration)
{
	if (!ShouldUseLoadingUI())
	{
		return;
	}
	// 전체 로딩 카드가 떠 있는 중이면 덮어쓰지 않는다
	if (State == ELoadState::FadingInToTravel || State == ELoadState::FadingInToMatchStart || State == ELoadState::Loading || State == ELoadState::HoldingFull)
	{
		return;
	}

	CameraCutDuration = FMath::Clamp(TotalDuration, 0.16f, 0.8f);
	bShowCard = false;
	StateElapsed = 0.f;
	CurrentAlpha = 0.88f;
	State = ELoadState::CameraCut;

	EnsureOverlayAttached();
	if (OverlayWidget.IsValid())
	{
		OverlayWidget->UpdateVisuals(CurrentAlpha, DisplayedProgress, FText::GetEmpty(), false, AnimTime);
	}
}

void UVTLoadingSubsystem::HandlePreLoadMap(const FString& MapName)
{
	if (!ShouldUseLoadingUI() || MapName.IsEmpty())
	{
		return;
	}

	PendingMapHint = MapName;
	if (ActiveStatus.IsEmpty() || State == ELoadState::Idle || State == ELoadState::FadingOut || State == ELoadState::CameraCut)
	{
		ActiveStatus = DefaultStatusForMap(MapName);
		ActiveTip = PickRandomTip();
	}

	bShowCard = true;
	bAwaitingMapLoad = true;
	bQuickMatchStartMode = false;
	CurrentAlpha = 1.f;
	DisplayedProgress = FMath::Min(DisplayedProgress, 0.15f);
	TargetProgress = 0.15f;
	StateElapsed = 0.f;
	State = ELoadState::Loading;

	EnsureOverlayAttached();
	if (OverlayWidget.IsValid())
	{
		OverlayWidget->SetTip(ActiveTip);
		OverlayWidget->UpdateVisuals(CurrentAlpha, DisplayedProgress, ActiveStatus, true, AnimTime);
	}
	SetupMoviePlayerScreen(ActiveStatus);
}

void UVTLoadingSubsystem::HandlePostLoadMap(UWorld* LoadedWorld)
{
	if (!ShouldUseLoadingUI() || !LoadedWorld)
	{
		return;
	}
	if (GetGameInstance() && LoadedWorld->GetGameInstance() != GetGameInstance())
	{
		return;
	}

	bPendingBootLoad = false;
	bAwaitingMapLoad = false;
	AttachedViewport.Reset(); // 새 맵 이후 뷰포트에 확실히 재부착
	BeginLoadForWorld(LoadedWorld, LoadedWorld->GetMapName());
}

void UVTLoadingSubsystem::BeginLoadForWorld(UWorld* TargetWorld, const FString& MapNameOverride)
{
	CancelActiveLoad();

	const FString MapName = MapNameOverride.IsEmpty()
		? (TargetWorld ? TargetWorld->GetMapName() : PendingMapHint)
		: MapNameOverride;

	// 폰트 선초기화 (UI 깜빡임 방지)
	VTWidgetUtils::GetNanumSquareFont();

	const TArray<FSoftObjectPath> Manifest = GetManifestForMap(MapName);
	if (Manifest.Num() > 0)
	{
		ActiveLoadHandle = StreamableManager.RequestAsyncLoad(
			Manifest,
			FStreamableDelegate(),
			FStreamableManager::AsyncLoadHighPriority);
	}

	bExpectCartoonFilter = TargetWorld && (TargetWorld->WorldType == EWorldType::Game || TargetWorld->WorldType == EWorldType::PIE);
	if (ActiveStatus.IsEmpty())
	{
		ActiveStatus = DefaultStatusForMap(MapName);
	}
	if (ActiveTip.IsEmpty())
	{
		ActiveTip = PickRandomTip();
	}

	bShowCard = true;
	CurrentAlpha = 1.f;
	DisplayedProgress = FMath::Min(DisplayedProgress, 0.2f);
	TargetProgress = 0.2f;
	StateElapsed = 0.f;
	SettleFramesRemaining = bQuickMatchStartMode ? 3 : 5;
	State = ELoadState::Loading;

	EnsureOverlayAttached();
	if (OverlayWidget.IsValid())
	{
		OverlayWidget->SetTip(ActiveTip);
		OverlayWidget->UpdateVisuals(CurrentAlpha, DisplayedProgress, ActiveStatus, true, AnimTime);
	}
}

void UVTLoadingSubsystem::UpdateLoadProgress(float DeltaTime)
{
	// ① 에셋 비동기 로드 진행률 (0.00 ~ 0.72)
	float AssetFrac = 1.f;
	if (ActiveLoadHandle.IsValid())
	{
		AssetFrac = ActiveLoadHandle->HasLoadCompleted() ? 1.f : ActiveLoadHandle->GetProgress();
	}

	// ② 카툰 필터 활성화 확인 (0.72 ~ 0.84)
	bool bFilterReady = !bExpectCartoonFilter;
	if (bExpectCartoonFilter)
	{
		if (UWorld* World = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr)
		{
			if (const UVTCartoonSubsystem* Cartoon = World->GetSubsystem<UVTCartoonSubsystem>())
			{
				bFilterReady = Cartoon->IsCartoonFilterActive();
			}
			else
			{
				bFilterReady = true;
			}
		}
	}

	// ③ 셰이더 컴파일 확인 (0.84 ~ 0.94, 에디터에서만 & 타임아웃 보호)
	bool bShadersReady = true;
#if WITH_EDITOR
	if (GShaderCompilingManager && GShaderCompilingManager->IsCompiling() && StateElapsed < MaxShaderWaitSeconds)
	{
		bShadersReady = false;
	}
#endif

	// ④ 렌더 프레임 안정화 (0.94 ~ 1.00)
	bool bFramesReady = false;
	if (AssetFrac >= 1.f && bFilterReady && bShadersReady)
	{
		if (SettleFramesRemaining > 0)
		{
			--SettleFramesRemaining;
		}
		bFramesReady = (SettleFramesRemaining <= 0);
	}

	const bool bTimedOut = StateElapsed >= MaxLoadingSafetySeconds;

	if (bTimedOut)
	{
		TargetProgress = 1.f;
		ActiveStatus = LOCTEXT("Ready", "준비 완료!");
	}
	else if (AssetFrac < 1.f)
	{
		TargetProgress = 0.08f + 0.64f * AssetFrac;
		ActiveStatus = bQuickMatchStartMode
			? LOCTEXT("PreparingMatch", "매치 리소스 확인 중...")
			: LOCTEXT("LoadingAssets", "UI · 에셋 불러오는 중...");
	}
	else if (!bFilterReady)
	{
		TargetProgress = 0.78f;
		ActiveStatus = LOCTEXT("ApplyingFilter", "카툰 필터 적용 중...");
	}
	else if (!bShadersReady)
	{
		TargetProgress = 0.88f;
		ActiveStatus = LOCTEXT("CompilingShaders", "그래픽 셰이더 준비 중...");
	}
	else if (!bFramesReady)
	{
		TargetProgress = 0.96f;
		ActiveStatus = LOCTEXT("FinalizingFrame", "화면 준비 중...");
	}
	else
	{
		TargetProgress = 1.f;
		ActiveStatus = DisplayedProgress >= 0.995f
			? LOCTEXT("Ready", "준비 완료!")
			: LOCTEXT("FinalizingFrame", "화면 준비 중...");
	}

	// 진행 바가 뚝뚝 끊기거나 1프레임 만에 사라지지 않도록 부드럽게 보간
	const float CatchUpSpeed = bQuickMatchStartMode ? 2.4f : 1.85f;
	DisplayedProgress = FMath::Min(1.f, FMath::FInterpConstantTo(DisplayedProgress, TargetProgress, DeltaTime, CatchUpSpeed));

	if ((bFramesReady || bTimedOut) && DisplayedProgress >= 0.995f)
	{
		DisplayedProgress = 1.f;
		ActiveStatus = LOCTEXT("Ready", "준비 완료!");
		StateElapsed = 0.f;
		State = ELoadState::HoldingFull;
	}
}

bool UVTLoadingSubsystem::HandleTick(float DeltaTime)
{
	const float ClampedDt = FMath::Clamp(DeltaTime, 0.f, 0.1f);
	AnimTime += ClampedDt;

	// 콜드 부팅 / PIE 시작 시 뷰포트가 준비된 첫 틱에 즉시 프리로드 시작
	if (bPendingBootLoad && GetGameInstance() && GetGameInstance()->GetGameViewportClient())
	{
		if (UWorld* World = GetGameInstance()->GetWorld())
		{
			bPendingBootLoad = false;
			BeginLoadForWorld(World, World->GetMapName());
		}
	}

	if (State == ELoadState::Idle)
	{
		return true;
	}

	EnsureOverlayAttached();
	StateElapsed += ClampedDt;

	switch (State)
	{
	case ELoadState::FadingInToTravel:
	{
		const float AlphaT = EaseInOutQuad(StateElapsed / FadeInDuration);
		CurrentAlpha = AlphaT;
		DisplayedProgress = FMath::Lerp(0.f, 0.08f, AlphaT);
		if (StateElapsed >= FadeInDuration)
		{
			CurrentAlpha = 1.f;
			StateElapsed = 0.f;
			State = ELoadState::Loading;
			if (OverlayWidget.IsValid())
			{
				OverlayWidget->UpdateVisuals(CurrentAlpha, DisplayedProgress, ActiveStatus, true, AnimTime);
			}
			SetupMoviePlayerScreen(ActiveStatus);
			if (PendingTravelAction)
			{
				TFunction<void()> Action = MoveTemp(PendingTravelAction);
				PendingTravelAction = nullptr;
				Action();
			}
			return true;
		}
		break;
	}
	case ELoadState::FadingInToMatchStart:
	{
		CurrentAlpha = EaseInOutQuad(StateElapsed / MatchFadeInDuration);
		DisplayedProgress = FMath::Lerp(0.f, 0.25f, CurrentAlpha);
		if (StateElapsed >= MatchFadeInDuration)
		{
			CurrentAlpha = 1.f;
			StateElapsed = 0.f;
			if (UWorld* World = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr)
			{
				BeginLoadForWorld(World, World->GetMapName());
			}
			else
			{
				State = ELoadState::HoldingFull;
			}
		}
		break;
	}
	case ELoadState::Loading:
	{
		CurrentAlpha = 1.f;
		if (bAwaitingMapLoad && StateElapsed >= MaxLoadingSafetySeconds)
		{
			bAwaitingMapLoad = false;
		}
		if (!bAwaitingMapLoad)
		{
			UpdateLoadProgress(ClampedDt);
		}
		else
		{
			// 맵 전환 대기 중엔 부드럽게 최대 18% 까지만
			DisplayedProgress = FMath::FInterpTo(DisplayedProgress, 0.18f, ClampedDt, 1.5f);
		}
		break;
	}
	case ELoadState::HoldingFull:
	{
		CurrentAlpha = 1.f;
		DisplayedProgress = 1.f;
		const float HoldTime = bQuickMatchStartMode ? MatchHoldFullDuration : HoldFullDuration;
		if (StateElapsed >= HoldTime)
		{
			StateElapsed = 0.f;
			State = ELoadState::FadingOut;
			NotifyGameplayInputRestore();
		}
		break;
	}
	case ELoadState::FadingOut:
	{
		const float FadeTime = bQuickMatchStartMode ? MatchFadeOutDuration : FadeOutDuration;
		CurrentAlpha = 1.f - EaseOutCubic(StateElapsed / FadeTime);
		if (StateElapsed >= FadeTime)
		{
			CurrentAlpha = 0.f;
			bQuickMatchStartMode = false;
			State = ELoadState::Idle;
			RemoveOverlay(true);
			return true;
		}
		break;
	}
	case ELoadState::CameraCut:
	{
		CurrentAlpha = 0.88f * (1.f - EaseOutCubic(StateElapsed / CameraCutDuration));
		if (StateElapsed >= CameraCutDuration)
		{
			CurrentAlpha = 0.f;
			State = ELoadState::Idle;
			RemoveOverlay(true);
			return true;
		}
		break;
	}
	default:
		break;
	}

	if (OverlayWidget.IsValid())
	{
		OverlayWidget->UpdateVisuals(CurrentAlpha, DisplayedProgress, ActiveStatus, bShowCard, AnimTime);
	}
	return true;
}

#undef LOCTEXT_NAMESPACE
