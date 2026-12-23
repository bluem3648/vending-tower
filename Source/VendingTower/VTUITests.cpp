#if WITH_DEV_AUTOMATION_TESTS

#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/EditableTextBox.h"
#include "Components/ScrollBox.h"
#include "Components/TextBlock.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Engine/World.h"
#include "Combat/VTVendingCharacter.h"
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
	TestNotNull(TEXT("MainMenu CreditsButton"), MainMenu->WidgetTree->FindWidget(TEXT("CreditsButton")));
	TestNotNull(TEXT("Settings language button"), Pause->WidgetTree->FindWidget(TEXT("LanguageButton")));
	TestNotNull(TEXT("MainMenu FindButton"), MainMenu->WidgetTree->FindWidget(TEXT("FindButton")));
	TestNull(TEXT("MainMenu no inline MatchList"), MainMenu->WidgetTree->FindWidget(TEXT("MatchList")));
	TestNull(TEXT("MainMenu no inline JoinButton"), MainMenu->WidgetTree->FindWidget(TEXT("JoinButton")));

	const UEditableTextBox* RoomInput = Cast<UEditableTextBox>(CreateRoom->WidgetTree->FindWidget(TEXT("RoomNameInput")));
	if (TestNotNull(TEXT("CreateRoom RoomNameInput"), RoomInput))
	{
		TestEqual(TEXT("RoomNameInput uses NanumSquare"), RoomInput->WidgetStyle.TextStyle.Font.FontObject.Get(), static_cast<const UObject*>(Nanum));
	}
	for (const TCHAR* Name : { TEXT("PracticeButton"), TEXT("OneBotButton"), TEXT("TwoBotsButton"), TEXT("EasyButton"), TEXT("MediumButton"), TEXT("HardButton"),
		TEXT("PrevMapButton"), TEXT("NextMapButton"), TEXT("MapPicture") })
	{
		TestNotNull(Name, CreateRoom->WidgetTree->FindWidget(Name));
	}
	// 고를 수 있는 맵은 모두 실제로 있어야 한다
	for (const FVTArenaInfo& Arena : UVTSessionSubsystem::GetArenas())
	{
		TestTrue(*FString::Printf(TEXT("Map exists: %s"), *Arena.Map), FPackageName::DoesPackageExist(Arena.Map));
		TestTrue(*FString::Printf(TEXT("Map picture exists: %s"), *Arena.Picture), FPackageName::DoesPackageExist(TEXT("/Game/VendingTower/UI/") + Arena.Picture));
	}
	const UVTSessionSubsystem* MapRules = GetDefault<UVTSessionSubsystem>();
	TestEqual(TEXT("Map 0 follows the config"), MapRules->GetArenaPath(0), MapRules->ArenaMap);
	TestTrue(TEXT("Map 1 is the wide one"), MapRules->GetArenaPath(1).EndsWith(TEXT("L_Arena_Wide")));
	TestEqual(TEXT("An unknown map falls back"), MapRules->GetArenaPath(99), MapRules->ArenaMap);
	TestNotNull(TEXT("CreateRoom ConfirmButton"), CreateRoom->WidgetTree->FindWidget(TEXT("CreateConfirmButton")));
	TestNotNull(TEXT("FindRoom ScrollBox"), FindRoom->WidgetTree->FindWidget(TEXT("RoomListScroll")));
	TestNotNull(TEXT("FindRoom JoinButton"), FindRoom->WidgetTree->FindWidget(TEXT("FindJoinButton")));
	TestNotNull(TEXT("Room PrimaryButton"), Room->WidgetTree->FindWidget(TEXT("RoomPrimaryButton")));
	TestNotNull(TEXT("Room fight time button"), Room->WidgetTree->FindWidget(TEXT("RoomTime2_Up")));
	TestNotNull(TEXT("Room LeaveButton"), Room->WidgetTree->FindWidget(TEXT("RoomLeaveButton")));
	TestNotNull(TEXT("HUD TopHPBar"), HUD->WidgetTree->FindWidget(TEXT("TopHPBar")));
	// 싸움 UI: 왼쪽 아래 HP 명판 + 스킬 칸 (SHIFT, Q, E), 맞았을 때 화면 테두리
	TestNotNull(TEXT("HUD FighterPanel"), HUD->WidgetTree->FindWidget(TEXT("FighterPanel")));
	TestNotNull(TEXT("HUD fighter HPBar"), HUD->WidgetTree->FindWidget(TEXT("HPBar")));
	TestNotNull(TEXT("HUD fighter HPLagBar"), HUD->WidgetTree->FindWidget(TEXT("HPLagBar")));
	TestNotNull(TEXT("HUD dash slot"), HUD->WidgetTree->FindWidget(TEXT("Skill0Slot")));
	TestNotNull(TEXT("HUD throw slot"), HUD->WidgetTree->FindWidget(TEXT("Skill1Slot")));
	TestNotNull(TEXT("HUD hook slot"), HUD->WidgetTree->FindWidget(TEXT("Skill2Slot")));
	TestNotNull(TEXT("HUD hit vignette"), HUD->WidgetTree->FindWidget(TEXT("HitVignette")));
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
	OpenRoom.ArenaIndex = 1;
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
	const UBorder* MapChip = Cast<UBorder>(FindRoom->WidgetTree->FindWidget(TEXT("RoomMap_0")));
	const UTextBlock* MapChipText = MapChip ? Cast<UTextBlock>(MapChip->GetContent()) : nullptr;
	TestTrue(TEXT("The row shows its map"), MapChipText && MapChipText->GetText().EqualTo(UVTSessionSubsystem::GetArenaName(1)));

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

	// 방장은 대기실에서 단계 시간을 바꿀 수 있다. 바꾸지 않으면 20초 / 10초 / 180초
	AVTPlayerController* HostPC = World->SpawnActor<AVTPlayerController>();
	AVTPlayerController* GuestPC = World->SpawnActor<AVTPlayerController>();
	AVTPlayerState* HostState = World->SpawnActor<AVTPlayerState>();
	AVTPlayerState* GuestState = World->SpawnActor<AVTPlayerState>();
	HostState->SetHost(true);
	HostPC->PlayerState = HostState;
	GuestPC->PlayerState = GuestState;
	GM->RequestStepRoomTime(GuestPC, 0, 1);
	TestEqual(TEXT("Only the host can change the times"), GM->ExploreDuration, 20.f);
	TestEqual(TEXT("Default stack time"), GM->StackDuration, 10.f);
	TestEqual(TEXT("Default fight time"), GM->FightDuration, 180.f);
	GM->RequestStepRoomTime(HostPC, 0, 1);
	GM->RequestStepRoomTime(HostPC, 1, -1);
	GM->RequestStepRoomTime(HostPC, 2, 1);
	GM->RequestStepRoomTime(HostPC, 7, 1);
	TestEqual(TEXT("Explore time went up"), GM->ExploreDuration, 25.f);
	TestEqual(TEXT("Stack time went down"), GM->StackDuration, 5.f);
	TestEqual(TEXT("Fight time went up"), GM->FightDuration, 210.f);
	TestEqual(TEXT("Everyone sees the new fight time"), GS->GetRoomTime(2), 210.f);
	TestEqual(TEXT("The shortest time stays"), AVTGameState::StepRoomTime(1, 5.f, -1), 5.f);
	TestEqual(TEXT("The longest time stays"), AVTGameState::StepRoomTime(2, 600.f, 1), 600.f);
	TestEqual(TEXT("Quick match 8 seconds snaps up"), AVTGameState::StepRoomTime(1, 8.f, 1), 10.f);
	TestEqual(TEXT("Quick match 8 seconds snaps down"), AVTGameState::StepRoomTime(1, 8.f, -1), 5.f);

	HostPC->PlayerState = nullptr;   // 아래 흐름은 플레이어 없이 본다
	GuestPC->Destroy();

	// SkipPhase 로 대기실 → 탐색 → 쌓기 → 싸움 → 결과 → 방 복귀 흐름 검증
	GM->SkipPhase();
	TestEqual(TEXT("Entered Explore"), GM->GetCurrentPhase(), EVTMatchPhase::Explore);
	TestEqual(TEXT("Explore uses the chosen time"), GS->GetRemainingTime(), 25.f, 0.5f);
	HostPC->PlayerState = HostState;
	GM->RequestStepRoomTime(HostPC, 0, 1);
	HostPC->PlayerState = nullptr;
	HostPC->Destroy();
	TestEqual(TEXT("Times are fixed once the match started"), GM->ExploreDuration, 25.f);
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVTSeriesTest, "VendingTower.Flow.BestOfThree",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVTSeriesTest::RunTest(const FString& Parameters)
{
	UWorld* World = CreateUITestWorld();
	if (!TestNotNull(TEXT("Test world"), World)) return false;
	ON_SCOPE_EXIT
	{
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
	};
	AVTGameMode* GM = World->SpawnActor<AVTGameMode>();
	AVTGameState* GS = World->SpawnActor<AVTGameState>();
	GM->GameState = GS;
	World->SetGameState(GS);
	TArray<AVTPlayerController*> PCs;
	TArray<AVTPlayerState*> Players;
	for (int32 Index = 0; Index < 2; ++Index)
	{
		PCs.Add(World->SpawnActor<AVTPlayerController>());
		Players.Add(World->SpawnActor<AVTPlayerState>());
		PCs[Index]->PlayerState = Players[Index];
		Players[Index]->SetOwner(PCs[Index]);
		Players[Index]->SetPlayerId(Index + 1);
		GS->PlayerArray.AddUnique(Players[Index]);
	}
	Players[0]->SetHost(true);

	// 싸움이 시간으로 끝나면 탑이 높은 사람이 이긴다. 아무도 안 쌓아서 바로 끝나지 않게 결과 단계만 직접 부른다
	const auto PlayRound = [&](float HeightA, float HeightB)
	{
		TestEqual(TEXT("A round starts with exploring"), GM->GetCurrentPhase(), EVTMatchPhase::Explore);
		Players[0]->SetTowerHeight(HeightA);
		Players[1]->SetTowerHeight(HeightB);
		GM->EnterResult(nullptr);
	};

	GM->RequestStepRoomTime(PCs[1], AVTGameState::RoomRoundsOption, 1);
	TestFalse(TEXT("Only the host picks the rounds"), GS->IsSeries());
	GM->SkipPhase();
	PlayRound(200.f, 100.f);
	TestTrue(TEXT("One match by default"), GS->bSeriesOver);
	GM->SkipPhase();
	TestEqual(TEXT("Back in the room after one match"), GM->GetCurrentPhase(), EVTMatchPhase::WaitingForPlayers);

	GM->RequestStepRoomTime(PCs[0], AVTGameState::RoomRoundsOption, 1);
	TestTrue(TEXT("Best of three is on"), GS->IsSeries());
	GM->SkipPhase();
	TestEqual(TEXT("Old wins are gone"), Players[0]->RoundWins, 0);
	PlayRound(200.f, 100.f);
	TestFalse(TEXT("One win is not enough"), GS->bSeriesOver);
	GM->RequestReturnToRoom(PCs[1]);
	TestEqual(TEXT("A guest cannot skip the result"), GM->GetCurrentPhase(), EVTMatchPhase::Result);
	GM->RequestReturnToRoom(PCs[0]);
	TestEqual(TEXT("Second round"), GS->RoundNumber, 2);
	TestEqual(TEXT("Heights start again"), Players[0]->TowerHeight, 0.f);
	PlayRound(100.f, 100.f);
	TestFalse(TEXT("A draw goes on"), GS->bSeriesOver);
	GM->SkipPhase();
	PlayRound(100.f, 200.f);
	TestFalse(TEXT("One each"), GS->bSeriesOver);
	GM->SkipPhase();
	PlayRound(100.f, 200.f);
	TestTrue(TEXT("Two wins end it"), GS->bSeriesOver);
	TestTrue(TEXT("The right champion"), GS->SeriesWinner == Players[1]);
	GM->SkipPhase();
	TestEqual(TEXT("Back in the room"), GM->GetCurrentPhase(), EVTMatchPhase::WaitingForPlayers);
	TestEqual(TEXT("Wins cleared"), Players[1]->RoundWins, 0);

	// 비기기만 해도 다섯 판이면 끝난다
	GM->SkipPhase();
	for (int32 Round = 1; Round <= AVTGameMode::MaxRounds; ++Round)
	{
		PlayRound(100.f, 100.f);
		TestEqual(TEXT("Draws end after five rounds"), GS->bSeriesOver, Round == AVTGameMode::MaxRounds);
		GM->SkipPhase();
	}
	TestNull(TEXT("Nobody won"), GS->SeriesWinner.Get());

	// 한 명이 결과 화면에서 나가면 남은 사람이 우승하고 다음 판은 없다
	GM->SkipPhase();
	PlayRound(100.f, 200.f);
	TestFalse(TEXT("Still going"), GS->bSeriesOver);
	GM->UpdateSeries(PCs[1]);
	TestTrue(TEXT("Over when the opponent leaves"), GS->bSeriesOver);
	TestTrue(TEXT("The one who stayed wins"), GS->SeriesWinner == Players[0]);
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

	// P1 stacks one snack, P2 two. Breaking P2's top item must keep Fight running,
	// and breaking P2's final item must immediately award victory to P1.
	P1Tower->AddItem(EVTItemKind::Snack, 0.f, 200.f);
	P2Tower->AddItem(EVTItemKind::Snack, 0.f, 200.f);
	P2Tower->AddItem(EVTItemKind::Snack, 0.f, 220.f);
	TestEqual(TEXT("P2 has 2 items"), P2Tower->GetItemCount(), 2);

	GM->SkipPhase();
	TestEqual(TEXT("Entered Fight"), GM->GetCurrentPhase(), EVTMatchPhase::Fight);
	TestNull(TEXT("No winner at Fight start"), GS->WinnerPlayerState.Get());

	P2Tower->ApplyDamageToTop(100.f, P1);
	TestEqual(TEXT("P2 has 1 item left"), P2Tower->GetItemCount(), 1);
	TestEqual(TEXT("Fight continues while tower still stands"), GM->GetCurrentPhase(), EVTMatchPhase::Fight);
	TestNull(TEXT("No winner before full collapse"), GS->WinnerPlayerState.Get());
	TestTrue(TEXT("Tower spots stay secret during the fight"), GS->FinalTowers.IsEmpty());

	P2Tower->ApplyDamageToTop(100.f, P1);
	TestEqual(TEXT("P2 tower collapsed to 0 items"), P2Tower->GetItemCount(), 0);
	TestEqual(TEXT("P2 height dropped to 0"), P2PS->TowerHeight, 0.f);
	TestEqual(TEXT("Collapse immediately enters Result"), GM->GetCurrentPhase(), EVTMatchPhase::Result);
	TestEqual(TEXT("P1 wins when P2 tower collapses first"), GS->WinnerPlayerState.Get(), static_cast<APlayerState*>(P1PS));
	TestTrue(TEXT("Collapse win flag set"), GS->bWonByCollapse);
	if (TestEqual(TEXT("Both towers are shown at the end"), GS->FinalTowers.Num(), 2))
	{
		TestEqual(TEXT("The standing tower as it is"), GS->FinalTowers[0].Height, P1PS->TowerHeight);
		TestTrue(TEXT("It still has some height"), GS->FinalTowers[0].Height > 0.f);
		TestEqual(TEXT("The collapsed tower as it is"), GS->FinalTowers[1].Height, 0.f);
		TestEqual(TEXT("Winner first"), GS->FinalTowers[0].Rank, 1);
		TestEqual(TEXT("Loser second"), GS->FinalTowers[1].Rank, 2);
		TestTrue(TEXT("Where it stood"), GS->FinalTowers[1].Location.Equals(P2Tower->GetActorLocation(), 1.0));
	}

	GM->SkipPhase();
	TestEqual(TEXT("Returned to WaitingForPlayers"), GM->GetCurrentPhase(), EVTMatchPhase::WaitingForPlayers);
	TestNull(TEXT("Winner cleared"), GS->WinnerPlayerState.Get());
	TestFalse(TEXT("Collapse flag cleared"), GS->bWonByCollapse);
	TestTrue(TEXT("Shown towers cleared"), GS->FinalTowers.IsEmpty());

	// a player with nothing stacked has no tower to break: out as soon as the fight starts
	GM->SkipPhase();
	GM->SkipPhase();
	Cast<AVTTower>(P2PS->Tower)->AddItem(EVTItemKind::Snack, 0.f, 200.f);
	GM->SkipPhase();
	TestEqual(TEXT("An empty tower ends a duel at once"), GM->GetCurrentPhase(), EVTMatchPhase::Result);
	TestEqual(TEXT("The one who stacked wins"), GS->WinnerPlayerState.Get(), static_cast<APlayerState*>(P2PS));
	TestTrue(TEXT("P1 is marked as having stacked nothing"), P1PS->bStackedNothing);
	GM->SkipPhase();
	TestFalse(TEXT("The mark is cleared in the room"), P1PS->bStackedNothing);

	GM->SkipPhase();
	GM->SkipPhase();
	GM->SkipPhase();
	TestEqual(TEXT("Two empty towers end it too"), GM->GetCurrentPhase(), EVTMatchPhase::Result);
	TestNull(TEXT("as a draw"), GS->WinnerPlayerState.Get());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVTThreeWayLastStandingTest, "VendingTower.Flow.ThreeWayLastStanding",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVTThreeWayLastStandingTest::RunTest(const FString& Parameters)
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

	AVTPlayerState* States[3] = {};
	AVTPlayerController* Controllers[3] = {};
	for (int32 i = 0; i < 3; ++i)
	{
		AVTPlayerController* PC = World->SpawnActor<AVTPlayerController>();
		AVTPlayerState* PS = World->SpawnActor<AVTPlayerState>();
		if (!TestNotNull(TEXT("Controller"), PC) || !TestNotNull(TEXT("PlayerState"), PS))
		{
			return false;
		}
		PC->PlayerState = PS;
		PS->SetOwner(PC);
		PS->SetPlayerId(i + 1);   // 결과 기록은 PlayerId 로 찾는다
		GS->PlayerArray.AddUnique(PS);
		States[i] = PS;
		Controllers[i] = PC;
	}

	GM->SkipPhase();
	GM->SkipPhase();
	AVTTower* Towers[3] = {};
	for (int32 i = 0; i < 3; ++i)
	{
		Towers[i] = Cast<AVTTower>(States[i]->Tower);
		if (!TestNotNull(TEXT("Tower spawned"), Towers[i]))
		{
			return false;
		}
		Towers[i]->AddItem(EVTItemKind::Snack, 0.f, 200.f);
	}
	GM->SkipPhase();
	TestEqual(TEXT("Entered Fight"), GM->GetCurrentPhase(), EVTMatchPhase::Fight);

	// first collapse only knocks P2 out: P1 and P3 keep fighting
	Towers[1]->ApplyDamageToTop(100.f, Controllers[2]);
	TestEqual(TEXT("P2 tower collapsed"), Towers[1]->GetItemCount(), 0);
	TestEqual(TEXT("Fight continues with two left"), GM->GetCurrentPhase(), EVTMatchPhase::Fight);
	TestNull(TEXT("No winner yet"), GS->WinnerPlayerState.Get());

	// P2 watches the rest of the fight as an unseen explorer that cannot fight
	const AVTVendingCharacter* Watcher = Cast<AVTVendingCharacter>(Controllers[1]->GetPawn());
	if (TestNotNull(TEXT("Knocked-out player keeps a pawn"), Watcher))
	{
		TestTrue(TEXT("Knocked-out player becomes an explorer"), Watcher->IsExplorer());
		TestTrue(TEXT("and spectates"), Watcher->IsSpectating());
		TestTrue(TEXT("unseen by others"), Watcher->bOnlyRelevantToOwner);
		TestNotNull(TEXT("can still move around"), Watcher->GetFightController());
		TestTrue(TEXT("can use moves like dash and hook"), Watcher->CanUseSkill());
		TestFalse(TEXT("but cannot emote or fight"), Watcher->CanEmote());
	}
	const AVTVendingCharacter* StillFighting = Cast<AVTVendingCharacter>(Controllers[0]->GetPawn());
	TestTrue(TEXT("Players still standing keep fighting"), StillFighting && !StillFighting->IsExplorer());

	// second collapse leaves P3 as the last one standing
	Towers[0]->ApplyDamageToTop(100.f, Controllers[2]);
	TestEqual(TEXT("Result after second collapse"), GM->GetCurrentPhase(), EVTMatchPhase::Result);
	TestEqual(TEXT("Last one standing wins"), GS->WinnerPlayerState.Get(), static_cast<APlayerState*>(States[2]));
	TestTrue(TEXT("Won by collapse"), GS->bWonByCollapse);

	// places: the survivor first, then whoever fell later
	auto RankOf = [GS](const AVTPlayerState* PS)
	{
		const FVTTowerRecord* Record = GS->FinalTowers.FindByPredicate([PS](const FVTTowerRecord& R) { return R.PlayerId == PS->GetPlayerId(); });
		return Record ? Record->Rank : -1;
	};
	TestEqual(TEXT("Survivor is 1st"), RankOf(States[2]), 1);
	TestEqual(TEXT("Second to fall is 2nd"), RankOf(States[0]), 2);
	TestEqual(TEXT("First to fall is 3rd"), RankOf(States[1]), 3);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVTThreeWayTimeUpRanksTest, "VendingTower.Flow.ThreeWayTimeUpRanks",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVTThreeWayTimeUpRanksTest::RunTest(const FString& Parameters)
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

	AVTPlayerState* States[3] = {};
	AVTPlayerController* Controllers[3] = {};
	for (int32 i = 0; i < 3; ++i)
	{
		AVTPlayerController* PC = World->SpawnActor<AVTPlayerController>();
		AVTPlayerState* PS = World->SpawnActor<AVTPlayerState>();
		if (!TestNotNull(TEXT("Controller"), PC) || !TestNotNull(TEXT("PlayerState"), PS))
		{
			return false;
		}
		PC->PlayerState = PS;
		PS->SetOwner(PC);
		PS->SetPlayerId(i + 1);
		GS->PlayerArray.AddUnique(PS);
		States[i] = PS;
		Controllers[i] = PC;
	}

	GM->SkipPhase();
	GM->SkipPhase();
	AVTTower* Towers[3] = {};
	for (int32 i = 0; i < 3; ++i)
	{
		Towers[i] = Cast<AVTTower>(States[i]->Tower);
		if (!TestNotNull(TEXT("Tower spawned"), Towers[i]))
		{
			return false;
		}
		Towers[i]->AddItem(EVTItemKind::Snack, 0.f, 200.f);
	}
	Towers[2]->AddItem(EVTItemKind::Snack, 0.f, 200.f);   // P3 is the tallest
	GM->SkipPhase();
	TestEqual(TEXT("Entered Fight"), GM->GetCurrentPhase(), EVTMatchPhase::Fight);

	Towers[1]->ApplyDamageToTop(100.f, Controllers[2]);
	TestEqual(TEXT("P2 knocked out, fight goes on"), GM->GetCurrentPhase(), EVTMatchPhase::Fight);

	GM->SkipPhase();   // time is up with P1 and P3 still standing
	TestEqual(TEXT("Result"), GM->GetCurrentPhase(), EVTMatchPhase::Result);
	TestEqual(TEXT("Tallest survivor wins"), GS->WinnerPlayerState.Get(), static_cast<APlayerState*>(States[2]));

	auto RankOf = [GS](const AVTPlayerState* PS)
	{
		const FVTTowerRecord* Record = GS->FinalTowers.FindByPredicate([PS](const FVTTowerRecord& R) { return R.PlayerId == PS->GetPlayerId(); });
		return Record ? Record->Rank : -1;
	};
	TestEqual(TEXT("Tallest survivor 1st"), RankOf(States[2]), 1);
	TestEqual(TEXT("Shorter survivor 2nd"), RankOf(States[0]), 2);
	TestEqual(TEXT("Knocked out 3rd"), RankOf(States[1]), 3);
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
		TestTrue(TEXT("Loading overlay is HitTestInvisible so it never blocks mouse look"), Screen->GetVisibility() == EVisibility::HitTestInvisible);

		Screen->UpdateVisuals(1.0f, 1.0f, FText::FromString(TEXT("준비 완료!")), true, 1.0f);
		TestTrue(TEXT("Progress reaches 100%"), FMath::IsNearlyEqual(Screen->GetDisplayedProgress(), 1.0f));
		TestTrue(TEXT("Loading overlay stays HitTestInvisible at 100%"), Screen->GetVisibility() == EVisibility::HitTestInvisible);

		Screen->UpdateVisuals(0.0f, 1.0f, FText::FromString(TEXT("준비 완료!")), false, 1.0f);
		TestTrue(TEXT("Loading overlay collapses at 0 opacity"), Screen->GetVisibility() == EVisibility::Collapsed);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVTThreePlayerMatchAndLogoutTest, "VendingTower.Flow.ThreePlayerMatchAndLogout",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVTThreePlayerMatchAndLogoutTest::RunTest(const FString& Parameters)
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
	GM->PlayersToStart = 3;
	GS->SetRoomInfo(TEXT("3인 난투"), false, 3, 10.f, 10.f, 180.f, 8.f);

	auto MakePlayer = [World, GS](int32 PlayerId, const TCHAR* Name, bool bHost) -> AVTPlayerController*
	{
		AVTPlayerController* PC = World->SpawnActor<AVTPlayerController>();
		AVTPlayerState* PS = World->SpawnActor<AVTPlayerState>();
		if (!PC || !PS)
		{
			return nullptr;
		}
		PS->SetPlayerId(PlayerId);
		PS->SetPlayerName(Name);
		PS->SetHost(bHost);
		PS->SetReady(false);
		PS->SetOwner(PC);
		PC->PlayerState = PS;
		if (!bHost)
		{
			PC->SetReplicates(true);
			PC->SetAutonomousProxy(true);
		}
		GS->AddPlayerState(PS);
		return PC;
	};

	AVTPlayerController* PC0 = MakePlayer(1, TEXT("Host"), true);
	AVTPlayerController* PC1 = MakePlayer(2, TEXT("GuestA"), false);
	if (!TestNotNull(TEXT("PC0"), PC0) || !TestNotNull(TEXT("PC1"), PC1))
	{
		return false;
	}

	AVTPlayerState* PS0 = PC0->GetPlayerState<AVTPlayerState>();
	AVTPlayerState* PS1 = PC1->GetPlayerState<AVTPlayerState>();
	PS1->SetReady(true);
	TestFalse(TEXT("Cannot start 3-player match with 2 players"), GM->CanStartMatch());

	AVTPlayerController* PC2 = MakePlayer(3, TEXT("GuestB"), false);
	if (!TestNotNull(TEXT("PC2"), PC2))
	{
		return false;
	}
	AVTPlayerState* PS2 = PC2->GetPlayerState<AVTPlayerState>();
	TestFalse(TEXT("Cannot start when GuestB is not ready"), GM->CanStartMatch());

	PS2->SetReady(true);
	TestTrue(TEXT("Can start when all 3 players are present and challengers ready"), GM->CanStartMatch());

	// 대기실 → 탐색 → 쌓기 → 싸움 진입
	GM->SkipPhase();
	GM->SkipPhase();
	for (AVTPlayerState* PS : { PS0, PS1, PS2 })
	{
		if (AVTTower* Tower = Cast<AVTTower>(PS->Tower)) Tower->AddItem(EVTItemKind::Snack, 0.f, 200.f);
	}
	GM->SkipPhase();
	TestEqual(TEXT("In Fight phase"), GM->GetCurrentPhase(), EVTMatchPhase::Fight);

	// 1명 이탈: 2명 남았으므로 경기 유지 (엔진 수명주기와 동일하게 퇴장 직후 컨트롤러 제거)
	GM->Logout(PC2);
	PC2->Destroy();
	TestEqual(TEXT("Match continues in Fight when 2 players remain"), GM->GetCurrentPhase(), EVTMatchPhase::Fight);
	TestNull(TEXT("No winner yet with 2 remaining"), GS->WinnerPlayerState.Get());

	// 2명째 이탈: 마지막 1명(Host) 즉시 승리
	GM->Logout(PC1);
	PC1->Destroy();
	TestEqual(TEXT("Match ends in Result when 1 player remains"), GM->GetCurrentPhase(), EVTMatchPhase::Result);
	TestEqual(TEXT("Last player standing wins"), GS->WinnerPlayerState.Get(), static_cast<APlayerState*>(PS0));
	TestEqual(TEXT("Towers of players who left are shown too"), GS->FinalTowers.Num(), 3);

	// 결과 → 대기실 복귀
	GM->SkipPhase();
	TestEqual(TEXT("Returns to WaitingForPlayers after 3-player result"), GM->GetCurrentPhase(), EVTMatchPhase::WaitingForPlayers);
	TestNull(TEXT("Winner cleared after returning to room"), GS->WinnerPlayerState.Get());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVTThreePlayerRoomAndResultTest, "VendingTower.UI.ThreePlayerRoomAndResult",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVTThreePlayerRoomAndResultTest::RunTest(const FString& Parameters)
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

	UVTCreateRoomWidget* CreateRoom = CreateWidget<UVTCreateRoomWidget>(World, UVTCreateRoomWidget::StaticClass());
	UVTRoomWidget* Room = CreateWidget<UVTRoomWidget>(World, UVTRoomWidget::StaticClass());
	UVTFindRoomWidget* FindRoom = CreateWidget<UVTFindRoomWidget>(World, UVTFindRoomWidget::StaticClass());
	UVTResultWidget* Result = CreateWidget<UVTResultWidget>(World, UVTResultWidget::StaticClass());
	if (!TestNotNull(TEXT("CreateRoom"), CreateRoom)
		|| !TestNotNull(TEXT("Room"), Room)
		|| !TestNotNull(TEXT("FindRoom"), FindRoom)
		|| !TestNotNull(TEXT("Result"), Result))
	{
		return false;
	}

	TestNotNull(TEXT("CreateRoom TrioButton"), CreateRoom->WidgetTree->FindWidget(TEXT("TrioButton")));
	TestNotNull(TEXT("Room Slot3_Card"), Room->WidgetTree->FindWidget(TEXT("Slot3_Card")));
	TestNotNull(TEXT("Room RoomVsBadge23"), Room->WidgetTree->FindWidget(TEXT("RoomVsBadge23")));
	TestNotNull(TEXT("Result RankCard_2"), Result->WidgetTree->FindWidget(TEXT("RankCard_2")));

	// 3인 방 검색 결과 및 입장 버튼 활성화 확인
	TArray<FVTMatchInfo> Matches;
	FVTMatchInfo TrioRoom;
	TrioRoom.Index = 0;
	TrioRoom.RoomName = TEXT("셋이 한 판");
	TrioRoom.HostName = TEXT("PlayerOne");
	TrioRoom.CurrentPlayers = 2;
	TrioRoom.MaxPlayers = 3;
	TrioRoom.PingMs = 32;
	Matches.Add(TrioRoom);

	FindRoom->PopulateRooms(Matches);
	TestNotNull(TEXT("FindRoom RoomMode_0 chip"), FindRoom->WidgetTree->FindWidget(TEXT("RoomMode_0")));
	const UButton* JoinBtn = Cast<UButton>(FindRoom->WidgetTree->FindWidget(TEXT("FindJoinButton")));
	TestTrue(TEXT("JoinButton enabled for 2/3 trio room"), JoinBtn && JoinBtn->GetIsEnabled());

	// 3인 GameState 연결 후 대기실/결과 UI 갱신 검증
	AVTGameState* GS = World->SpawnActor<AVTGameState>();
	if (!TestNotNull(TEXT("GameState"), GS))
	{
		return false;
	}
	World->SetGameState(GS);
	GS->SetRoomInfo(TEXT("셋이 한 판"), false, 3, 10.f, 10.f, 180.f, 8.f);

	AVTPlayerState* PS1 = World->SpawnActor<AVTPlayerState>();
	AVTPlayerState* PS2 = World->SpawnActor<AVTPlayerState>();
	AVTPlayerState* PS3 = World->SpawnActor<AVTPlayerState>();
	PS1->SetPlayerId(10); PS1->SetPlayerName(TEXT("P1")); PS1->SetHost(true);  PS1->SetTowerHeight(200.f);
	PS2->SetPlayerId(20); PS2->SetPlayerName(TEXT("P2")); PS2->SetHost(false); PS2->SetTowerHeight(450.f); PS2->SetReady(true);
	PS3->SetPlayerId(30); PS3->SetPlayerName(TEXT("P3")); PS3->SetHost(false); PS3->SetTowerHeight(320.f); PS3->SetReady(true);
	GS->AddPlayerState(PS1);
	GS->AddPlayerState(PS2);
	GS->AddPlayerState(PS3);
	GS->WinnerPlayerState = PS2;

	Room->RefreshRoom();
	const UWidget* Slot3Card = Room->WidgetTree->FindWidget(TEXT("Slot3_Card"));
	const UWidget* Vs23 = Room->WidgetTree->FindWidget(TEXT("RoomVsBadge23"));
	TestEqual(TEXT("Room Slot3 visible for 3-player mode"), Slot3Card ? Slot3Card->GetVisibility() : ESlateVisibility::Collapsed, ESlateVisibility::Visible);
	TestEqual(TEXT("Room VsBadge23 visible for 3-player mode"), Vs23 ? Vs23->GetVisibility() : ESlateVisibility::Collapsed, ESlateVisibility::Visible);
	const UTextBlock* ModeBadge = Cast<UTextBlock>(Room->WidgetTree->FindWidget(TEXT("RoomModeBadge_Text")));
	if (ModeBadge)
	{
		TestTrue(TEXT("Room mode badge mentions 1 : 1 : 1"), ModeBadge->GetText().ToString().Contains(TEXT("1 : 1 : 1")));
	}

	Result->ShowResult();
	const UWidget* RankCard2 = Result->WidgetTree->FindWidget(TEXT("RankCard_2"));
	TestEqual(TEXT("Result RankCard_2 visible for 3 players"), RankCard2 ? RankCard2->GetVisibility() : ESlateVisibility::Collapsed, ESlateVisibility::Visible);
	const UTextBlock* FirstPlaceName = Cast<UTextBlock>(Result->WidgetTree->FindWidget(TEXT("RankName_0")));
	const UTextBlock* SecondPlaceName = Cast<UTextBlock>(Result->WidgetTree->FindWidget(TEXT("RankName_1")));
	const UTextBlock* ThirdPlaceName = Cast<UTextBlock>(Result->WidgetTree->FindWidget(TEXT("RankName_2")));
	if (TestNotNull(TEXT("RankName_0"), FirstPlaceName)
		&& TestNotNull(TEXT("RankName_1"), SecondPlaceName)
		&& TestNotNull(TEXT("RankName_2"), ThirdPlaceName))
	{
		TestEqual(TEXT("Rank 1 is highest tower (P2)"), FirstPlaceName->GetText().ToString(), FString(TEXT("P2")));
		TestEqual(TEXT("Rank 2 is middle tower (P3)"), SecondPlaceName->GetText().ToString(), FString(TEXT("P3")));
		TestEqual(TEXT("Rank 3 is lowest tower (P1)"), ThirdPlaceName->GetText().ToString(), FString(TEXT("P1")));
	}

	CheckAllTextBlocksUseFont(*this, CreateRoom, Nanum, TEXT("CreateRoom3P"));
	CheckAllTextBlocksUseFont(*this, Room, Nanum, TEXT("Room3P"));
	CheckAllTextBlocksUseFont(*this, FindRoom, Nanum, TEXT("FindRoom3P"));
	CheckAllTextBlocksUseFont(*this, Result, Nanum, TEXT("Result3P"));
	return true;
}

#endif
