#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "InputCoreTypes.h"
#include "GridInventoryUIComponent.generated.h"

class APlayerController;
class UGridInventoryComponent;
class UGridInventoryScreenWidget;
class UInputComponent;
class UInputAction;
class UInputMappingContext;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FGridUIInputChanged, bool, bActive);

/** Add ONE to your existing PlayerController. Runs only for its local player, never on a dedicated server. */
UCLASS(ClassGroup=(Inventory), Blueprintable, meta=(BlueprintSpawnableComponent))
class GRIDINVENTORYUI_API UGridInventoryUIComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    UGridInventoryUIComponent();
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Inventory|UI")
    TSoftClassPtr<UGridInventoryScreenWidget> ScreenClass;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Inventory|UI")
    bool bOpenTogether = false;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Inventory|UI")
    bool bStartInventoryOpen = false;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Inventory|UI")
    bool bStartEquipmentOpen = false;
    /** Turn off only if your central menu manager owns cursor/focus/input. Subscribe to OnInputActiveChanged. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Inventory|Input")
    bool bManageInputMode = true;
    /** Blocks lower-priority input components while a window is open; does not cancel abilities already running. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Inventory|Input")
    bool bBlockGameplayInput = true;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Inventory|Input")
    int32 InputPriority = 10000;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Inventory|Input")
    bool bBindDefaultKeys = true;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Inventory|Input")
    FKey InventoryKey = EKeys::I;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Inventory|Input")
    FKey EquipmentKey = EKeys::U;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Inventory|Input")
    FKey RotateKey = EKeys::R;
    /** Optional IA/IMC route. Set bBindDefaultKeys=false to avoid duplicate toggles. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Inventory|Enhanced Input")
    TObjectPtr<UInputMappingContext> MappingContext;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Inventory|Enhanced Input")
    TObjectPtr<UInputAction> InventoryAction;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Inventory|Enhanced Input")
    TObjectPtr<UInputAction> EquipmentAction;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Inventory|Enhanced Input")
    TObjectPtr<UInputAction> RotateAction;
    UPROPERTY(BlueprintReadOnly, Transient, Category="Inventory|UI")
    TObjectPtr<UGridInventoryScreenWidget> Screen;
    UPROPERTY(BlueprintAssignable, Category="Inventory|Input")
    FGridUIInputChanged OnInputActiveChanged;

    UFUNCTION(BlueprintCallable, Category="Inventory|UI")
    void ToggleInventory();
    UFUNCTION(BlueprintCallable, Category="Inventory|UI")
    void ToggleEquipment();
    UFUNCTION(BlueprintCallable, Category="Inventory|UI")
    void CloseAll();
    UFUNCTION(BlueprintCallable, Category="Inventory|UI")
    void RotateDraggedItem();
    /** Call before another modal menu acquires input; closes windows and removes this input component from the stack. */
    UFUNCTION(BlueprintCallable, Category="Inventory|UI")
    void SetSuspended(bool bSuspend);
    /** Optional explicit inventory. nullptr restores automatic PlayerState lookup. */
    UFUNCTION(BlueprintCallable, Category="Inventory|UI")
    void SetInventorySource(UGridInventoryComponent* Inventory);
    UFUNCTION(BlueprintCallable, Category="Inventory|UI")
    bool InitializeUI();
    UFUNCTION(BlueprintCallable, Category="Inventory|UI")
    void ShutdownUI();
    UFUNCTION(BlueprintPure, Category="Inventory|Input")
    bool IsInputActive() const { return bInputActive; }
protected:
    virtual void BeginPlay() override;
    virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
private:
    UPROPERTY(Transient)
    TObjectPtr<UInputComponent> UIInput;
    UPROPERTY(Transient)
    TWeakObjectPtr<UGridInventoryComponent> ExplicitInventory;
    UPROPERTY(Transient)
    TObjectPtr<UInputMappingContext> AddedMapping;
    bool bInputActive = false;
    bool bAppliedInputMode = false;
    bool bSavedCursor = false;
    bool bIgnoredMovement = false;
    bool bSuspended = false;
    bool bStopped = false;
    APlayerController* LocalController() const;
    void RefreshInventory();
    void ApplyInputState(bool bActive);
    UFUNCTION()
    void WindowsChanged(bool bInventoryOpen, bool bEquipmentOpen);
    UFUNCTION()
    void ScreenRemoved();
};
