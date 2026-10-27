#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "ActiveGameplayEffectHandle.h"
#include "Blueprint/UserWidget.h"
#include "WHRoomCurseComponent.generated.h"

class AWHMonsterCharacterBase;
class AWHCharacter;
class UAbilitySystemComponent;
class UWHRoomComponent;
class UGameplayEffect;
class UAnimMontage;
class UTextBlock;
class UImage;
class UTexture2D;
class AGameModeBase;

UENUM(BlueprintType) enum class EWHCurseRoomState : uint8 { Waiting, Preparing, Intro, Combat, Completing, Cleared, ConfigurationError };
UENUM(BlueprintType) enum class EWHCurseRole : uint8 { Shaman, Escort, Archer, Goblin };
UENUM(BlueprintType) enum class EWHCurseKind : uint8 { Slow, AttackDown, DefenseDown, BasicSeal, Skill1Seal, Skill2Seal, NoHealing, ReverseMovement, DashSeal };

USTRUCT(BlueprintType)
struct FWHCurseSpawnSlot
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadWrite) FName ComponentName;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) TSubclassOf<AWHMonsterCharacterBase> MonsterClass;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) EWHCurseRole Role = EWHCurseRole::Goblin;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0",ClampMax="1")) int32 Tower = 0;
};

USTRUCT(BlueprintType)
struct FWHCurseAssignment
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly) TObjectPtr<APlayerState> Player;
    UPROPERTY(BlueprintReadOnly) EWHCurseKind Red = EWHCurseKind::Slow;
    UPROPERTY(BlueprintReadOnly) EWHCurseKind Blue = EWHCurseKind::BasicSeal;
    UPROPERTY(BlueprintReadOnly) bool bRedActive = true;
    UPROPERTY(BlueprintReadOnly) bool bBlueActive = true;
};

/** Replicated, room-specific monster policy. Never alters the shared monster defaults. */
UCLASS(ClassGroup=(WH), meta=(BlueprintSpawnableComponent))
class PROJECTWH_API UWHCurseMemberComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    UWHCurseMemberComponent();
    void Initialize(EWHCurseRole InRole, bool bGuardPose, const FTransform& Home, const FVector& TowerCenter, UAnimMontage* Montage, float PoseTime, FVector2D Bounds);
    virtual void TickComponent(float Delta, ELevelTick Type, FActorComponentTickFunction* Fn) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
private:
    UPROPERTY(ReplicatedUsing=OnRep_Policy) EWHCurseRole Role = EWHCurseRole::Goblin;
    UPROPERTY(ReplicatedUsing=OnRep_Policy) bool bFixed = false;
    UPROPERTY(ReplicatedUsing=OnRep_Policy) FTransform HomeTransform;
    UPROPERTY(Replicated) FTransform MovementOrigin;
    UPROPERTY(ReplicatedUsing=OnRep_Policy) TObjectPtr<UAnimMontage> ShamanMontage;
    UPROPERTY(ReplicatedUsing=OnRep_Policy) float ShamanPoseTime = .6f;
    UPROPERTY(Replicated) FVector2D MovementBounds = FVector2D(120,140);
    UFUNCTION() void OnRep_Policy();
    bool bPoseApplied = false;
};

/** Level-owned presenter, instantiated per local player without modifying the shared HUD/PC. */
UCLASS(Blueprintable)
class PROJECTWH_API UWHCurseIntroWidget : public UUserWidget
{
    GENERATED_BODY()
public:
    void Present(const FText& Red, const FText& Blue, UTexture2D* RedIcon, UTexture2D* BlueIcon, bool bPrototype);
protected:
    virtual void NativeOnInitialized() override;
private:
    UPROPERTY(Transient) TObjectPtr<UTextBlock> RedText;
    UPROPERTY(Transient) TObjectPtr<UTextBlock> BlueText;
    UPROPERTY(Transient) TObjectPtr<UTextBlock> PrototypeText;
    UPROPERTY(Transient) TObjectPtr<UImage> RedImage;
    UPROPERTY(Transient) TObjectPtr<UImage> BlueImage;
};

/** New curse-room implementation. All gameplay mutations are confined to this room's participants. */
UCLASS(ClassGroup=(WH), meta=(BlueprintSpawnableComponent))
class PROJECTWH_API UWHRoomCurseComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    UWHRoomCurseComponent();
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void TickComponent(float Delta, ELevelTick Type, FActorComponentTickFunction* Fn) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Curse|Placement") TArray<FWHCurseSpawnSlot> SpawnSlots;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Curse|Intro") bool bEnableEntryPresentation = true;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Curse|Intro", meta=(ClampMin="0.1")) float IntroSeconds = 2.f;
    UPROPERTY(EditAnywhere, Category="Curse|Intro") TSubclassOf<UWHCurseIntroWidget> IntroWidgetClass;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Curse|Red", meta=(ClampMin="0",ClampMax="0.99")) float SlowReduction = .4f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Curse|Red", meta=(ClampMin="0",ClampMax="0.99")) float AttackReduction = .4f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Curse|Red", meta=(ClampMin="0",ClampMax="0.99")) float DefenseReduction = .5f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Curse|Monsters") bool bFixedEscortGuardPose = true;
    UPROPERTY(EditAnywhere, Category="Curse|Monsters") TObjectPtr<UAnimMontage> ShamanPoseMontage;
    UPROPERTY(EditAnywhere, Category="Curse|Monsters", meta=(ClampMin="0")) float ShamanPoseTime = .6f;
    UPROPERTY(EditAnywhere, Category="Curse|Monsters") FVector2D TowerMovementBounds = FVector2D(120,140);
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Curse|Loot") bool bSuppressCombatDrops = false;
    /** Explicit development mode only. Normal mode refuses to start until external integrations exist. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Curse|Integration") bool bPrototypeImplementedCursesOnly = false;
    UPROPERTY(EditAnywhere, Category="Curse|Testing") bool bInitializeStandalonePreview = false;
    UPROPERTY(EditAnywhere, Category="Curse|Testing") bool bUseFixedRandomSeed = false;
    UPROPERTY(EditAnywhere, Category="Curse|Testing", meta=(EditCondition="bUseFixedRandomSeed")) int32 RandomSeed = 74139;
    UPROPERTY(EditAnywhere, Category="Curse|Effects") TMap<EWHCurseKind,TSubclassOf<UGameplayEffect>> CurseEffects;
    UPROPERTY(EditAnywhere, Category="Curse|Effects") TSubclassOf<UGameplayEffect> ProtectionEffect;
    UPROPERTY(EditAnywhere, Category="Curse|Effects") TSubclassOf<UGameplayEffect> FullProtectionEffect;
    UPROPERTY(EditAnywhere, Category="Curse|Effects") TSubclassOf<UGameplayEffect> ArcherEnrageEffect;
    UPROPERTY(BlueprintReadOnly, Replicated, Category="Curse|State") EWHCurseRoomState State = EWHCurseRoomState::Waiting;
    UPROPERTY(BlueprintReadOnly, Replicated, Category="Curse|State") TArray<FWHCurseAssignment> Assignments;
    UPROPERTY(BlueprintReadOnly, Replicated, Category="Curse|State") TArray<bool> ShamanDead;
    UPROPERTY(BlueprintReadOnly, Replicated, Category="Curse|State") TArray<int32> LivingEscorts;
    UPROPERTY(BlueprintReadOnly, Replicated, Category="Curse|State") FString ConfigurationError;
    UFUNCTION(BlueprintPure, Category="Curse") bool ValidateConfiguration(FString& Reason) const;
    static FText Describe(EWHCurseKind Kind, float Reduction);
private:
    struct FMember
    {
        TWeakObjectPtr<AWHMonsterCharacterBase> Monster;
        EWHCurseRole Role;
        int32 Tower;
        bool bDeathObserved = false;
        bool bEnraged = false;
        FActiveGameplayEffectHandle Protection;
        bool bFullProtection = false;
    };
    struct FPlayerEffects
    {
        TWeakObjectPtr<AWHCharacter> Pawn;
        FActiveGameplayEffectHandle Red, Blue;
    };
    void StartEncounter();
    void UpdateEncounter();
    void UpdateProtection();
    void FinishEncounter();
    void ApplyAssignment(int32 Index);
    void RemovePlayerEffects(int32 Index, bool bRed, bool bBlue);
    void UpdateLocalPresentation();
    void ReleasePause();
    bool CanReleaseIntroPause() const;
    FActiveGameplayEffectHandle Apply(UAbilitySystemComponent* ASC, TSubclassOf<UGameplayEffect> Effect, float Multiplier) const;
    UTexture2D* IconFor(EWHCurseKind Kind) const;
    TWeakObjectPtr<UWHRoomComponent> Room;
    TArray<FMember> Members;
    TArray<FPlayerEffects> PlayerEffects;
    TMap<TWeakObjectPtr<APlayerController>,TWeakObjectPtr<UWHCurseIntroWidget>> LocalWidgets;
    TWeakObjectPtr<AGameModeBase> PauseGameMode;
    double PauseStartedReal = 0.;
    double NextCheckReal = 0.;
    bool bOwnsPause = false;
    FRandomStream Random;
};
