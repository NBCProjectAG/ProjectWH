#include "WHAugmentPresenter.h"
#include "WHAugmentSelectionWidget.h"
#include "Engine/DataTable.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "WH/AbilitySystem/Component/WHAugmentComponent.h"
#include "WH/AbilitySystem/Component/WHAugmentTypes.h"
#include "WH/Characters/WHCharacter.h"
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
        ElementListener = UGameplayMessageSubsystem::Get(InController).RegisterListener(
            WHMessageTags::Augment_ElementSelectionPrompted, this, &ThisClass::HandleElementPrompt);    }
}

void UWHAugmentPresenter::Shutdown()
{
    OfferListener.Unregister();
    ElementListener.Unregister();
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
    CardNodeIDs.Reset();
    CardElements.Reset();
    bElementMode = false;
    if (UWHAugmentSelectionWidget* Widget = View.Get()) Widget->ResetCards();
}

bool UWHAugmentPresenter::IsForLocalPawn(const FWHAugmentOfferMessageStruct& Message) const
{
    const APlayerController* PC = Controller.Get();
    return PC && PC->IsLocalController() && View.IsValid() &&
        IsValid(Message.Owner.Get()) && Message.Owner.Get() == PC->GetPawn();
}

void UWHAugmentPresenter::HandleElementPrompt(FGameplayTag Channel, const FWHAugmentOfferMessageStruct& Message)
{
    if (!IsForLocalPawn(Message)) return;

    ClearOffer();
    bElementMode = true;
    const UDataTable* Table = DisplayTable.Get();
    const EWHElementType Elements[] = { EWHElementType::Fire, EWHElementType::Ice, EWHElementType::Lightning };
    const FText ElementNames[] = {
        NSLOCTEXT("WHAugment", "ElementFire", "화염"),
        NSLOCTEXT("WHAugment", "ElementIce", "얼음"),
        NSLOCTEXT("WHAugment", "ElementLightning", "번개") };
    for (const EWHElementType Element : Elements)
    {
        // Card text comes from the two T1 rows this element auto-applies (see Server_SelectStartingElement).
        const FString ElementName = StaticEnum<EWHElementType>()->GetNameStringByValue(static_cast<int64>(Element));
        const FWHAugmentNodeRow* Skill1Row = Table ? Table->FindRow<FWHAugmentNodeRow>(
            *FString::Printf(TEXT("Skill1_%sAmplify_T1"), *ElementName), TEXT("Augment UI"), false) : nullptr;
        const FWHAugmentNodeRow* Skill2Row = Table ? Table->FindRow<FWHAugmentNodeRow>(
            *FString::Printf(TEXT("Skill2_%sPersistent_T1"), *ElementName), TEXT("Augment UI"), false) : nullptr;
        const FText Description = FText::Format(INVTEXT("{0}\n{1}"),
            Skill1Row ? Skill1Row->DisplayName : FText::GetEmpty(), Skill2Row ? Skill2Row->DisplayName : FText::GetEmpty());

        View->ShowCard(CardElements.Num(), ElementNames[CardElements.Num()], Description);
        CardElements.Add(Element);
    }
}

void UWHAugmentPresenter::HandleCardClicked(int32 CardIndex)
{
    APlayerController* PC = Controller.Get();
    if (!PC) return;

    if (bElementMode)
    {
        const AWHCharacter* Character = Cast<AWHCharacter>(PC->GetPawn());
        UWHAugmentComponent* AugmentComponent = Character ? Character->GetAugmentComponent() : nullptr;
        if (!AugmentComponent || !CardElements.IsValidIndex(CardIndex)) return;
        AugmentComponent->RequestSelectStartingElement(CardElements[CardIndex]);
    }
    else
    {
        if (!CardNodeIDs.IsValidIndex(CardIndex)) return;
        // UWHAugmentComponent listens on this channel and relays the pick to the server.
        FWHAugmentSelectedMessage Message;
        Message.NodeID = CardNodeIDs[CardIndex];
        WHMessageTags::Broadcast(PC, WHMessageTags::Augment_Selected, Message);
    }
    ClearOffer();
}

void UWHAugmentPresenter::HandleOffer(FGameplayTag Channel, const FWHAugmentOfferMessageStruct& Message)
{
    if (!IsForLocalPawn(Message)) return;
    UWHAugmentSelectionWidget* Widget = View.Get();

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
        CardNodeIDs.Add(NodeID);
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

