#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "WHInfChallengeTypes.h"
#include "WHRoomInfChallengeComponent.generated.h"

class UWHRoomComponent;
class UWHRoomMonsterSpawnerComponent;
class AWHInfChallengeCage;
class AWHInfChallengeChest;
class AWHRoomLightController;
class UWHInfChallengeHUDWidget;
class UBoxComponent;
class UWHInfChallengeChoiceWidget;
class UAudioComponent;
class USoundBase;
class UWHMonsterSpawnExitComponent;

struct FWHInfVillageSpawnRequest
{
	FName Spawner;
	TWeakObjectPtr<UWHMonsterSpawnExitComponent> Exit;
	int32 Remaining = 0;
	int32 Attempts = 0;
	/** 이 요청이 속한 웨이브. 다음 웨이브가 시작된 뒤 늦게 소환돼도 원래 웨이브로 집계합니다. */
	int32 WaveIndex = INDEX_NONE;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FWHInfChallengeFinished, int32, ClearedWaves, bool, bAllWavesCleared, float, ElapsedSeconds, FName, Grade);

UCLASS(ClassGroup=(WH), meta=(BlueprintSpawnableComponent))
class PROJECTWH_API UWHRoomInfChallengeComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	UWHRoomInfChallengeComponent();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void TickComponent(float Delta, ELevelTick Type, FActorComponentTickFunction* Fn) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="WH|Inf|Choice") bool bUseChoicePopup = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="WH|Inf|Choice") bool bShowWarningText = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="WH|Inf|Choice") FText WarningText;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="WH|Inf|Choice") FText RiskButtonText;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="WH|Inf|Choice") FText PassButtonText;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="WH|Inf|Choice") bool bShowResultMessage = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="WH|Inf|Choice") FText RiskResultText;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="WH|Inf|Choice") FText PassResultText;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="WH|Inf|Choice") EWHInfDecisionType DecisionType = EWHInfDecisionType::MajorityVote;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="WH|Inf|Choice") EWHInfDecisionType HostFallback = EWHInfDecisionType::MajorityVote;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="WH|Inf|Choice", meta=(ClampMin="1")) float VoteTimeout = 15.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="WH|Inf|Choice") EWHInfChoiceType VoteTimeoutResult = EWHInfChoiceType::Pass;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="WH|Inf|Choice") TSubclassOf<UWHInfChallengeChoiceWidget> ChoiceWidgetClass;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="WH|Inf|HUD") TSubclassOf<UWHInfChallengeHUDWidget> HUDWidgetClass;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="WH|Inf|Waves") TArray<FWHInfWaveStruct> Waves;
	/** Each configured spawner's fixed count is applied once at EACH village exit. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="WH|Inf|Waves") bool bSpawnFromVillages = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="WH|Inf|Waves") EWHInfWaveAdvanceType AdvanceType = EWHInfWaveAdvanceType::ClearOrTimer;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="WH|Inf|Waves") EWHInfClearedCountType ClearedCountType = EWHInfClearedCountType::EachWave;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="WH|Inf|Waves", meta=(ClampMin="0.1")) float WaveInterval = 10.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="WH|Inf|Waves") bool bUseTimeLimit = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="WH|Inf|Waves", meta=(ClampMin="0.1", EditCondition="bUseTimeLimit")) float TimeLimit = 60.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="WH|Inf|HUD") bool bShowCountdown = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="WH|Inf|Reward") TArray<FWHInfRewardStruct> RewardRules;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="WH|Inf|Reward") FWHInfRewardStruct AllClearedReward;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="WH|Inf|Reward") FWHInfRewardStruct FallbackReward;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="WH|Inf|Lift", meta=(ClampMin="0")) float LiftHeight = 600.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="WH|Inf|Lift", meta=(ClampMin="0.1")) float LiftDuration = 3.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="WH|Inf|Lift") FName LiftRootTag = TEXT("InfLiftRoot");
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="WH|Inf|Lift") EWHInfLandingType LandingResult = EWHInfLandingType::OpenDoor;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="WH|Inf|Lift") FVector LandingClearanceExtent = FVector(260,260,250);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="WH|Inf|Lighting") FName CenterLightGroup = TEXT("InfCenter");
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="WH|Inf|Lighting") FName CombatLightGroup = TEXT("InfCombat");
	/** Keep the doorway and village torch placeholders lit before and after combat. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="WH|Inf|Lighting") bool bKeepTorchLightsOn = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="WH|Inf|Sound") TObjectPtr<USoundBase> LiftLoopSound;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="WH|Inf|Sound") TObjectPtr<USoundBase> LandSound;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="WH|Inf|Testing") bool bInitializeStandalonePreview = false;

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing=OnRep_State, Category="WH|Inf|State") EWHInfChallengeStateType State = EWHInfChallengeStateType::WaitingChoice;
	UPROPERTY(BlueprintReadOnly, Replicated, Category="WH|Inf|State") EWHInfChoiceType DecidedChoice = EWHInfChoiceType::None;
	UPROPERTY(BlueprintReadOnly, Replicated, Category="WH|Inf|State") EWHInfDecisionType EffectiveDecisionType = EWHInfDecisionType::MajorityVote;
	UPROPERTY(BlueprintReadOnly, Replicated, Category="WH|Inf|State") int32 DecisionId = 0;
	UPROPERTY(BlueprintReadOnly, Replicated, Category="WH|Inf|State") int32 RiskVotes = 0;
	UPROPERTY(BlueprintReadOnly, Replicated, Category="WH|Inf|State") int32 PassVotes = 0;
	UPROPERTY(BlueprintReadOnly, Replicated, Category="WH|Inf|State") int32 VoterCount = 0;
	UPROPERTY(BlueprintReadOnly, Replicated, Category="WH|Inf|State") int32 CurrentWave = 0;
	UPROPERTY(BlueprintReadOnly, Replicated, Category="WH|Inf|State") int32 ClearedWaveCount = 0;
	UPROPERTY(BlueprintReadOnly, Replicated, Category="WH|Inf|State") bool bAllWavesCleared = false;
	UPROPERTY(BlueprintReadOnly, Replicated, Category="WH|Inf|State") bool bChallengeAborted = false;
	UPROPERTY(BlueprintReadOnly, Replicated, Category="WH|Inf|State") float ChallengeStartServerTime = 0.f;
	UPROPERTY(BlueprintReadOnly, Replicated, Category="WH|Inf|State") float DecisionEndServerTime = 0.f;
	UPROPERTY(BlueprintReadOnly, Replicated, Category="WH|Inf|State") float CompletionElapsed = 0.f;
	UPROPERTY(BlueprintReadOnly, Replicated, Category="WH|Inf|State") FName RewardGrade;
	UPROPERTY(BlueprintReadOnly, Replicated, Category="WH|Inf|State") TArray<TObjectPtr<APlayerState>> Participants;
	UPROPERTY(BlueprintReadOnly, Replicated, Category="WH|Inf|State") TObjectPtr<APlayerState> ChoiceHost;
	UPROPERTY(BlueprintAssignable) FWHInfChallengeFinished OnChallengeFinished;
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly) void SetChoiceHost(APlayerState* Player);
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly) bool TryInteract(APawn* Pawn);
	UFUNCTION(BlueprintPure) bool CanInteract(const APawn* Pawn) const;
	UFUNCTION(BlueprintPure) float GetElapsedSeconds() const;
	UFUNCTION(BlueprintPure) float GetRemainingSeconds() const;
	/** 선택 마감까지 남은 초 (선택 대기 중이 아니면 0) */
	UFUNCTION(BlueprintPure) float GetDecisionRemainingSeconds() const;
	UFUNCTION(BlueprintPure) float GetLiftHeight() const;
	UFUNCTION(BlueprintPure) bool IsLocalViewerInRoom(const APawn* Pawn) const;
	/** Zero-based wave index. Includes every village and the spawner's per-village count. */
	UFUNCTION(BlueprintPure, Category="WH|Inf|Waves") int32 GetWaveTargetCount(int32 WaveIndex) const;
	static bool ShouldAdvanceWave(EWHInfWaveAdvanceType Mode, bool bClear, bool bTimer);
	UFUNCTION(BlueprintImplementableEvent) void OnCombatMusicChanged(bool bCombat);
	bool ValidateSettings(FString& Reason) const;
	bool SelectReward(FWHInfRewardStruct& Out) const;
	static int32 CountCompleted(const TArray<bool>& Completed, EWHInfClearedCountType Mode);
	void SubmitChoice(APlayerState* Player, int32 Id, EWHInfChoiceType Choice);
	void RecordMonsterDeath(AActor* Monster, int32 WaveIndex, bool bKilled);
	bool CanPlayerVote(const APlayerState* Player) const;
private:
	UFUNCTION() void OnRep_State();
	UFUNCTION() void OnRep_Lift();
	void FindParts();
	void ResolveChoice(EWHInfChoiceType Choice);
	void EvaluateVotes();
	void BeginCombat();
	void BeginWave();
	void SpawnPending();
	void SpawnVillagePending();
	TArray<UWHMonsterSpawnExitComponent*> GetVillageExits() const;
	void UpdateCompleted();
	void FinishCombat(bool bAbort = false);
	void FinishLanding();
	void MoveLift(float Target);
	void ApplyLift();
	bool ClearLandingArea();
	/** 감옥 하강 중에만 착지 구역을 플레이어(Pawn) 진입 불가로 막습니다. 서버·클라이언트 모두 복제된 State/LiftMotion으로 판단합니다. */
	void UpdateLandingBlocker();
	void UpdateLocalHUD();
	void SetLighting(bool bCombat);
	UFUNCTION() void HandleMonsterRegistered(AActor* Monster);
	TWeakObjectPtr<UWHRoomComponent> Room;
	TWeakObjectPtr<USceneComponent> LiftRoot;
	UPROPERTY(Transient) TObjectPtr<AWHInfChallengeCage> Cage;
	UPROPERTY(Transient) TObjectPtr<AWHInfChallengeChest> Chest;
	UPROPERTY(Transient) TObjectPtr<AWHRoomLightController> Lighting;
	UPROPERTY(ReplicatedUsing=OnRep_Lift) FWHInfLiftMotionStruct LiftMotion;
	UPROPERTY(Transient) TObjectPtr<UAudioComponent> LiftAudio;
	UPROPERTY(Transient) TObjectPtr<UBoxComponent> LandingBlocker;
	TMap<TWeakObjectPtr<APlayerState>, EWHInfChoiceType> Votes;
	TArray<TWeakObjectPtr<APlayerState>> Voters;
	TArray<TWeakObjectPtr<AActor>> SpawnedMonsters;
	TSet<TWeakObjectPtr<AActor>> DeathRecorded;
	TArray<int32> ExpectedCounts, SpawnedCounts, DefeatedCounts;
	TArray<bool> CompletedWaves, InvalidWaves;
	TArray<FName> PendingSpawners;
	TArray<FWHInfVillageSpawnRequest> PendingVillageSpawns;
	TMap<TWeakObjectPtr<UWHMonsterSpawnExitComponent>,float> NextVillageSpawnTimes;
	/** 움막 소환 몬스터를 스포너 이름별로 기록. 스포너의 MaxLivingMonsters를 움막 전체 합계로 지키는 데 사용합니다. */
	TMap<FName, TArray<TWeakObjectPtr<AActor>>> VillageMonstersBySpawner;
	TMap<TWeakObjectPtr<APlayerController>, TWeakObjectPtr<UWHInfChallengeHUDWidget>> LocalHUDs;
	int32 CurrentSpawningWave = INDEX_NONE;
	int32 SpawnAttempt = 0;
	int32 LastLandingSoundRevision = 0;
	float NextSpawnRetry = 0.f;
	float LastWaveTime = 0.f;
	float NextServerCheck = 0.f;
	float LastLocalStateTime = 0.f;
	bool bResultFrozen = false;
	bool bLandingStarted = false;
	bool bOwnCompletion = false;
	EWHInfChallengeStateType LastLocalState = EWHInfChallengeStateType::WaitingChoice;
};
