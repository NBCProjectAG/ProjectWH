#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "ActiveGameplayEffectHandle.h"
#include "Blueprint/UserWidget.h"
#include "Engine/StreamableManager.h"
#include "WHGimmickCurseComponent.h"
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
class UInputAction;
class UInputMappingContext;
class UWHRoomMonsterSpawnerComponent;

UENUM(BlueprintType) enum class EWHCurseRoomState : uint8 { Waiting, Preparing, Intro, Combat, Completing, Cleared, ConfigurationError };
UENUM(BlueprintType) enum class EWHCurseRole : uint8 { Shaman, Escort, Archer, Goblin };
UENUM(BlueprintType) enum class EWHCurseKind : uint8 { Slow, AttackDown, DefenseDown, BasicSeal, Skill1Seal, Skill2Seal, PotionBlocked, ReverseForwardBack, DashSeal, ReverseLeftRight };

/** A source actor and an existing room spawner. New encounters install no summon bindings. */
USTRUCT(BlueprintType)
struct PROJECTWH_API FWHCurseLeaderSummonStruct
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadWrite) FName LeaderSlotName;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) FName SpawnerComponentName;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) EWHCurseRole SummonRole = EWHCurseRole::Goblin;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0")) float Interval = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0")) float FirstDelay = 0.f;
};

USTRUCT(BlueprintType)
struct FWHCurseSpawnSlot
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadWrite) FName ComponentName;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) TSubclassOf<AWHMonsterCharacterBase> MonsterClass;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) EWHCurseRole Role = EWHCurseRole::Goblin;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0",DisplayName="Group Index")) int32 Tower = 0;
};


UENUM(BlueprintType)
enum class EWHCurseClearPolicy : uint8 { Manual, RequiredLeadersDead, AllMembersDead };

/** A logical encounter group. No actor count, physical tower or curse pool is installed by default. */
USTRUCT(BlueprintType)
struct PROJECTWH_API FWHCurseGroupSettingsStruct
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadWrite) FName GroupId;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) FName CenterComponentName;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) TArray<EWHCurseKind> CursePool;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) FLinearColor DisplayColor = FLinearColor::White;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) bool bRequiredForClear = false;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) bool bRemoveCurseOnLeaderDeath = true;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) bool bEscortsProtectLeader = false;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0",ClampMax="1")) float DamageReductionPerEscort = .25f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) bool bEnrageArchersOnLeaderDeath = false;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0")) float ArcherAttackMultiplier = 2.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) bool bApplyMemberPolicy = false;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) bool bFixLeaderPose = false;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) bool bConstrainMembersToBounds = false;
};

USTRUCT(BlueprintType)
struct FWHCurseSelectionStruct
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly) int32 Group = INDEX_NONE;
    UPROPERTY(BlueprintReadOnly) EWHCurseKind Kind = EWHCurseKind::Slow;
    UPROPERTY(BlueprintReadOnly) bool bActive = true;
};

USTRUCT(BlueprintType)
struct FWHCurseAssignment
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly) TObjectPtr<APlayerState> Player;
    UPROPERTY(BlueprintReadOnly) TArray<FWHCurseSelectionStruct> Curses;
};

USTRUCT(BlueprintType)
struct FWHCursePresentationStruct
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly) FText Description;
    UPROPERTY(BlueprintReadOnly) TObjectPtr<UTexture2D> Icon;
    UPROPERTY(BlueprintReadOnly) FLinearColor Color = FLinearColor::White;
    /** 주술사 처치로 풀린 저주: 연하게 + 취소선으로 표시. */
    UPROPERTY(BlueprintReadOnly) bool bCleared = false;
};
/** Replicated, room-specific monster policy. Never alters the shared monster defaults. */
UCLASS(ClassGroup=(WH), meta=(BlueprintSpawnableComponent))
class PROJECTWH_API UWHCurseMemberComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    UWHCurseMemberComponent();
    void Initialize(EWHCurseRole InRole, bool bGuardPose, const FTransform& Home, const FVector& TowerCenter, UAnimMontage* Montage, float PoseTime, FVector2D Bounds, bool bFixLeader = true, bool bConstrainMovement = true);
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
    UPROPERTY(Replicated) bool bConstrainToBounds = false;
    bool bPoseApplied = false;

    /** 서버 전용: 고정 호위는 제자리에서 방어하다가 근접 사거리 안의 플레이어만 공격한다. */
    void TickEscortGuard(AWHMonsterCharacterBase* Monster, float Delta);
    TWeakObjectPtr<AActor> EscortTarget;
    double EscortTargetSeenTime = 0.0;
    double EscortNextAttackTime = 0.0;
    bool bEscortWasAttacking = false;
};


class UVerticalBox;

UCLASS(Blueprintable)
class PROJECTWH_API UWHCurseIntroWidget : public UUserWidget
{
    GENERATED_BODY()
public:
    UWHCurseIntroWidget(const FObjectInitializer& ObjectInitializer);
    void PresentCurses(const FText& Heading, const TArray<FWHCursePresentationStruct>& Entries);
    /** 안내창 전체 크기 배율(글자·아이콘·여백). 기본 0.8. */
    static constexpr float PanelScale = .56f; // 0.8에서 30% 축소
protected:
    virtual void NativeOnInitialized() override;
    /** 튜토리얼 목표창(WBP_WHTutorialObjective)과 같은 바탕·폰트. */
    UPROPERTY(EditDefaultsOnly, Category="Curse|Style") TObjectPtr<UTexture2D> FrameTexture;
    UPROPERTY(EditDefaultsOnly, Category="Curse|Style") TObjectPtr<UTexture2D> DividerTexture;
    UPROPERTY(EditDefaultsOnly, Category="Curse|Style") TObjectPtr<UObject> TitleFont;
    UPROPERTY(EditDefaultsOnly, Category="Curse|Style") TObjectPtr<UObject> BodyFont;
    /** 풀린 저주 취소선용 텍스처(단색). 비어 있으면 취소선 없이 연하게만 표시. */
    UPROPERTY(EditDefaultsOnly, Category="Curse|Style") TObjectPtr<UTexture2D> StrikeTexture;
    /** 풀린 저주 줄의 불투명도 배율. */
    UPROPERTY(EditDefaultsOnly, Category="Curse|Style", meta=(ClampMin="0",ClampMax="1")) float ClearedOpacity = .45f;
private:
    UPROPERTY(Transient) TObjectPtr<UTextBlock> Title;
    UPROPERTY(Transient) TObjectPtr<UVerticalBox> Lines;
    UPROPERTY(Transient) TArray<TObjectPtr<UTextBlock>> Texts;
    UPROPERTY(Transient) TArray<TObjectPtr<UImage>> Images;
};

/** Optional encounter orchestration. New instances have no groups or spawn preset. */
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
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Curse|Summoning") TArray<FWHCurseLeaderSummonStruct> LeaderSummons;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Replicated, Category="Curse|Groups") TArray<FWHCurseGroupSettingsStruct> Groups;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Curse|Flow") bool bAutoStartOnPartyEntry = false;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Curse|Flow") bool bSpawnConfiguredMembers = false;
    /** 입장 렉 방지: Spawn Configured Members를 Tick마다 이 수만큼 나눠 생성한다. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Curse|Flow", meta=(ClampMin="1",EditCondition="bSpawnConfiguredMembers")) int32 SpawnsPerTick = 3;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Curse|Flow") EWHCurseClearPolicy ClearPolicy = EWHCurseClearPolicy::Manual;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Curse|Flow") bool bKillRemainingMonstersOnClear = false;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Curse|Flow") bool bCleanupMonsterAttacksOnClear = false;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Curse|Flow") bool bReapplyCursesWhileActive = false;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Curse|Intro") bool bEnableEntryPresentation = false;
    /** 현재 사용하지 않음: 입장 시 일시정지 없이 바로 전투를 시작한다. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Curse|Intro") bool bPauseWorldForEntry = false;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Curse|Intro", meta=(ClampMin="0.1")) float IntroSeconds = 2.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Curse|Intro") FText IntroHeading;
    UPROPERTY(EditAnywhere, Category="Curse|Intro") TSubclassOf<UWHCurseIntroWidget> IntroWidgetClass;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Curse|Red", meta=(ClampMin="0",ClampMax="0.99")) float SlowReduction = .4f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Curse|Red", meta=(ClampMin="0",ClampMax="0.99")) float AttackReduction = .4f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Curse|Red", meta=(ClampMin="0",ClampMax="0.99")) float DefenseReduction = .5f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Curse|Blue") bool bBlockHealingPotions = true;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Curse|Blue") bool bBlockAllPotions = false;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Curse|Blue", meta=(DisplayName="Reverse Skill Targeting Movement")) bool bReverseSkillTargetingMovement = false;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Curse|Monsters") bool bFixedEscortGuardPose = true;
    UPROPERTY(EditAnywhere, Category="Curse|Monsters") TObjectPtr<UAnimMontage> ShamanPoseMontage;
    UPROPERTY(EditAnywhere, Category="Curse|Monsters", meta=(ClampMin="0")) float ShamanPoseTime = .6f;
    UPROPERTY(EditAnywhere, Category="Curse|Monsters") FVector2D TowerMovementBounds = FVector2D(120,140);
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Curse|Loot") bool bSuppressCombatDrops = false;
    UPROPERTY(EditAnywhere, Category="Curse|Testing") bool bInitializeStandalonePreview = false;
    UPROPERTY(EditAnywhere, Category="Curse|Testing") bool bUseFixedRandomSeed = false;
    UPROPERTY(EditAnywhere, Category="Curse|Testing", meta=(EditCondition="bUseFixedRandomSeed")) int32 RandomSeed = 74139;
    UPROPERTY(EditAnywhere, Category="Curse|Effects") TMap<EWHCurseKind,TSubclassOf<UGameplayEffect>> CurseEffects;
    UPROPERTY(EditAnywhere, Category="Curse|Effects") TSubclassOf<UGameplayEffect> ProtectionEffect;
    UPROPERTY(EditAnywhere, Category="Curse|Effects") TSubclassOf<UGameplayEffect> FullProtectionEffect;
    UPROPERTY(EditAnywhere, Category="Curse|Effects") TSubclassOf<UGameplayEffect> ArcherEnrageEffect;
    UPROPERTY(EditAnywhere, Category="Curse|Effects") TSubclassOf<UGameplayEffect> AllPotionBlockEffect;
    UPROPERTY(EditAnywhere, Category="Curse|Effects") TSoftObjectPtr<UInputAction> ReverseMoveAction;
    UPROPERTY(EditAnywhere, Category="Curse|Effects") TSoftObjectPtr<UInputMappingContext> ReverseMoveSourceContext;
    UPROPERTY(EditAnywhere, Category="Curse|Effects") int32 ReverseMovePriority = 100;
    UPROPERTY(BlueprintReadOnly, Replicated, Category="Curse|State") EWHCurseRoomState State = EWHCurseRoomState::Waiting;
    UPROPERTY(BlueprintReadOnly, Replicated, Category="Curse|State") TArray<FWHCurseAssignment> Assignments;
    UPROPERTY(BlueprintReadOnly, Replicated, Category="Curse|State") TArray<bool> ShamanDead;
    UPROPERTY(BlueprintReadOnly, Replicated, Category="Curse|State") TArray<int32> LivingEscorts;
    UPROPERTY(BlueprintReadOnly, Replicated, Category="Curse|State") FString ConfigurationError;
    UPROPERTY(BlueprintReadOnly, Replicated, Category="Curse|State") TObjectPtr<UWHGimmickCurseComponent> CurseGranter;
    UFUNCTION(BlueprintPure, Category="Curse") bool ValidateConfiguration(FString& Reason) const;
    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Curse") void StartEncounter();
    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Curse") void FinishEncounter();
    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Curse") bool RegisterEncounterMember(AWHMonsterCharacterBase* Monster, EWHCurseRole Role, int32 Group, FName SourceSlotName = NAME_None);
    FText Describe(EWHCurseKind Kind, float Reduction) const;
private:
    struct FMember
    {
        TWeakObjectPtr<AWHMonsterCharacterBase> Monster;
        EWHCurseRole Role;
        int32 Tower;
        bool bDeathObserved = false;
        bool bEnraged = false;
        FActiveGameplayEffectHandle Protection;
        FActiveGameplayEffectHandle Enrage;
        bool bFullProtection = false;
        FName SourceSlotName;
    };
    struct FLeaderSummon
    {
        TWeakObjectPtr<AWHMonsterCharacterBase> Leader;
        TWeakObjectPtr<UWHRoomMonsterSpawnerComponent> Spawner;
        int32 Group = INDEX_NONE;
        int32 SettingsIndex = INDEX_NONE;
        double NextGameTime = 0.;
        bool bEnabled = false;
    };
    bool ResolveLeaderSummons(FString& Reason);
    void SpawnPendingMembers();
    void CompleteEncounterStart();
    void PreloadCurseIcons();
    void BeginCombat();
    void UpdateLeaderSummons();
    void SyncLeaderSummonMembers();
    void DefeatGroupMembers(int32 Group);
    void StopLeaderSummons();
    void FailStart(const FString& Reason);
    void EnsureCurseGranter();
    void UpdateEncounter();
    void UpdateProtection();
    void ApplyAssignment(int32 Index);
    bool ShouldCompleteEncounter() const;
    void UpdateLocalPresentation();
    void ReleasePause();
    bool CanReleaseIntroPause() const;
    FActiveGameplayEffectHandle Apply(UAbilitySystemComponent* ASC, TSubclassOf<UGameplayEffect> Effect, float Multiplier) const;
    UTexture2D* IconFor(EWHCurseKind Kind) const;
    TSubclassOf<UGameplayEffect> EffectFor(EWHCurseKind Kind) const;
    TWeakObjectPtr<UWHRoomComponent> Room;
    TArray<FMember> Members;
    TArray<FLeaderSummon> ActiveSummons;
    TArray<TWeakObjectPtr<AWHCharacter>> AssignedPawns;
    TMap<TWeakObjectPtr<APlayerController>,TWeakObjectPtr<UWHCurseIntroWidget>> LocalWidgets;
    TMap<TWeakObjectPtr<APlayerController>,uint32> LocalSignatures;
    TWeakObjectPtr<AGameModeBase> PauseGameMode;
    double PauseStartedReal = 0.;
    double NextCheckReal = 0.;
    bool bOwnsPause = false;
    int32 NextSpawnSlot = 0;
    TSharedPtr<FStreamableHandle> IconPreloadHandle;
    FRandomStream Random;
};
