#include "GridInventoryUIComponent.h"
#include "GridInventoryWidgets.h"
#include "GridInventoryComponent.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputMappingContext.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Blueprint/WidgetBlueprintLibrary.h"

UGridInventoryUIComponent::UGridInventoryUIComponent()
{
    PrimaryComponentTick.bCanEverTick = true;
    ScreenClass = TSoftClassPtr<UGridInventoryScreenWidget>(FSoftObjectPath(TEXT("/GridInventory/UI/WBP_InventoryHUD.WBP_InventoryHUD_C")));
}

APlayerController* UGridInventoryUIComponent::LocalController() const
{
    APlayerController* PC = Cast<APlayerController>(GetOwner());
    return PC && PC->GetNetMode() != NM_DedicatedServer && PC->IsLocalController() && PC->GetLocalPlayer() ? PC : nullptr;
}

void UGridInventoryUIComponent::BeginPlay()
{
    Super::BeginPlay();
    InitializeUI();
}

bool UGridInventoryUIComponent::InitializeUI()
{
    APlayerController* PC = LocalController();
    if (!PC || bSuspended) return false;
    bStopped = false;
    if (Screen && Screen->IsInViewport()) return true;
    if (Screen)
    {
        Screen->OnWindowStateChanged.RemoveDynamic(this, &ThisClass::WindowsChanged);
        Screen->OnScreenRemoved.RemoveDynamic(this, &ThisClass::ScreenRemoved);
        Screen->SetInventory(nullptr);
        Screen = nullptr;
    }
    UClass* Class = ScreenClass.LoadSynchronous();
    if (!Class) return false;
    if (!UIInput)
    {
        UIInput = bBindDefaultKeys ? NewObject<UInputComponent>(PC) : NewObject<UEnhancedInputComponent>(PC);
        UIInput->RegisterComponent();
        UIInput->Priority = InputPriority;
        if (bBindDefaultKeys)
        {
            if (InventoryKey.IsValid()) UIInput->BindKey(InventoryKey, IE_Pressed, this, &ThisClass::ToggleInventory);
            if (EquipmentKey.IsValid() && EquipmentKey != InventoryKey) UIInput->BindKey(EquipmentKey, IE_Pressed, this, &ThisClass::ToggleEquipment);
            if (RotateKey.IsValid() && RotateKey != InventoryKey && RotateKey != EquipmentKey)
                UIInput->BindKey(RotateKey, IE_Pressed, this, &ThisClass::RotateDraggedItem).bConsumeInput = false;
        }
        else
        {
            auto* Enhanced = CastChecked<UEnhancedInputComponent>(UIInput);
            if (InventoryAction) Enhanced->BindAction(InventoryAction, ETriggerEvent::Started, this, &ThisClass::ToggleInventory);
            if (EquipmentAction) Enhanced->BindAction(EquipmentAction, ETriggerEvent::Started, this, &ThisClass::ToggleEquipment);
            if (RotateAction) Enhanced->BindAction(RotateAction, ETriggerEvent::Started, this, &ThisClass::RotateDraggedItem);
        }
        PC->PushInputComponent(UIInput);
        if (!bBindDefaultKeys && MappingContext)
            if (auto* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer()))
                if (!Subsystem->HasMappingContext(MappingContext))
                {
                    Subsystem->AddMappingContext(MappingContext, InputPriority);
                    AddedMapping = MappingContext;
                }
    }
    Screen = CreateWidget<UGridInventoryScreenWidget>(PC, Class);
    if (!Screen) return false;
    Screen->bEnableBuiltInHotkeys = false;
    Screen->bOpenEquipmentAndInventoryTogether = bOpenTogether;
    Screen->bStartInventoryOpen = bStartInventoryOpen;
    Screen->bStartEquipmentOpen = bStartEquipmentOpen;
    Screen->OnWindowStateChanged.AddUniqueDynamic(this, &ThisClass::WindowsChanged);
    Screen->OnScreenRemoved.AddUniqueDynamic(this, &ThisClass::ScreenRemoved);
    Screen->AddToPlayerScreen(50);
    RefreshInventory();
    WindowsChanged(Screen->IsInventoryWindowOpen(), Screen->IsEquipmentWindowOpen());
    return true;
}

void UGridInventoryUIComponent::RefreshInventory()
{
    if (!Screen) return;
    UGridInventoryComponent* Found = ExplicitInventory.Get();
    if (!Found)
        if (APlayerController* PC = LocalController())
            if (PC->PlayerState) Found = PC->PlayerState->FindComponentByClass<UGridInventoryComponent>();
    if (Screen->Inventory != Found) Screen->SetInventory(Found);
}

void UGridInventoryUIComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
    Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
    if (bStopped || bSuspended) return;
    if (!Screen) InitializeUI();
    RefreshInventory();
}

void UGridInventoryUIComponent::SetInventorySource(UGridInventoryComponent* Inventory)
{
    ExplicitInventory = Inventory;
    RefreshInventory();
}

void UGridInventoryUIComponent::WindowsChanged(bool bInventoryOpen, bool bEquipmentOpen)
{
    ApplyInputState(!bSuspended && (bInventoryOpen || bEquipmentOpen));
}

void UGridInventoryUIComponent::ApplyInputState(bool bActive)
{
    if (bInputActive == bActive) return;
    APlayerController* PC = LocalController();
    if (!PC) return;
    bInputActive = bActive;
    if (UIInput) UIInput->bBlockInput = bActive && bBlockGameplayInput;
    if (bActive)
    {
        if (bManageInputMode)
        {
            bSavedCursor = PC->bShowMouseCursor;
            FInputModeGameAndUI Mode;
            // Keep keyboard focus on the viewport so the component owns I/U/IA input even after button clicks.
            Mode.SetHideCursorDuringCapture(false);
            Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
            PC->SetInputMode(Mode);
            PC->bShowMouseCursor = true;
            bAppliedInputMode = true;
        }
        if (bBlockGameplayInput)
        {
            PC->SetIgnoreLookInput(true);
            PC->SetIgnoreMoveInput(true);
            bIgnoredMovement = true;
        }
    }
    else
    {
        if (bIgnoredMovement)
        {
            PC->SetIgnoreLookInput(false);
            PC->SetIgnoreMoveInput(false);
            bIgnoredMovement = false;
        }
        if (bAppliedInputMode)
        {
            PC->SetInputMode(FInputModeGameOnly());
            PC->bShowMouseCursor = bSavedCursor;
            bAppliedInputMode = false;
        }
        if (auto* Drag = Cast<UGridInventoryDrag>(UWidgetBlueprintLibrary::GetDragDroppingContent()))
            if (Screen && Drag->Inventory == Screen->Inventory) UWidgetBlueprintLibrary::CancelDragDrop();
    }
    OnInputActiveChanged.Broadcast(bActive);
}

void UGridInventoryUIComponent::ToggleInventory()
{
    if (!bSuspended && InitializeUI()) Screen->ToggleInventoryWindow();
}
void UGridInventoryUIComponent::ToggleEquipment()
{
    if (!bSuspended && InitializeUI()) Screen->ToggleEquipmentWindow();
}
void UGridInventoryUIComponent::RotateDraggedItem() { if (Screen) Screen->RotateDraggedItem(); }
void UGridInventoryUIComponent::CloseAll()
{
    if (Screen) { Screen->SetInventoryWindowOpen(false); Screen->SetEquipmentWindowOpen(false); }
    ApplyInputState(false);
}
void UGridInventoryUIComponent::SetSuspended(bool bSuspend)
{
    if (bSuspended == bSuspend) return;
    if (bSuspend) CloseAll();
    bSuspended = bSuspend;
    if (APlayerController* PC = LocalController())
        if (UIInput)
        {
            if (bSuspend) PC->PopInputComponent(UIInput);
            else PC->PushInputComponent(UIInput);
        }
}
void UGridInventoryUIComponent::ScreenRemoved()
{
    ApplyInputState(false);
    bStopped = true; // Explicit removal stays removed; a toggle may create a new screen.
}
void UGridInventoryUIComponent::ShutdownUI()
{
    CloseAll();
    bStopped = true;
    if (Screen)
    {
        Screen->OnWindowStateChanged.RemoveDynamic(this, &ThisClass::WindowsChanged);
        Screen->OnScreenRemoved.RemoveDynamic(this, &ThisClass::ScreenRemoved);
        Screen->RemoveFromParent();
        Screen = nullptr;
    }
    if (APlayerController* PC = Cast<APlayerController>(GetOwner()))
    {
        if (UIInput) PC->PopInputComponent(UIInput);
        if (PC->GetLocalPlayer() && AddedMapping)
            if (auto* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer()))
                Subsystem->RemoveMappingContext(AddedMapping);
    }
    AddedMapping = nullptr;
    if (UIInput) { UIInput->DestroyComponent(); UIInput = nullptr; }
}
void UGridInventoryUIComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    ShutdownUI();
    Super::EndPlay(EndPlayReason);
}
