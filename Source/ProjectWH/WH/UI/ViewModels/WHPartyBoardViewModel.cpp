#include "WHPartyBoardViewModel.h"
#include "WHPartyMemberViewModel.h"
#include "Engine/GameInstance.h"
#include "GameFramework/PlayerController.h"
#include "WH/Core/Message/WHMessageTags.h"
#include "WH/Core/Session/WHSessionSubsystem.h"
#include "WH/Core/SaveGame/WHRunSaveGame.h"
#include "WH/Core/SaveGame/WHRunSaveSubsystem.h"
#include "WH/UI/Core/WHUISettings.h"
#include "WH/UI/Core/WHUIManagerSubsystem.h"
#include "Engine/LocalPlayer.h"

#define LOCTEXT_NAMESPACE "WHParty"

// --- 세션 줄 ---

void UWHPartySessionEntryViewModel::SetSession(int32 InIndex, const FWHLobbySessionEntryStruct& Entry)
{
	SessionIndex = InIndex;
	UE_MVVM_SET_PROPERTY_VALUE(Name, FText::FromString(Entry.RoomName));
	UE_MVVM_SET_PROPERTY_VALUE(CountText, FText::Format(LOCTEXT("PlayerCount", "{0}명 / {1}명"), Entry.CurrentPlayers, Entry.MaxPlayers));
	UE_MVVM_SET_PROPERTY_VALUE(bClickable, true);
}

void UWHPartySessionEntryViewModel::SetEmpty()
{
	SessionIndex = INDEX_NONE;
	UE_MVVM_SET_PROPERTY_VALUE(Name, LOCTEXT("EmptySession", "빈 세션"));
	UE_MVVM_SET_PROPERTY_VALUE(CountText, FText::GetEmpty());
	UE_MVVM_SET_PROPERTY_VALUE(bClickable, false);
	SetSelected(false);
}

void UWHPartySessionEntryViewModel::SetSelected(bool bSelected)
{
	UE_MVVM_SET_PROPERTY_VALUE(SelectedVisibility, bSelected ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
}

void UWHPartySessionEntryViewModel::Click()
{
	if (SessionIndex != INDEX_NONE)
	{
		OnClicked.ExecuteIfBound(SessionIndex);
	}
}

// --- 파티 보드 ---

void UWHPartyBoardViewModel::Bind(APlayerController* InController)
{
	Super::Bind(InController);
	if (InController)
	{
		BoardOpenedListener = UGameplayMessageSubsystem::Get(InController).RegisterListener(
			WHMessageTags::Party_BoardOpened, this, &ThisClass::HandleBoardOpened);
	}
}

void UWHPartyBoardViewModel::Unbind()
{
	BoardOpenedListener.Unregister();
	Super::Unbind();
}

UWHSessionSubsystem* UWHPartyBoardViewModel::GetSessions() const
{
	const APlayerController* PC = GetController();
	const UGameInstance* GI = PC ? PC->GetGameInstance() : nullptr;
	return GI ? GI->GetSubsystem<UWHSessionSubsystem>() : nullptr;
}

void UWHPartyBoardViewModel::BindSessionEvents(bool bBind)
{
	UWHSessionSubsystem* Subsystem = GetSessions();
	if (!Subsystem)
	{
		return;
	}
	if (bBind)
	{
		Subsystem->OnFindSessionsComplete.AddUniqueDynamic(this, &ThisClass::HandleFindSessionsComplete);
		Subsystem->OnCreateSessionComplete.AddUniqueDynamic(this, &ThisClass::HandleCreateSessionComplete);
		Subsystem->OnJoinFailed.AddUniqueDynamic(this, &ThisClass::HandleJoinFailed);
	}
	else
	{
		Subsystem->OnFindSessionsComplete.RemoveAll(this);
		Subsystem->OnCreateSessionComplete.RemoveAll(this);
		Subsystem->OnJoinFailed.RemoveAll(this);
	}
}

void UWHPartyBoardViewModel::HandleBoardOpened(FGameplayTag Channel, const FWHPartyBoardOpenedMessageStruct& Message)
{
	if (bVisible)
	{
		return;
	}

	// 솔로 출시용 임시 잠금: 방 목록 대신 바로 솔로 등반 확인창 (이어 하기/포기도 그 창이 맡는다)
	if (GetDefault<UWHUISettings>()->bSoloOnly)
	{
		const APlayerController* PC = GetController();
		if (UWHUIManagerSubsystem* UIManager = PC ? ULocalPlayer::GetSubsystem<UWHUIManagerSubsystem>(PC->GetLocalPlayer()) : nullptr)
		{
			UIManager->ShowRunStartPrompt();
		}
		return;
	}

	// 열 때마다 처음 상태에서 시작한다
	Sessions.Reset();
	SelectedIndex = INDEX_NONE;
	bJoining = false;
	SetUseCustomSeed(false);
	UE_MVVM_SET_PROPERTY_VALUE(bCanCreate, true);
	SetStatus(FText::GetEmpty());

	BindSessionEvents(true);
	RebuildSessionEntries();
	ShowSelected();
	RefreshSuspendedRun();
	SetVisible(true);
	Refresh();
}

void UWHPartyBoardViewModel::Close()
{
	BindSessionEvents(false);
	Super::Close();
}

void UWHPartyBoardViewModel::Refresh()
{
	if (UWHSessionSubsystem* Subsystem = GetSessions())
	{
		SetStatus(LOCTEXT("Searching", "공략조를 찾는 중..."));
		Subsystem->FindSessions();
	}
}

void UWHPartyBoardViewModel::HandleFindSessionsComplete(bool bWasSuccessful, const TArray<FWHLobbySessionEntryStruct>& Results)
{
	// 고른 방이 목록에 남아 있으면 선택 유지
	const FString SelectedId = Sessions.IsValidIndex(SelectedIndex)
		? Sessions[SelectedIndex].SessionResult.OnlineResult.GetSessionIdStr()
		: FString();

	Sessions = Results;
	SelectedIndex = SelectedId.IsEmpty() ? INDEX_NONE : Sessions.IndexOfByPredicate([&SelectedId](const FWHLobbySessionEntryStruct& Entry)
	{
		return Entry.SessionResult.OnlineResult.GetSessionIdStr() == SelectedId;
	});

	SetStatus(bWasSuccessful ? FText::GetEmpty() : LOCTEXT("SearchFailed", "목록을 불러오지 못했습니다."));
	RebuildSessionEntries();
	ShowSelected();
}

void UWHPartyBoardViewModel::RebuildSessionEntries()
{
	const int32 RowCount = FMath::Max(Sessions.Num(), GetDefault<UWHUISettings>()->PartyBoardMinSessionRows);
	const bool bCountChanged = SessionEntries.Num() != RowCount;
	while (SessionEntries.Num() < RowCount)
	{
		UWHPartySessionEntryViewModel* Entry = NewObject<UWHPartySessionEntryViewModel>(this);
		Entry->OnClicked.BindUObject(this, &ThisClass::HandleEntryClicked);
		SessionEntries.Add(Entry);
	}
	SessionEntries.SetNum(RowCount);

	for (int32 Index = 0; Index < SessionEntries.Num(); ++Index)
	{
		if (Sessions.IsValidIndex(Index))
		{
			SessionEntries[Index]->SetSession(Index, Sessions[Index]);
			SessionEntries[Index]->SetSelected(Index == SelectedIndex);
		}
		else
		{
			SessionEntries[Index]->SetEmpty();
		}
	}

	// 줄 수가 바뀔 때만 패널이 칸 위젯을 다시 만든다 (줄 내용은 각 줄 뷰모델이 알린다)
	if (bCountChanged)
	{
		UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(SessionEntries);
	}
}

void UWHPartyBoardViewModel::HandleEntryClicked(int32 Index)
{
	SelectedIndex = (Index == SelectedIndex) ? INDEX_NONE : Index;
	for (int32 i = 0; i < SessionEntries.Num(); ++i)
	{
		SessionEntries[i]->SetSelected(i == SelectedIndex && Sessions.IsValidIndex(i));
	}
	ShowSelected();
}

void UWHPartyBoardViewModel::ShowSelected()
{
	if (!Sessions.IsValidIndex(SelectedIndex))
	{
		UE_MVVM_SET_PROPERTY_VALUE(DetailIndex, 0);
		return;
	}

	const FWHLobbySessionEntryStruct& Session = Sessions[SelectedIndex];
	UE_MVVM_SET_PROPERTY_VALUE(DetailIndex, 1);
	UE_MVVM_SET_PROPERTY_VALUE(bSelectedCustomSeed, Session.bCustomSeed);
	UE_MVVM_SET_PROPERTY_VALUE(bCanJoin, !bJoining && Session.CurrentPlayers < Session.MaxPlayers);

	// 영웅은 세션 광고에 없어서 이름만 (영웅 이름 칸은 비움)
	TArray<TObjectPtr<UWHPartyMemberViewModel>> Members;
	for (int32 SlotIndex = 0; SlotIndex < Session.MaxPlayers; ++SlotIndex)
	{
		UWHPartyMemberViewModel* Member = SelectedMembers.IsValidIndex(SlotIndex) ? SelectedMembers[SlotIndex].Get() : NewObject<UWHPartyMemberViewModel>(this);
		if (Session.MemberNames.IsValidIndex(SlotIndex))
		{
			Member->SetMember(Session.MemberNames[SlotIndex], SlotIndex == 0, false, FText::GetEmpty());
		}
		else
		{
			Member->SetEmpty();
		}
		Members.Add(Member);
	}
	if (Members.Num() != SelectedMembers.Num())
	{
		SelectedMembers = MoveTemp(Members);
		UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(SelectedMembers);
	}
}

void UWHPartyBoardViewModel::SetUseCustomSeed(bool bInUseCustomSeed)
{
	UE_MVVM_SET_PROPERTY_VALUE(bUseCustomSeed, bInUseCustomSeed);
}

void UWHPartyBoardViewModel::Create(int32 InPlayerCountIndex, FText InSeedText)
{
	UWHSessionSubsystem* Subsystem = GetSessions();
	if (!Subsystem || !bCanCreate)
	{
		return;
	}

	FWHCreateSessionSettingsStruct Settings;
	Settings.PlayerCount = FMath::Clamp(InPlayerCountIndex + 1, 1, 3);
	Settings.bUseCustomSeed = bUseCustomSeed;
	if (Settings.bUseCustomSeed)
	{
		const FString SeedString = InSeedText.ToString().TrimStartAndEnd();
		const int64 Seed = SeedString.IsNumeric() ? FCString::Atoi64(*SeedString) : -1;
		if (Seed < 0 || Seed > MAX_int32)
		{
			SetStatus(LOCTEXT("InvalidSeed", "시드는 0 이상의 숫자로 입력해 주세요."));
			return;
		}
		Settings.CustomSeed = static_cast<int32>(Seed);
	}

	SetStatus(LOCTEXT("Creating", "파티를 만드는 중..."));
	UE_MVVM_SET_PROPERTY_VALUE(bCanCreate, false);
	Subsystem->CreateSession(Settings);
}

void UWHPartyBoardViewModel::Join()
{
	UWHSessionSubsystem* Subsystem = GetSessions();
	if (!Subsystem || !bCanJoin || !Sessions.IsValidIndex(SelectedIndex))
	{
		return;
	}

	SetStatus(LOCTEXT("Joining", "참가하는 중..."));
	bJoining = true;
	UE_MVVM_SET_PROPERTY_VALUE(bCanJoin, false);
	Subsystem->JoinSession(Sessions[SelectedIndex].SessionResult);
}

void UWHPartyBoardViewModel::HandleCreateSessionComplete(bool bWasSuccessful)
{
	// 성공하면 곧 L_Lobby로 이동하면서 이 창도 닫힌다
	if (!bWasSuccessful)
	{
		UE_MVVM_SET_PROPERTY_VALUE(bCanCreate, true);
		SetStatus(LOCTEXT("CreateFailed", "파티를 만들지 못했습니다."));
	}
}

void UWHPartyBoardViewModel::HandleJoinFailed(const FText& FailureReason)
{
	bJoining = false;
	ShowSelected();
	SetStatus(FailureReason);
}

void UWHPartyBoardViewModel::SetStatus(const FText& Text)
{
	UE_MVVM_SET_PROPERTY_VALUE(StatusText, Text);
}

void UWHPartyBoardViewModel::RefreshSuspendedRun()
{
	const APlayerController* PC = GetController();
	UWHRunSaveSubsystem* RunSave = PC ? PC->GetGameInstance()->GetSubsystem<UWHRunSaveSubsystem>() : nullptr;
	const UWHRunSaveGame* SaveGame = RunSave ? RunSave->LoadSuspendedRun() : nullptr;
	if (!SaveGame)
	{
		UE_MVVM_SET_PROPERTY_VALUE(SuspendedRunVisibility, ESlateVisibility::Collapsed);
		return;
	}

	const FText Text = SaveGame->Checkpoint == EWHRunCheckpointType::Bonfire
		? FText::Format(LOCTEXT("SuspendedAtBonfire", "{0}층 화톳불에서 멈춘 등반이 있습니다."), SaveGame->Floor)
		: FText::Format(LOCTEXT("SuspendedAtFloorStart", "{0}층 입구에서 멈춘 등반이 있습니다."), SaveGame->Floor);
	UE_MVVM_SET_PROPERTY_VALUE(SuspendedRunText, Text);
	UE_MVVM_SET_PROPERTY_VALUE(SuspendedRunVisibility, ESlateVisibility::Visible);
}

void UWHPartyBoardViewModel::ResumeRun()
{
	const APlayerController* PC = GetController();
	UWHRunSaveSubsystem* RunSave = PC ? PC->GetGameInstance()->GetSubsystem<UWHRunSaveSubsystem>() : nullptr;
	if (RunSave && RunSave->ResumeSuspendedRun())
	{
		Close();
		return;
	}
	// 저장이 그새 못 쓰게 됐으면(버전 불일치 등 — 불러오며 지워진다) 평소 보드로
	RefreshSuspendedRun();
}

void UWHPartyBoardViewModel::AbandonRun()
{
	const APlayerController* PC = GetController();
	if (UWHRunSaveSubsystem* RunSave = PC ? PC->GetGameInstance()->GetSubsystem<UWHRunSaveSubsystem>() : nullptr)
	{
		RunSave->AbandonSuspendedRun();
	}
	RefreshSuspendedRun();
}

#undef LOCTEXT_NAMESPACE
