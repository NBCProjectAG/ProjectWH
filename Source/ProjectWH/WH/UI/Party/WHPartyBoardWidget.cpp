#include "WHPartyBoardWidget.h"
#include "WHPartyMemberSlotWidget.h"
#include "WHPartySessionEntryWidget.h"
#include "Components/Button.h"
#include "Components/CheckBox.h"
#include "Components/ComboBoxString.h"
#include "Components/EditableTextBox.h"
#include "Components/PanelWidget.h"
#include "Components/TextBlock.h"
#include "Components/WidgetSwitcher.h"
#include "GameFramework/PlayerController.h"
#include "WH/Core/Session/WHSessionSubsystem.h"

namespace
{
	UWHSessionSubsystem* GetSessions(const UUserWidget* Widget)
	{
		const UGameInstance* GI = Widget->GetGameInstance();
		return GI ? GI->GetSubsystem<UWHSessionSubsystem>() : nullptr;
	}
}

void UWHPartyBoardWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	SetIsFocusable(true);

	// 인원 드롭다운: 0번 = 싱글플레이(1인)
	PlayerCountCombo->ClearOptions();
	PlayerCountCombo->AddOption(TEXT("싱글플레이"));
	PlayerCountCombo->AddOption(TEXT("2인"));
	PlayerCountCombo->AddOption(TEXT("3인"));
	PlayerCountCombo->SetSelectedIndex(2);

	JoinSeedModeCheck->SetIsEnabled(false);

	if (RefreshButton)
	{
		RefreshButton->OnClicked.AddDynamic(this, &UWHPartyBoardWidget::Refresh);
	}
	if (CloseButton)
	{
		CloseButton->OnClicked.AddDynamic(this, &UWHPartyBoardWidget::Close);
	}
	SeedModeCheck->OnCheckStateChanged.AddDynamic(this, &UWHPartyBoardWidget::HandleSeedModeChanged);
	CreateButton->OnClicked.AddDynamic(this, &UWHPartyBoardWidget::HandleCreateClicked);
	JoinButton->OnClicked.AddDynamic(this, &UWHPartyBoardWidget::HandleJoinClicked);
}

void UWHPartyBoardWidget::NativeConstruct()
{
	Super::NativeConstruct();

	if (APlayerController* PC = GetOwningPlayer())
	{
		FInputModeUIOnly InputMode;
		InputMode.SetWidgetToFocus(TakeWidget());
		PC->SetInputMode(InputMode);
		PC->SetShowMouseCursor(true);
	}

	if (UWHSessionSubsystem* Subsystem = GetSessions(this))
	{
		Subsystem->OnFindSessionsComplete.AddUniqueDynamic(this, &UWHPartyBoardWidget::HandleFindSessionsComplete);
		Subsystem->OnCreateSessionComplete.AddUniqueDynamic(this, &UWHPartyBoardWidget::HandleCreateSessionComplete);
		Subsystem->OnJoinFailed.AddUniqueDynamic(this, &UWHPartyBoardWidget::HandleJoinFailed);
	}

	HandleSeedModeChanged(SeedModeCheck->IsChecked());
	RebuildSessionList();
	ShowSelected();
	Refresh();
}

void UWHPartyBoardWidget::NativeDestruct()
{
	if (UWHSessionSubsystem* Subsystem = GetSessions(this))
	{
		Subsystem->OnFindSessionsComplete.RemoveAll(this);
		Subsystem->OnCreateSessionComplete.RemoveAll(this);
		Subsystem->OnJoinFailed.RemoveAll(this);
	}
	Super::NativeDestruct();
}

FReply UWHPartyBoardWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	if (InKeyEvent.GetKey() == EKeys::Escape)
	{
		Close();
		return FReply::Handled();
	}
	return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
}

void UWHPartyBoardWidget::Close()
{
	if (APlayerController* PC = GetOwningPlayer())
	{
		PC->SetInputMode(FInputModeGameOnly());
		PC->SetShowMouseCursor(false);
	}
	RemoveFromParent();
}

void UWHPartyBoardWidget::Refresh()
{
	if (UWHSessionSubsystem* Subsystem = GetSessions(this))
	{
		SetStatus(NSLOCTEXT("WHParty", "Searching", "공략조를 찾는 중..."));
		Subsystem->FindSessions();
	}
}

void UWHPartyBoardWidget::HandleFindSessionsComplete(bool bWasSuccessful, const TArray<FWHLobbySessionEntryStruct>& Results)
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

	SetStatus(bWasSuccessful ? FText::GetEmpty() : NSLOCTEXT("WHParty", "SearchFailed", "목록을 불러오지 못했습니다."));
	RebuildSessionList();
	ShowSelected();
}

void UWHPartyBoardWidget::RebuildSessionList()
{
	if (!SessionEntryClass)
	{
		return;
	}

	const int32 RowCount = FMath::Max(Sessions.Num(), MinSessionRows);
	while (EntryWidgets.Num() < RowCount)
	{
		UWHPartySessionEntryWidget* Entry = CreateWidget<UWHPartySessionEntryWidget>(this, SessionEntryClass);
		Entry->OnClicked.BindUObject(this, &UWHPartyBoardWidget::HandleEntryClicked);
		SessionList->AddChild(Entry);
		EntryWidgets.Add(Entry);
	}
	while (EntryWidgets.Num() > RowCount)
	{
		EntryWidgets.Pop()->RemoveFromParent();
	}

	for (int32 Index = 0; Index < EntryWidgets.Num(); ++Index)
	{
		if (Sessions.IsValidIndex(Index))
		{
			EntryWidgets[Index]->SetSession(Index, Sessions[Index]);
			EntryWidgets[Index]->SetSelected(Index == SelectedIndex);
		}
		else
		{
			EntryWidgets[Index]->SetEmpty();
		}
	}
}

void UWHPartyBoardWidget::HandleEntryClicked(int32 Index)
{
	SelectedIndex = (Index == SelectedIndex) ? INDEX_NONE : Index;
	for (int32 i = 0; i < EntryWidgets.Num(); ++i)
	{
		EntryWidgets[i]->SetSelected(i == SelectedIndex && Sessions.IsValidIndex(i));
	}
	ShowSelected();
}

void UWHPartyBoardWidget::ShowSelected()
{
	if (!Sessions.IsValidIndex(SelectedIndex))
	{
		DetailSwitcher->SetActiveWidgetIndex(0);
		return;
	}

	const FWHLobbySessionEntryStruct& Session = Sessions[SelectedIndex];
	DetailSwitcher->SetActiveWidgetIndex(1);
	JoinSeedModeCheck->SetIsChecked(Session.bCustomSeed);
	JoinButton->SetIsEnabled(Session.CurrentPlayers < Session.MaxPlayers);

	MemberList->ClearChildren();
	if (!MemberSlotClass)
	{
		return;
	}
	for (int32 SlotIndex = 0; SlotIndex < Session.MaxPlayers; ++SlotIndex)
	{
		UWHPartyMemberSlotWidget* SlotWidget = CreateWidget<UWHPartyMemberSlotWidget>(this, MemberSlotClass);
		MemberList->AddChild(SlotWidget);
		if (Session.MemberNames.IsValidIndex(SlotIndex))
		{
			SlotWidget->SetMember(Session.MemberNames[SlotIndex], SlotIndex == 0, false);
		}
		else
		{
			SlotWidget->SetEmpty();
		}
	}
}

void UWHPartyBoardWidget::HandleSeedModeChanged(bool bIsChecked)
{
	SeedInput->SetIsEnabled(bIsChecked);
}

void UWHPartyBoardWidget::HandleCreateClicked()
{
	UWHSessionSubsystem* Subsystem = GetSessions(this);
	if (!Subsystem)
	{
		return;
	}

	FWHCreateSessionSettingsStruct Settings;
	Settings.PlayerCount = FMath::Clamp(PlayerCountCombo->GetSelectedIndex() + 1, 1, 3);
	Settings.bUseCustomSeed = SeedModeCheck->IsChecked();
	if (Settings.bUseCustomSeed)
	{
		const FString SeedString = SeedInput->GetText().ToString().TrimStartAndEnd();
		const int64 Seed = SeedString.IsNumeric() ? FCString::Atoi64(*SeedString) : -1;
		if (Seed < 0 || Seed > MAX_int32)
		{
			SetStatus(NSLOCTEXT("WHParty", "InvalidSeed", "시드는 0 이상의 숫자로 입력해 주세요."));
			return;
		}
		Settings.CustomSeed = static_cast<int32>(Seed);
	}

	SetStatus(NSLOCTEXT("WHParty", "Creating", "파티를 만드는 중..."));
	CreateButton->SetIsEnabled(false);
	Subsystem->CreateSession(Settings);
}

void UWHPartyBoardWidget::HandleJoinClicked()
{
	UWHSessionSubsystem* Subsystem = GetSessions(this);
	if (!Subsystem || !Sessions.IsValidIndex(SelectedIndex))
	{
		return;
	}

	SetStatus(NSLOCTEXT("WHParty", "Joining", "참가하는 중..."));
	JoinButton->SetIsEnabled(false);
	Subsystem->JoinSession(Sessions[SelectedIndex].SessionResult);
}

void UWHPartyBoardWidget::HandleCreateSessionComplete(bool bWasSuccessful)
{
	// 성공하면 곧 L_Lobby로 이동하면서 이 창도 사라진다
	if (!bWasSuccessful)
	{
		CreateButton->SetIsEnabled(true);
		SetStatus(NSLOCTEXT("WHParty", "CreateFailed", "파티를 만들지 못했습니다."));
	}
}

void UWHPartyBoardWidget::HandleJoinFailed(const FText& FailureReason)
{
	ShowSelected();
	SetStatus(FailureReason);
}

void UWHPartyBoardWidget::SetStatus(const FText& Text)
{
	if (StatusText)
	{
		StatusText->SetText(Text);
	}
}
