#include "WHAugmentPresenter.h"
#include "WHAugmentSelectionWidget.h"
#include "Engine/DataTable.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "WH/AbilitySystem/Component/WHAugmentTypes.h"
#include "WH/Core/Message/WHMessageTags.h"

void UWHAugmentPresenter::Initialize(UWHAugmentSelectionWidget* InView,
    APlayerController* InController, UDataTable* InTable)
{
    Shutdown();
    if (!IsValid(InView) || !IsValid(InController) || !InController->IsLocalController()) return;
    View = InView;
    Controller = InController;
    DisplayTable = InTable;
    BoundWorld = InController->GetWorld();
    InController->OnPossessedPawnChanged.AddUniqueDynamic(this, &ThisClass::HandlePawnChanged);
    if (UGameplayMessageSubsystem::HasInstance(InController))
    {
        OfferListener = UGameplayMessageSubsystem::Get(InController).RegisterListener(
            WHMessageTags::Augment_OfferReceived, this, &ThisClass::HandleOffer);
    }
}

void UWHAugmentPresenter::Shutdown()
{
    OfferListener.Unregister();
    if (UWorld* World = BoundWorld.Get()) World->GetTimerManager().ClearTimer(ExpirationTimer);
    if (APlayerController* PC = Controller.Get())
    {
        PC->OnPossessedPawnChanged.RemoveDynamic(this, &ThisClass::HandlePawnChanged);
    }
    if (UWHAugmentSelectionWidget* Widget = View.Get()) Widget->ResetCards();
    EndServerTime = -1.f;
    View.Reset();
    Controller.Reset();
    DisplayTable.Reset();
    BoundWorld.Reset();
}

void UWHAugmentPresenter::HandlePawnChanged(APawn* OldPawn, APawn* NewPawn)
{
    ClearOffer();
}

void UWHAugmentPresenter::ClearOffer()
{
    if (UWorld* World = BoundWorld.Get()) World->GetTimerManager().ClearTimer(ExpirationTimer);
    EndServerTime = -1.f;
    if (UWHAugmentSelectionWidget* Widget = View.Get()) Widget->ResetCards();
}

void UWHAugmentPresenter::HandleOffer(FGameplayTag Channel, const FWHAugmentOfferMessageStruct& Message)
{
    APlayerController* PC = Controller.Get();
    UWHAugmentSelectionWidget* Widget = View.Get();
    if (!PC || !PC->IsLocalController() || !Widget ||
        !IsValid(Message.Owner.Get()) || Message.Owner.Get() != PC->GetPawn()) return;

    ClearOffer();
    UDataTable* Table = DisplayTable.Get();
    if (!Table || Table->GetRowStruct() != FWHAugmentNodeRow::StaticStruct())
    {
        UE_LOG(LogTemp, Warning, TEXT("Augment UI: configure AugmentDisplayTable with FWHAugmentNodeRow rows."));
        return;
    }

    int32 CardIndex = 0;
    for (FName NodeID : Message.CandidateNodeIDs)
    {
        if (CardIndex >= 3) break;
        const FWHAugmentNodeRow* Row = Table->FindRow<FWHAugmentNodeRow>(NodeID, TEXT("Augment UI"), false);
        if (!Row)
        {
            UE_LOG(LogTemp, Warning, TEXT("Augment UI: missing row %s in %s."), *NodeID.ToString(), *Table->GetName());
            continue;
        }
        Widget->ShowCard(CardIndex++, Row->DisplayName.IsEmpty() ? FText::FromName(NodeID) : Row->DisplayName,
            Row->Description);
    }

    EndServerTime = Message.SelectEndTimeSeconds;
    if (CardIndex > 0 && FMath::IsFinite(EndServerTime) && EndServerTime >= 0.f)
    {
        if (UWorld* World = BoundWorld.Get())
        {
            World->GetTimerManager().SetTimer(ExpirationTimer, this, &ThisClass::CheckExpiration, 0.1f, true);
            CheckExpiration();
        }
    }
}

void UWHAugmentPresenter::CheckExpiration()
{
    UWorld* World = BoundWorld.Get();
    const AGameStateBase* GameState = World ? World->GetGameState() : nullptr;
    if (GameState && GameState->GetServerWorldTimeSeconds() >= EndServerTime)
    {
        ClearOffer();
    }
}

