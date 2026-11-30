#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameMode.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "WHTutorialTypes.h"
#include "WH/AbilitySystem/Component/WHAugmentTypes.h"
#include "WHTutorialGameMode.generated.h"

class UDataTable;
class UStaticMesh;
class UWHHeroData;
class AWHBonfire;
class AWHPeaceCorridorOrb;
class AWHTreasureChest;
struct FWHHitDealtMessageStruct;
struct FWHLockOnChangedMessageStruct;
struct FWHCollapsedMessageStruct;
struct FWHMonsterDiedMessageStruct;

/**
 * AWHTutorialGameMode
 * 혼자 하는 연습 튜토리얼 레벨(L_Tutorial)의 게임모드.
 * StepTable(DT_WHTutorialSteps) 줄 순서대로 목표를 내고, 서버 전용 전투 메시지(Message.Combat.*)로 달성을 센다.
 * 진행 상황은 각 플레이어 컨트롤러에 Client RPC로 보내고, 클라는 Message.Tutorial.ProgressChanged로 UI에 넘긴다.
 * 마지막 줄(자유 연습)에서 나가기 입력이 오면 허브로 이동한다.
 */
UCLASS()
class PROJECTWH_API AWHTutorialGameMode : public AGameMode
{
	GENERATED_BODY()

public:
	AWHTutorialGameMode();

	/** 서버: 현재 단계의 목표가 Type이면 횟수 +1 */
	void ReportObjective(EWHTutorialObjectiveType Type);

	/** 강화 선택 단계에서만 화톳불의 후보를 보여 준다. */
	void BeginAugmentSelection(APawn* InteractingPawn);
	bool IsAugmentSelectionStep() const;
	void NotifyHealingOrbUsed(const AActor* Orb);
	void NotifyTutorialRelicAcquired(FName RelicId);
	void NotifyTutorialRelicEquipped(FName RelicId);

	/** 서버: 마지막 단계(자유 연습)일 때만 튜토리얼을 마치고 허브로 이동 */
	UFUNCTION(BlueprintCallable, Category = "Tutorial")
	void FinishTutorialAndTravelToHub();

	UFUNCTION(BlueprintPure, Category = "Tutorial")
	bool IsFinalStep() const { return Steps.Num() > 0 && CurrentIndex == Steps.Num() - 1; }

protected:
	virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	/** 클라가 보낸 영웅(?Hero=, 캐릭터 선택 화면에서 고른 것)을 PlayerState에. 없거나 출시 전이면 기본 영웅 */
	virtual FString InitNewPlayer(APlayerController* NewPlayerController, const FUniqueNetIdRepl& UniqueId, const FString& Options, const FString& Portal) override;
	virtual void HandleStartingNewPlayer_Implementation(APlayerController* NewPlayer) override;
	virtual UClass* GetDefaultPawnClassForController_Implementation(AController* InController) override;
	virtual APawn* SpawnDefaultPawnAtTransform_Implementation(AController* NewPlayer, const FTransform& SpawnTransform) override;
	virtual void FinishRestartPlayer(AController* NewPlayer, const FRotator& StartRotation) override;

	/** 스폰 직후 고르는 원소 (스킬 1·2가 이 원소로 열린다) */
	UPROPERTY(EditDefaultsOnly, Category = "Tutorial")
	EWHElementType StartingElement = EWHElementType::Cosmic;

	/** 단계 목록 (FWHTutorialStepStruct) */
	UPROPERTY(EditDefaultsOnly, Category = "Tutorial")
	TObjectPtr<UDataTable> StepTable;

	/** 달성 표시(체크)를 보여 준 뒤 다음 단계로 넘어가기까지 */
	UPROPERTY(EditDefaultsOnly, Category = "Tutorial", meta = (ClampMin = "0.0", Units = "s"))
	float CompletedHoldSeconds = 1.25f;

	/** 이 시간 안의 적중은 한 번으로 친다 (부채꼴 투사체 여러 발이 동시에 맞는 경우) */
	UPROPERTY(EditDefaultsOnly, Category = "Tutorial", meta = (ClampMin = "0.0", Units = "s"))
	float HitMergeSeconds = 0.15f;

	/** 연습용 적이 죽으면 이 시간 뒤 시체를 치우고 처음 자리에 다시 스폰한다 (그 적의 묶음이 아직 나와 있을 때만) */
	UPROPERTY(EditDefaultsOnly, Category = "Tutorial", meta = (ClampMin = "0.0", Units = "s"))
	float EnemyRespawnSeconds = 3.0f;

	UPROPERTY(EditDefaultsOnly, Category = "Tutorial|Augment", meta = (ClampMin = "1"))
	int32 AugmentChoiceCount = 3;

	UPROPERTY(EditDefaultsOnly, Category = "Tutorial|Augment", meta = (ClampMin = "1.0", Units = "s"))
	float AugmentSelectSeconds = 30.0f;

private:
	struct FTutorialEnemy
	{
		TWeakObjectPtr<AActor> Actor;
		TSubclassOf<AActor> Class;
		FTransform Transform;
		/** 레벨에 놓을 때 붙인 첫 액터 태그 (단계의 EnemyGroup과 맞춘다) */
		FName Group;
	};

	/** 레벨에 놓인 적을 기록하고 치운다. 단계가 자기 묶음을 꺼낸다 */
	void RecordPlacedEnemies();
	/** Group 묶음만 나와 있게 한다 (다른 묶음은 치우고, 없는 적은 처음 자리에 스폰) */
	void ApplyEnemyGroup(FName Group);
	void SpawnEnemy(FTutorialEnemy& Enemy);
	void RespawnEnemy(int32 EnemyIndex);
	void HandleMonsterDied(FGameplayTag Channel, const struct FWHMonsterDiedMessageStruct& Message);

	/** 레벨에서 BP_WHBonfire로 이름 붙인 화톳불 하나만 기록하고 단계 전까지 치운다. */
	void RecordPlacedAugmentBonfire();
	void ApplyAugmentBonfire();
	void RecordPlacedLessonActors();
	void ApplyLessonActor();

	TArray<FTutorialEnemy> Enemies;
	bool bEnemiesRecorded = false;
	FName ActiveEnemyGroup;
	FGameplayMessageListenerHandle MonsterDiedListener;
	TSubclassOf<AWHBonfire> AugmentBonfireClass;
	FTransform AugmentBonfireTransform;
	TWeakObjectPtr<AWHBonfire> ActiveAugmentBonfire;
	bool bAugmentBonfireRecorded = false;
	TSubclassOf<AWHPeaceCorridorOrb> HealingOrbClass;
	FTransform HealingOrbTransform;
	TSubclassOf<AWHTreasureChest> ChestClass;
	FTransform ChestTransform;
	UPROPERTY()
	TObjectPtr<UStaticMesh> ChestBaseMesh;
	UPROPERTY()
	TObjectPtr<UStaticMesh> ChestLidMesh;
	TWeakObjectPtr<AWHPeaceCorridorOrb> ActiveHealingOrb;
	TWeakObjectPtr<AWHTreasureChest> ActiveChest;
	FName AcquiredTutorialRelicId;

	/** 이 플레이어가 고른 영웅을 Game 번들까지 올려서 돌려준다 (혼자 하는 레벨이라 기다려도 된다) */
	const UWHHeroData* LoadHeroData(const AController* Controller) const;

	void EnsureStarted();
	void StartStep(int32 Index);
	void AdvanceStep();
	void ResetCombo();

	FWHTutorialProgressStruct MakeProgress() const;
	void SendProgress(APlayerController* OnlyTo = nullptr) const;

	void HandleHitDealt(FGameplayTag Channel, const FWHHitDealtMessageStruct& Message);
	void HandleLockOnChanged(FGameplayTag Channel, const FWHLockOnChangedMessageStruct& Message);
	void HandleCollapsed(FGameplayTag Channel, const FWHCollapsedMessageStruct& Message);
	void HandleDashed(FGameplayTag Channel, const struct FWHDashedMessageStruct& Message);
	void HandlePerfectDodged(FGameplayTag Channel, const struct FWHPerfectDodgedMessageStruct& Message);

	TArray<FWHTutorialStepStruct> Steps;
	int32 CurrentIndex = INDEX_NONE;
	int32 Count = 0;
	bool bCompleted = false;
	double LastCountTime = -1.0;

	FTimerHandle AdvanceTimer;
	FTimerHandle ComboResetTimer;

	FGameplayMessageListenerHandle HitListener;
	FGameplayMessageListenerHandle LockOnListener;
	FGameplayMessageListenerHandle CollapseListener;
	FGameplayMessageListenerHandle DashListener;
	FGameplayMessageListenerHandle DodgeListener;
};
