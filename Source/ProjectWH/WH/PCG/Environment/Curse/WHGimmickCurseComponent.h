#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "ActiveGameplayEffectHandle.h"
#include "InputModifiers.h"
#include "WHGimmickCurseComponent.generated.h"

class UGameplayEffect;
class UInputAction;
class UInputMappingContext;
class UEnhancedInputLocalPlayerSubsystem;

USTRUCT(BlueprintType)
struct PROJECTWH_API FWHGimmickCurseEffectStruct
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadWrite) TSubclassOf<UGameplayEffect> Effect;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float Multiplier = 1.f;
    /** Negative: use the GE duration. Positive: override duration in seconds. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="-1")) float Duration = -1.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) bool bReverseSkillTargetingMovement = false;
};

USTRUCT()
struct FWHGimmickActiveCurseStruct
{
    GENERATED_BODY()
    UPROPERTY() TObjectPtr<AActor> Target;
    UPROPERTY() FName CurseId;
    UPROPERTY() bool bReverseMovement = false;
    UPROPERTY() bool bReverseSkillTargetingMovement = false;
    FActiveGameplayEffectHandle Handle;
    FGuid InputRequestId;
};

USTRUCT()
struct FWHCurseInputRequestStruct
{
    GENERATED_BODY()
    UPROPERTY() FGuid Id;
    UPROPERTY() TSoftObjectPtr<UInputAction> Action;
    UPROPERTY() TSoftObjectPtr<UInputMappingContext> SourceContext;
    UPROPERTY() int32 Priority = 100;
    UPROPERTY() bool bReverseForwardBack = false;
    UPROPERTY() bool bReverseLeftRight = false;
    UPROPERTY() bool bReverseSkillTargetingMovement = false;
};

/** Internal receiver on the affected pawn: input state survives the caster leaving client relevancy. */
UCLASS()
class PROJECTWH_API UWHCurseInputReceiverComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    UWHCurseInputReceiverComponent();
    virtual void TickComponent(float Delta, ELevelTick Type, FActorComponentTickFunction* Fn) override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
    void AddRequest(const FWHCurseInputRequestStruct& Request);
    void RemoveRequest(FGuid Id);
private:
    UFUNCTION() void OnRep_Requests();
    void RefreshInput();
    void ResetInput();
    UPROPERTY(ReplicatedUsing=OnRep_Requests) TArray<FWHCurseInputRequestStruct> Requests;
    UPROPERTY(Transient) TObjectPtr<UInputMappingContext> LocalContext;
    TWeakObjectPtr<UEnhancedInputLocalPlayerSubsystem> LocalSubsystem;
    FSoftObjectPath CachedAction, CachedSource;
};

/** Input policy used only by a curse's temporary mapping, never by the shared character. */
UCLASS(NotBlueprintable)
class PROJECTWH_API UWHCurseMoveInputModifier : public UInputModifier
{
    GENERATED_BODY()
public:
    UPROPERTY(Transient) bool bReverseSkillTargetingMovement = false;
    /** Forward/back = action Y, left/right = action X (AWHCharacter::Input_Move). Not Transient: Enhanced Input duplicates modifiers when it rebuilds mappings. */
    UPROPERTY() bool bReverseForwardBack = false;
    UPROPERTY() bool bReverseLeftRight = false;
protected:
    virtual FInputActionValue ModifyRaw_Implementation(const UEnhancedPlayerInput* PlayerInput, FInputActionValue CurrentValue, float DeltaTime) override;
};

/** Source-owned curse application. Empty by default; has no room, spawning, pause or clear logic. */
UCLASS(ClassGroup=(WH), meta=(BlueprintSpawnableComponent))
class PROJECTWH_API UWHGimmickCurseComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    UWHGimmickCurseComponent();
    virtual void TickComponent(float Delta, ELevelTick Type, FActorComponentTickFunction* Fn) override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;

    /** Optional named presets authored on this particular gimmick; no preset is installed automatically. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Curse") TMap<FName,FWHGimmickCurseEffectStruct> CurseDefinitions;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Curse") bool bRemoveCursesOnOwnerDeath = false;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Replicated, Category="Curse|Input") TSoftObjectPtr<UInputAction> ReverseMoveAction;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Replicated, Category="Curse|Input") TSoftObjectPtr<UInputMappingContext> ReverseMoveSourceContext;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Replicated, Category="Curse|Input") int32 ReverseMovePriority = 100;

    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Curse")
    bool ApplyConfiguredCurse(AActor* Target, FName CurseId);
    /** A live (target, id) owned by this component is not stacked or rerolled by repeated calls. */
    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Curse")
    bool ApplyCurse(AActor* Target, FName CurseId, const FWHGimmickCurseEffectStruct& Curse);
    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Curse")
    void RemoveCurse(AActor* Target, FName CurseId);
    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Curse")
    void RemoveCurseFromAllTargets(FName CurseId);
    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Curse")
    void RemoveAllCurses();
    UFUNCTION(BlueprintPure, Category="Curse")
    bool HasOwnedCurse(AActor* Target, FName CurseId) const;

private:
    void RemoveAt(int32 Index);
    UPROPERTY(Replicated) TArray<FWHGimmickActiveCurseStruct> ActiveCurses;
};
