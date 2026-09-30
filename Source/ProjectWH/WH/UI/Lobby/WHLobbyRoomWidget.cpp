#include "WHLobbyRoomWidget.h"
#include "Components/Button.h"
#include "Components/PanelWidget.h"
#include "Components/TextBlock.h"
#include "GameFramework/GameStateBase.h"
#include "TimerManager.h"
#include "WH/Core/Session/WHSessionSubsystem.h"
#include "WH/Lobby/WHLobbyPlayerController.h"
#include "WH/Lobby/WHLobbyPlayerState.h"
#include "WH/UI/Party/WHPartyMemberSlotWidget.h"

void UWHLobbyRoomWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	SetIsFocusable(true);
	OriginalReadyStyle = ReadyButton->GetStyle();
	ReadyButton->OnClicked.AddDynamic(this, &UWHLobbyRoomWidget::HandleReadyClicked);
	LeaveButton->OnClicked.AddDynamic(this, &UWHLobbyRoomWidget::HandleLeaveClicked);
}

void UWHLobbyRoomWidget::NativeConstruct()
{
	Super::NativeConstruct();
	Refresh();
	GetWorld()->GetTimerManager().SetTimer(RefreshTimerHandle, this, &UWHLobbyRoomWidget::Refresh, 0.2f, true);
}

void UWHLobbyRoomWidget::NativeDestruct()
{
	if (const UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(RefreshTimerHandle);
	}
	Super::NativeDestruct();
}

void UWHLobbyRoomWidget::Refresh()
{
	const UWorld* World = GetWorld();
	const AGameStateBase* GameState = World ? World->GetGameState() : nullptr;
	if (!GameState || !MemberCardClass)
	{
		return;
	}

	// 방장 먼저, 나머지는 입장 순서
	TArray<const AWHLobbyPlayerState*> Members;
	for (const APlayerState* PS : GameState->PlayerArray)
	{
		if (const AWHLobbyPlayerState* LobbyPS = Cast<AWHLobbyPlayerState>(PS))
		{
			Members.Add(LobbyPS);
		}
	}
	Members.StableSort([](const AWHLobbyPlayerState& A, const AWHLobbyPlayerState& B)
	{
		return A.IsHost() != B.IsHost() ? A.IsHost() : A.GetPlayerId() < B.GetPlayerId();
	});

	const UWHSessionSubsystem* Sessions = GetGameInstance()->GetSubsystem<UWHSessionSubsystem>();
	const int32 CardCount = FMath::Max(Members.Num(), Sessions ? Sessions->GetCurrentSessionMaxPlayers() : 3);
	while (CardWidgets.Num() < CardCount)
	{
		UWHPartyMemberSlotWidget* Card = CreateWidget<UWHPartyMemberSlotWidget>(this, MemberCardClass);
		MemberCards->AddChild(Card);
		CardWidgets.Add(Card);
	}
	while (CardWidgets.Num() > CardCount)
	{
		CardWidgets.Pop()->RemoveFromParent();
	}

	bool bOthersReady = true;
	for (int32 Index = 0; Index < CardWidgets.Num(); ++Index)
	{
		if (!Members.IsValidIndex(Index))
		{
			CardWidgets[Index]->SetEmpty();
			continue;
		}
		const AWHLobbyPlayerState* Member = Members[Index];
		CardWidgets[Index]->SetMember(Member->GetPlayerName(), Member->IsHost(), !Member->IsHost() && Member->IsReady());
		bOthersReady &= Member->IsReady();
	}

	const AWHLobbyPlayerState* Own = GetOwningPlayerState<AWHLobbyPlayerState>();
	if (!Own)
	{
		return;
	}
	if (Own->IsHost())
	{
		ReadyButtonText->SetText(StartText);
		ReadyButton->SetIsEnabled(bOthersReady);
		SetReadyButtonPressedLook(false);
	}
	else
	{
		ReadyButtonText->SetText(Own->IsReady() ? CancelReadyText : ReadyText);
		ReadyButton->SetIsEnabled(true);
		SetReadyButtonPressedLook(Own->IsReady());
	}
}

void UWHLobbyRoomWidget::SetReadyButtonPressedLook(bool bPressed)
{
	if (bPressedLook == bPressed)
	{
		return;
	}
	bPressedLook = bPressed;

	FButtonStyle Style = OriginalReadyStyle;
	if (bPressed)
	{
		Style.Normal = OriginalReadyStyle.Pressed;
		Style.Hovered = OriginalReadyStyle.Pressed;
		Style.NormalPadding = OriginalReadyStyle.PressedPadding;
	}
	ReadyButton->SetStyle(Style);
}

void UWHLobbyRoomWidget::HandleReadyClicked()
{
	AWHLobbyPlayerController* PC = GetOwningPlayer<AWHLobbyPlayerController>();
	const AWHLobbyPlayerState* Own = GetOwningPlayerState<AWHLobbyPlayerState>();
	if (!PC || !Own)
	{
		return;
	}

	if (Own->IsHost())
	{
		PC->RequestStartRun();
	}
	else
	{
		PC->RequestSetReady(!Own->IsReady());
	}
}

void UWHLobbyRoomWidget::HandleLeaveClicked()
{
	if (AWHLobbyPlayerController* PC = GetOwningPlayer<AWHLobbyPlayerController>())
	{
		PC->RequestLeave();
	}
}
