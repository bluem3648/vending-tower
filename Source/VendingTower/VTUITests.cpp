#if WITH_DEV_AUTOMATION_TESTS

#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/EditableTextBox.h"
#include "Components/ScrollBox.h"
#include "Components/TextBlock.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Engine/World.h"
#include "Items/VTTower.h"
#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"
#include "Misc/ScopeExit.h"
#include "VTCreateRoomWidget.h"
#include "VTFindRoomWidget.h"
#include "VTGameMode.h"
#include "VTGameState.h"
#include "VTHUDWidget.h"
#include "VTLoadingScreen.h"
#include "VTLoadingSubsystem.h"
#include "VTMainMenuWidget.h"
#include "VTPauseMenuWidget.h"
#include "VTPlayerController.h"
#include "VTPlayerState.h"
#include "VTResultWidget.h"
#include "VTRoomWidget.h"
#include "VTSessionSubsystem.h"
#include "VTWidgetUtils.h"

namespace
{
	UWorld* CreateUITestWorld(const TCHAR* URLOptions = TEXT(""))
	{
		UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
		if (!World)
		{
			return nullptr;
		}
		GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
		World->InitializeActorsForPlay(FURL(nullptr, URLOptions, TRAVEL_Absolute));
		return World;
	}

	bool CheckAllTextBlocksUseFont(FAutomationTestBase& Test, UUserWidget* Widget, const UFont* ExpectedFont, const TCHAR* Label)
	{
		if (!Test.TestNotNull(Label, Widget) || !Test.TestNotNull(TEXT("WidgetTree"), Widget->WidgetTree.Get()))
		{
			return false;
		}
		int32 TextCount = 0;
		bool bAllMatch = true;
		Widget->WidgetTree->ForEachWidget([&](UWidget* W)
		{
			if (const UTextBlock* TB = Cast<UTextBlock>(W))
			{
				++TextCount;
				if (TB->GetFont().FontObject != ExpectedFont)
				{
					Test.AddError(FString::Printf(TEXT("%s: TextBlock '%s' does not use NanumSquare font"), Label, *TB->GetName()));
					bAllMatch = false;
				}
			}
		});
		Test.TestTrue(FString::Printf(TEXT("%s has text blocks"), Label), TextCount > 0);
		return bAllMatch;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVTNanumSquareFontTest, "VendingTower.UI.NanumSquareFontLoaded",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVTNanumSquareFontTest::RunTest(const FString& Parameters)
{
	UFont* Font = VTWidgetUtils::GetNanumSquareFont();
	if (!TestNotNull(TEXT("NanumSquare runtime UFont"), Font))
	{
		return false;
	}
	TestEqual(TEXT("Font cache type is Runtime"), Font->FontCacheType, EFontCacheType::Runtime);

	const TArray<FName> ExpectedFaces = { TEXT("Light"), TEXT("Regular"), TEXT("Bold"), TEXT("ExtraBold") };
	for (const FName Face : ExpectedFaces)
	{
		const bool bFound = Font->GetInternalCompositeFont().DefaultTypeface.Fonts.ContainsByPredicate(
			[Face](const FTypefaceEntry& Entry) { return Entry.Name == Face; });
		TestTrue(FString::Printf(TEXT("Typeface %s exists"), *Face.ToString()), bFound);

		const FSlateFontInfo Info = VTWidgetUtils::MakeFont(20, Face);
		TestEqual(FString::Printf(TEXT("MakeFont(%s) FontObject"), *Face.ToString()), Info.FontObject.Get(), static_cast<const UObject*>(Font));
		TestEqual(FString::Printf(TEXT("MakeFont(%s) TypefaceFontName"), *Face.ToString()), Info.TypefaceFontName, Face);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVTWidgetLayoutsTest, "VendingTower.UI.WidgetLayoutsConstruct",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVTWidgetLayoutsTest::RunTest(const FString& Parameters)
{
	UWorld* World = CreateUITestWorld();
	if (!TestNotNull(TEXT("Test world"), World))
	{
		return false;
	}
	ON_SCOPE_EXIT
	{
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
	};

	const UFont* Nanum = VTWidgetUtils::GetNanumSquareFont();
	if (!TestNotNull(TEXT("NanumSquare font"), Nanum))
	{
		return false;
	}

	auto MakeWidget = [World](UClass* Class) -> UUserWidget*
	{
		return CreateWidget<UUserWidget>(World, Class);
	};

	UVTMainMenuWidget* MainMenu = Cast<UVTMainMenuWidget>(MakeWidget(UVTMainMenuWidget::StaticClass()));
	UVTCreateRoomWidget* CreateRoom = Cast<UVTCreateRoomWidget>(MakeWidget(UVTCreateRoomWidget::StaticClass()));
	UVTFindRoomWidget* FindRoom = Cast<UVTFindRoomWidget>(MakeWidget(UVTFindRoomWidget::StaticClass()));
	UVTRoomWidget* Room = Cast<UVTRoomWidget>(MakeWidget(UVTRoomWidget::StaticClass()));
	UVTHUDWidget* HUD = Cast<UVTHUDWidget>(MakeWidget(UVTHUDWidget::StaticClass()));
	UVTResultWidget* Result = Cast<UVTResultWidget>(MakeWidget(UVTResultWidget::StaticClass()));
	UVTPauseMenuWidget* Pause = Cast<UVTPauseMenuWidget>(MakeWidget(UVTPauseMenuWidget::StaticClass()));

	CheckAllTextBlocksUseFont(*this, MainMenu, Nanum, TEXT("MainMenu"));
	CheckAllTextBlocksUseFont(*this, CreateRoom, Nanum, TEXT("CreateRoom"));
	CheckAllTextBlocksUseFont(*this, FindRoom, Nanum, TEXT("FindRoom"));
	CheckAllTextBlocksUseFont(*this, Room, Nanum, TEXT("Room"));
	CheckAllTextBlocksUseFont(*this, HUD, Nanum, TEXT("HUD"));
	CheckAllTextBlocksUseFont(*this, Result, Nanum, TEXT("Result"));
	CheckAllTextBlocksUseFont(*this, Pause, Nanum, TEXT("Pause"));

	// 주요 컨트롤 존재 및 메인 메뉴에서 인라인 MatchList 제거 확인
	TestNotNull(TEXT("Pause impact shake setting"), Pause->WidgetTree->FindWidget(TEXT("ImpactShakeButton")));
	TestNotNull(TEXT("MainMenu CreateButton"), MainMenu->WidgetTree->FindWidget(TEXT("CreateButton")));
	TestNotNull(TEXT("MainMenu FindButton"), MainMenu->WidgetTree->FindWidget(TEXT("FindButton")));
	TestNull(TEXT("MainMenu no inline MatchList"), MainMenu->WidgetTree->FindWidget(TEXT("MatchList")));
	TestNull(TEXT("MainMenu no inline JoinButton"), MainMenu->WidgetTree->FindWidget(TEXT("JoinButton")));

	const UEditableTextBox* RoomInput = Cast<UEditableTextBox>(CreateRoom->WidgetTree->FindWidget(TEXT("RoomNameInput")));
	if (TestNotNull(TEXT("CreateRoom RoomNameInput"), RoomInput))
	{
		TestEqual(TEXT("RoomNameInput uses NanumSquare"), RoomInput->WidgetStyle.TextStyle.Font.FontObject.Get(), static_cast<const UObject*>(Nanum));
	}
	TestNotNull(TEXT("CreateRoom ConfirmButton"), CreateRoom->WidgetTree->FindWidget(TEXT("CreateConfirmButton")));
	TestNotNull(TEXT("FindRoom ScrollBox"), FindRoom->WidgetTree->FindWidget(TEXT("RoomListScroll")));
	TestNotNull(TEXT("FindRoom JoinButton"), FindRoom->WidgetTree->FindWidget(TEXT("FindJoinButton")));
	TestNotNull(TEXT("Room PrimaryButton"), Room->WidgetTree->FindWidget(TEXT("RoomPrimaryButton")));
	TestNotNull(TEXT("Room LeaveButton"), Room->WidgetTree->FindWidget(TEXT("RoomLeaveButton")));
	TestNotNull(TEXT("HUD TopHPBar"), HUD->WidgetTree->FindWidget(TEXT("TopHPBar")));
	TestNotNull(TEXT("Result ReturnButton"), Result->WidgetTree->FindWidget(TEXT("ResultReturnButton")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVTFindRoomPopulateTest, "VendingTower.UI.FindRoomPopulatesEntries",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVTFindRoomPopulateTest::RunTest(const FString& Parameters)
{
	UWorld* World = CreateUITestWorld();
	if (!TestNotNull(TEXT("Test world"), World))
	{
		return false;
	}
	ON_SCOPE_EXIT
	{
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
	};

	UVTFindRoomWidget* FindRoom = CreateWidget<UVTFindRoomWidget>(World, UVTFindRoomWidget::StaticClass());
	if (!TestNotNull(TEXT("FindRoom"), FindRoom))
	{
		return false;
	}

	TArray<FVTMatchInfo> Matches;
	FVTMatchInfo OpenRoom;
	OpenRoom.Index = 0;
	OpenRoom.RoomName = TEXT("신나는 자판기 대결");
	OpenRoom.HostName = TEXT("PlayerOne");
	OpenRoom.CurrentPlayers = 1;
	OpenRoom.MaxPlayers = 2;
	OpenRoom.PingMs = 28;
	OpenRoom.bQuickMatch = true;
	Matches.Add(OpenRoom);

	FVTMatchInfo FullRoom;
	FullRoom.Index = 1;
	FullRoom.RoomName = TEXT("가득 찬 방");
	FullRoom.HostName = TEXT("PlayerTwo");
	FullRoom.CurrentPlayers = 2;
	FullRoom.MaxPlayers = 2;
	FullRoom.PingMs = 95;
	Matches.Add(FullRoom);

	FindRoom->PopulateRooms(Matches);
	const UScrollBox* Scroll = Cast<UScrollBox>(FindRoom->WidgetTree->FindWidget(TEXT("RoomListScroll")));
	if (!TestNotNull(TEXT("RoomListScroll"), Scroll))
	{
		return false;
	}
	TestEqual(TEXT("Populated two room rows"), Scroll->GetChildrenCount(), 2);

	const UButton* JoinBtn = Cast<UButton>(FindRoom->WidgetTree->FindWidget(TEXT("FindJoinButton")));
	TestTrue(TEXT("JoinButton enabled when open room exists"), JoinBtn && JoinBtn->GetIsEnabled());

	// 방 목록이 비면 참가 버튼 비활성화
	FindRoom->PopulateRooms(TArray<FVTMatchInfo>());
	TestEqual(TEXT("Empty room list clears rows"), Scroll->GetChildrenCount(), 0);
	TestFalse(TEXT("JoinButton disabled when empty"), JoinBtn && JoinBtn->GetIsEnabled());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVTReturnToRoomFlowTest, "VendingTower.Flow.ReturnToRoomAfterMatch",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVTReturnToRoomFlowTest::RunTest(const FString& Parameters)
{
	UWorld* World = CreateUITestWorld();
	if (!TestNotNull(TEXT("Test world"), World))
	{
		return false;
	}
	ON_SCOPE_EXIT
	{
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
	};

	AVTGameMode* GM = World->SpawnActor<AVTGameMode>();
	AVTGameState* GS = World->SpawnActor<AVTGameState>();
	if (!TestNotNull(TEXT("GameMode"), GM) || !TestNotNull(TEXT("GameState"), GS))
	{
		return false;
	}
	GM->GameState = GS;
	World->SetGameState(GS);

	TestEqual(TEXT("Starts in WaitingForPlayers room"), GM->GetCurrentPhase(), EVTMatchPhase::WaitingForPlayers);

	// SkipPhase 로 대기실 → 탐색 → 쌓기 → 싸움 → 결과 → 방 복귀 흐름 검증
	GM->SkipPhase();
	TestEqual(TEXT("Entered Explore"), GM->GetCurrentPhase(), EVTMatchPhase::Explore);
	GM->SkipPhase();
	TestEqual(TEXT("Entered Stack"), GM->GetCurrentPhase(), EVTMatchPhase::Stack);
	GM->SkipPhase();
	TestEqual(TEXT("Entered Fight"), GM->GetCurrentPhase(), EVTMatchPhase::Fight);
	GM->SkipPhase();
	TestEqual(TEXT("Entered Result"), GM->GetCurrentPhase(), EVTMatchPhase::Result);

	// 결과 단계에서 남아 있던 탑 액터 스폰 후 복귀 시 제거되는지 확인
	AVTTower* StrayTower = World->SpawnActor<AVTTower>();
	TestNotNull(TEXT("Spawned stray tower"), StrayTower);

	GM->SkipPhase();
	TestEqual(TEXT("Returned to WaitingForPlayers room after Result"), GM->GetCurrentPhase(), EVTMatchPhase::WaitingForPlayers);
	TestNull(TEXT("Winner cleared on return to room"), GS->WinnerPlayerState.Get());
	TestFalse(TEXT("Collapse flag cleared on return to room"), GS->bWonByCollapse);
	TestTrue(TEXT("Stray tower destroyed on return to room"), !IsValid(StrayTower) || StrayTower->IsActorBeingDestroyed());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVTTowerCollapseEndsMatchTest, "VendingTower.Flow.TowerCollapseEndsMatch",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVTTowerCollapseEndsMatchTest::RunTest(const FString& Parameters)
{
	UWorld* World = CreateUITestWorld();
	if (!TestNotNull(TEXT("Test world"), World))
	{
		return false;
	}
	ON_SCOPE_EXIT
	{
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
	};

	AVTGameMode* GM = World->SpawnActor<AVTGameMode>();
	AVTGameState* GS = World->SpawnActor<AVTGameState>();
	if (!TestNotNull(TEXT("GameMode"), GM) || !TestNotNull(TEXT("GameState"), GS))
	{
		return false;
	}
	GM->PlayerStateClass = AVTPlayerState::StaticClass();
	GM->GameState = GS;
	World->SetGameState(GS);

	AVTPlayerController* P1 = World->SpawnActor<AVTPlayerController>();
	AVTPlayerController* P2 = World->SpawnActor<AVTPlayerController>();
	if (!TestNotNull(TEXT("P1 controller"), P1) || !TestNotNull(TEXT("P2 controller"), P2))
	{
		return false;
	}
	AVTPlayerState* P1PS = World->SpawnActor<AVTPlayerState>();
	AVTPlayerState* P2PS = World->SpawnActor<AVTPlayerState>();
	if (!TestNotNull(TEXT("P1 PlayerState"), P1PS) || !TestNotNull(TEXT("P2 PlayerState"), P2PS))
	{
		return false;
	}
	P1->PlayerState = P1PS;
	P1PS->SetOwner(P1);
	P2->PlayerState = P2PS;
	P2PS->SetOwner(P2);
	GS->PlayerArray.AddUnique(P1PS);
	GS->PlayerArray.AddUnique(P2PS);

	// Waiting -> Explore -> Stack
	GM->SkipPhase();
	GM->SkipPhase();
	TestEqual(TEXT("Entered Stack"), GM->GetCurrentPhase(), EVTMatchPhase::Stack);

	AVTTower* P1Tower = Cast<AVTTower>(P1PS->Tower);
	AVTTower* P2Tower = Cast<AVTTower>(P2PS->Tower);
	if (!TestNotNull(TEXT("P1 tower spawned"), P1Tower) || !TestNotNull(TEXT("P2 tower spawned"), P2Tower))
	{
		return false;
	}

	// P1 leaves its tower empty; P2 stacks 2 snacks. Breaking P2's top item must keep Fight running,
	// and breaking P2's final item must immediately award victory to P1.
	P2Tower->AddItem(EVTItemKind::Snack, 0.f, 200.f);
	P2Tower->AddItem(EVTItemKind::Snack, 0.f, 220.f);
	TestEqual(TEXT("P2 has 2 items"), P2Tower->GetItemCount(), 2);

	GM->SkipPhase();
	TestEqual(TEXT("Entered Fight even when P1 has empty tower"), GM->GetCurrentPhase(), EVTMatchPhase::Fight);
	TestNull(TEXT("No winner at Fight start"), GS->WinnerPlayerState.Get());

	P2Tower->ApplyDamageToTop(100.f, P1);
	TestEqual(TEXT("P2 has 1 item left"), P2Tower->GetItemCount(), 1);
	TestEqual(TEXT("Fight continues while tower still stands"), GM->GetCurrentPhase(), EVTMatchPhase::Fight);
	TestNull(TEXT("No winner before full collapse"), GS->WinnerPlayerState.Get());

	P2Tower->ApplyDamageToTop(100.f, P1);
	TestEqual(TEXT("P2 tower collapsed to 0 items"), P2Tower->GetItemCount(), 0);
	TestEqual(TEXT("P2 height dropped to 0"), P2PS->TowerHeight, 0.f);
	TestEqual(TEXT("Collapse immediately enters Result"), GM->GetCurrentPhase(), EVTMatchPhase::Result);
	TestEqual(TEXT("P1 wins when P2 tower collapses first"), GS->WinnerPlayerState.Get(), static_cast<APlayerState*>(P1PS));
	TestTrue(TEXT("Collapse win flag set"), GS->bWonByCollapse);

	GM->SkipPhase();
	TestEqual(TEXT("Returned to WaitingForPlayers"), GM->GetCurrentPhase(), EVTMatchPhase::WaitingForPlayers);
	TestNull(TEXT("Winner cleared"), GS->WinnerPlayerState.Get());
	TestFalse(TEXT("Collapse flag cleared"), GS->bWonByCollapse);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVTLoadingManifestTest, "VendingTower.UI.LoadingManifestAndWidget",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVTLoadingManifestTest::RunTest(const FString& Parameters)
{
	const TArray<FSoftObjectPath> MenuAssets = UVTLoadingSubsystem::GetManifestForMap(TEXT("L_MainMenu"));
	const TArray<FSoftObjectPath> ArenaAssets = UVTLoadingSubsystem::GetManifestForMap(TEXT("L_Arena"));
	TestTrue(TEXT("Menu manifest populated"), MenuAssets.Num() >= 10);
	TestTrue(TEXT("Arena manifest includes menu + gameplay assets"), ArenaAssets.Num() > MenuAssets.Num() + 40);

	// 모든 프리로드 경로의 패키지가 실제로 존재하는지 검증
	for (const FSoftObjectPath& Path : ArenaAssets)
	{
		const FString PkgName = Path.GetLongPackageName();
		TestTrue(FString::Printf(TEXT("Preload package exists: %s"), *PkgName), FPackageName::DoesPackageExist(PkgName));
	}

	// Slate 로딩 위젯 생성 + 진행률(0→100%) / 페이드 투명도 갱신 검증 (일반 + MoviePlayer 스레드 안전 모드)
	for (const bool bMovieMode : { false, true })
	{
		TSharedRef<SVTLoadingScreen> Screen = SNew(SVTLoadingScreen)
			.bForMoviePlayer(bMovieMode)
			.InitialTitle(FText::FromString(TEXT("Vending Tower")))
			.InitialStatus(FText::FromString(TEXT("불러오는 중...")));

		Screen->UpdateVisuals(0.4f, 0.25f, FText::FromString(TEXT("UI · 에셋 불러오는 중...")), true, 0.5f);
		TestTrue(TEXT("Opacity updated"), FMath::IsNearlyEqual(Screen->GetDisplayedOpacity(), 0.4f));
		TestTrue(TEXT("Progress updated"), FMath::IsNearlyEqual(Screen->GetDisplayedProgress(), 0.25f));

		Screen->UpdateVisuals(1.0f, 1.0f, FText::FromString(TEXT("준비 완료!")), true, 1.0f);
		TestTrue(TEXT("Progress reaches 100%"), FMath::IsNearlyEqual(Screen->GetDisplayedProgress(), 1.0f));
	}
	return true;
}

#endif
