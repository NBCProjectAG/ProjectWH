#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameMode.h"
#include "Flow/WHRunPhaseTypes.h"
#include "WHGameMode.generated.h"

class UWHRunStateBase;
class AWHCharacter;
class AWHBonfire;
class UWHDungeonConfigData;
class UWHHeroData;
class UWHRunSaveGame;
enum class EWHRunCheckpointType : uint8;

UCLASS()
class PROJECTWH_API AWHGameMode : public AGameMode
{
	GENERATED_BODY()

public:
	AWHGameMode();

	UFUNCTION(BlueprintCallable, Category = "RunPhase")
	void ChangeRunPhase(TSubclassOf<UWHRunStateBase> NewPhaseStateClass);

	// ── 외부 시스템 -> 런 FSM 입력 창구 (서버 전용) ──
	// 몬스터/포탈/컷신/레벨 담당 코드는 여기만 호출하면 된다. 현재 런 상태에 그대로 전달되고,
	// 전이 여부는 상태가 판단한다. GMR로 FSM을 직접 흔들지 않는다 (GAME_FLOW_ARCHITECTURE.md §3.1-4).

	/**
	 * 클라이언트가 맵 로딩을 끝냈음 (AWHPlayerController::Server_NotifyLoadingComplete가 자동 호출).
	 * 파티 전원이 모이면(또는 LoadWaitTimeoutSeconds 경과) 전 클라이언트 로딩화면을 동시에 걷고,
	 * 현재 런 상태에 OnAllPlayersLoaded를 전달한다 (Staging -> Exploration).
	 */
	void NotifyPlayerLoaded(APlayerController* Player);

	/**
	 * 전 클라이언트의 레벨 로딩화면을 걷는다 (한 번만). 보통 전원 로딩 완료 때 바로 걷지만,
	 * 그때 런 상태가 층을 만들고 있으면(HoldsLoadingScreen) 층 준비가 끝난 뒤 그 상태가 부른다.
	 */
	void ReleaseLoadingScreens();

	/** 플레이어 캐릭터 사망 (AWHCharacter::HandleDeath에서 자동 호출) */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "RunPhase|Notify")
	void NotifyPlayerDied(APlayerState* Player, APawn* DeadPawn);

	/** 보스 처치 (보스 사망 처리 쪽에서 호출) */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "RunPhase|Notify")
	void NotifyBossDefeated(AActor* Boss);

	/** 층 클리어 조건 충족 — 섬멸 완료 (스폰/웨이브 쪽에서 호출). 결투는 NotifyBossDefeated. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "RunPhase|Notify")
	void NotifyStageCleared();

	/** 화톳불 방이 시작됨 (UWHRoomProgression이 호출). 생존자면 층 클리어 → Bonfire. */
	void NotifyBonfireRoomEntered(APlayerState* Player, AWHBonfire* Bonfire);

	/** 새 층의 시작 방이 이 클라에 도착했음 (AWHPlayerController::Server_NotifyFloorReady가 자동 호출) */
	void NotifyFloorReady(APlayerController* Player, AActor* StartRoom);

	/** 화톳불 상호작용 (UWHBonfireComponent가 자동 호출). 휴식 + 증강 카드 + 포탈 열림. */
	void NotifyBonfireInteracted(APlayerState* Player);

	/** 포탈 상호작용 → 출발 투표 시작 (UWHBonfirePortalComponent가 자동 호출) */
	void NotifyPortalVoteRequested(APlayerState* Player);

	/** 출발 투표 찬반 (AWHPlayerState::Server_VotePortal이 자동 호출) */
	void NotifyPortalVote(APlayerState* Player, bool bAgree);

	/** 서버: 사망자 전원을 Anchor 근처에서 부활시킨다 (Bonfire 진입 시). Anchor가 없으면 쓰러진 자리. 부활한 인원 수를 돌려준다. */
	int32 RejoinDeadPlayers(const AActor* Anchor);

	int32 GetFloorsPerChapter() const { return FloorsPerChapter; }
	int32 GetTotalFloors() const;
	float GetBonfireMaxStaySeconds() const { return BonfireMaxStaySeconds; }
	float GetBonfireCollapseSeconds() const { return BonfireCollapseSeconds; }
	float GetPortalVoteCooldownSeconds() const { return PortalVoteCooldownSeconds; }
	int32 GetAugmentChoiceCount() const { return AugmentChoiceCount; }
	const UWHDungeonConfigData* GetDungeonConfig() const { return DungeonConfig; }
	float GetAugmentSelectSeconds() const { return AugmentSelectSeconds; }

	/** 관전 중인 플레이어의 카메라를 다음 살아있는 팀원으로 넘긴다 (AWHPlayerController::Server_SpectateNextTarget). 살아있으면 무시. */
	void CycleSpectateTarget(APlayerController* Spectator);

	/** 솔로 런: 지금 상태를 중단 저장에 쓴다 (체크포인트마다 런 상태가 호출). 파티 런에선 무시 */
	void SaveRunCheckpoint(EWHRunCheckpointType Checkpoint);

	/** 솔로 런: 런이 끝났으니(클리어/전멸) 중단 저장을 지운다 */
	void ClearRunCheckpoint();

	/** 이어 하기가 화톳불 체크포인트면 첫 층 생성 때 한 번만 true (UWHRunState_Floor가 시작 방 대신 화톳불 방에서 시작) */
	bool ConsumeResumeAtBonfire();

	/** 이어 하기(?Resume)로 열린 런인지 (1층 시작 보급처럼 첫 시작에만 주는 것을 거른다) */
	bool IsResumedRun() const { return bResumedRun; }

	/** 솔로 런인지 (?Solo, AWHLobbyGameMode가 혼자 출발할 때 붙인다) */
	virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;

	/** 이어 하기(?Resume)면 GameState에 저장된 시드/층을 넣는다 */
	virtual void InitGameState() override;

	/** 데디서버(런 서버)나 솔로 런(로컬)이면 런 FSM을 Staging부터 시작 */
	virtual void StartPlay() override;

	/** 데디서버: 다른 파티(로비가 붙인 ?Party=)가 이 서버를 쓰고 있으면 "Run.Busy"로 거절. 로비 쪽이 다음 서버로 간다 */
	virtual void PreLogin(const FString& Options, const FString& Address, const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage) override;

	/** 데디서버에서 마지막 플레이어가 나가면 맵을 재시작해 다음 파티를 Staging부터 받는다 */
	virtual void Logout(AController* Exiting) override;

	virtual FString InitNewPlayer(APlayerController* NewPlayerController, const FUniqueNetIdRepl& UniqueId, const FString& Options, const FString& Portal = TEXT("")) override;

	/** 영웅 정의(Game 번들)가 로드되기 전에는 스폰하지 않는다. 로드가 끝나면 HandleHeroLoaded가 스폰. */
	virtual bool PlayerCanRestart_Implementation(APlayerController* Player) override;
	virtual UClass* GetDefaultPawnClassForController_Implementation(AController* InController) override;
	/** 폰이 클라에 처음 복제될 때 영웅 정의가 같이 가도록, 스폰을 마치기 전에 넣는다 */
	virtual APawn* SpawnDefaultPawnAtTransform_Implementation(AController* NewPlayer, const FTransform& SpawnTransform) override;
	/** 이어 하기: 폰을 받은 직후 저장된 플레이어 상태(아이템/증강/체력 ...)를 넣는다 */
	virtual void FinishRestartPlayer(AController* NewPlayer, const FRotator& StartRotation) override;
	virtual void HandleMatchHasStarted() override;

protected:
	/** 누가 로딩에 실패해도 나머지가 로딩화면에 갇히지 않도록, 첫 접속부터 이 시간이 지나면 강제로 출발 */
	UPROPERTY(EditDefaultsOnly, Category = "RunPhase|Loading")
	float LoadWaitTimeoutSeconds = 30.0f;

	/** 재합류 시 기준 팀원 뒤로 떨어뜨릴 거리 */
	UPROPERTY(EditDefaultsOnly, Category = "RunPhase|Spectate")
	float RejoinOffsetDistance = 150.0f;

	/** 관전 대상이 바뀔 때 카메라 블렌드 시간 */
	UPROPERTY(EditDefaultsOnly, Category = "RunPhase|Spectate")
	float SpectateBlendSeconds = 0.5f;

	/** 한 장의 층 수. 장의 마지막 층은 결투(보스전) 고정. 데모 = 3 */
	UPROPERTY(EditDefaultsOnly, Category = "RunPhase|Floor", meta = (ClampMin = "1"))
	int32 FloorsPerChapter = 3;

	/** 층 생성 공통 설정 (/Game/WH/PCG/Data/DA_WHDungeonConfig). 비우면 층을 생성하지 않는다(테스트 맵) */
	UPROPERTY(EditDefaultsOnly, Category = "RunPhase|Floor")
	TObjectPtr<UWHDungeonConfigData> DungeonConfig;

	/** DungeonConfig의 Chapters가 비어 있을 때만 사용하는 기존 장 수. */
	UPROPERTY(EditDefaultsOnly, Category = "RunPhase|Floor", meta = (ClampMin = "1"))
	int32 ChapterCount = 1;

	/** 화톳불 방에 머물 수 있는 최대 시간. 지나면 붕괴 후 강제로 다음 층 */
	UPROPERTY(EditDefaultsOnly, Category = "RunPhase|Bonfire", meta = (ClampMin = "10"))
	float BonfireMaxStaySeconds = 300.0f;

	/** 붕괴 연출 시간 (이 시간 뒤 실제로 다음 층) */
	UPROPERTY(EditDefaultsOnly, Category = "RunPhase|Bonfire", meta = (ClampMin = "0"))
	float BonfireCollapseSeconds = 5.0f;

	/** 반대로 끝난 출발 투표를 다시 제안할 수 있을 때까지 (투표 연타 방지) */
	UPROPERTY(EditDefaultsOnly, Category = "RunPhase|Bonfire", meta = (ClampMin = "0"))
	float PortalVoteCooldownSeconds = 10.0f;

	/** 화톳불 증강 후보 수 */
	UPROPERTY(EditDefaultsOnly, Category = "RunPhase|Bonfire", meta = (ClampMin = "1"))
	int32 AugmentChoiceCount = 3;

	/** 증강 카드를 연 뒤 고를 수 있는 시간. 지나면 후보 중 무작위 */
	UPROPERTY(EditDefaultsOnly, Category = "RunPhase|Bonfire", meta = (ClampMin = "1"))
	float AugmentSelectSeconds = 30.0f;

	/** false면 데디서버에서도 런(층 생성/페이즈)을 시작하지 않는다. 테스트 맵 전용 게임모드에서 끈다 */
	UPROPERTY(EditDefaultsOnly, Category = "RunPhase")
	bool bStartRunFlow = true;

private:
	/** 이 플레이어의 영웅 정의. Game 번들까지 로드됐을 때만, 아니면 null */
	const UWHHeroData* GetLoadedHeroData(const AController* Controller) const;
	void HandleHeroLoaded(TWeakObjectPtr<APlayerController> Player);

	UWHRunStateBase* GetCurrentRunState() const;
	void HandleAllPlayersLoaded();

	/** 사망자는 살아있는 팀원을, 생존자는 자기 캐릭터를 보도록 카메라 대상을 맞춘다 */
	void UpdateSpectatorViewTargets();

	/** 살아있는 플레이어 캐릭터 (접속 순서) */
	TArray<AWHCharacter*> GetAliveCharacters() const;

	/** 지금 보고 있는(블렌드 중이면 가고 있는) 대상 */
	static AActor* GetSpectateTarget(const APlayerController* Spectator);

	/** 솔로 런: 데디서버 없이 이 머신에서 혼자 (허브 등 같은 GameMode를 쓰는 로컬 레벨과 구분) */
	bool bSoloRun = false;

	/** 이어 하기(?Resume)로 열린 솔로 런의 저장. 플레이어 상태를 넣고 나면 비운다 (그 전엔 체크포인트 저장을 막는다) */
	UPROPERTY(Transient)
	TObjectPtr<UWHRunSaveGame> ResumeSave;

	bool bResumeAtBonfire = false;

	bool bResumedRun = false;

	/** 이어 하기: 폰과 컴포넌트가 준비된 플레이어에 저장된 상태를 넣고 ResumeSave를 비운다 */
	void RestoreResumedPlayer(AController* NewPlayer);

	/** 로비가 ClientTravel URL에 붙여 보낸 ?PartySize=N. 없으면(에디터 직접 실행 등) 현재 접속 인원 기준. */
	int32 ExpectedPartySize = 0;
	TSet<TWeakObjectPtr<APlayerController>> LoadedPlayers;
	bool bAllPlayersLoaded = false;
	FTimerHandle LoadWaitTimeoutHandle;

	/** 이 서버를 쓰는 파티. 첫 접속 시도 때 정해지고, 맵 재시작(마지막 플레이어 퇴장) 때 풀린다 */
	TOptional<FString> ReservedParty;
	FTimerHandle ReservationCheckHandle;
	bool bLoadingScreensReleased = false;

	/** 예약만 하고 아무도 들어오지 못했으면(접속 실패) 예약을 푼다 */
	void CheckReservation();
};
