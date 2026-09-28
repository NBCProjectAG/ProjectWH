#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameMode.h"
#include "Flow/WHRunPhaseTypes.h"
#include "WHGameMode.generated.h"

class UWHRunStateBase;
class AWHCharacter;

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

	/** 플레이어 캐릭터 사망 (AWHCharacter::HandleDeath에서 자동 호출) */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "RunPhase|Notify")
	void NotifyPlayerDied(APlayerState* Player, APawn* DeadPawn);

	/** 보스 처치 (보스 사망 처리 쪽에서 호출) */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "RunPhase|Notify")
	void NotifyBossDefeated(AActor* Boss);

	/** 플레이어가 포탈에 진입 (포탈 액터에서 호출) */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "RunPhase|Notify")
	void NotifyPortalEntered(APlayerState* Player);

	/** 컷신 재생 종료 (시퀀서 재생 완료 쪽에서 호출) */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "RunPhase|Notify")
	void NotifyCutsceneFinished();

	/** 스테이지 클리어 조건 충족 — Stage1 탐색 완료 / Stage2 섬멸 완료 (스폰/웨이브 쪽에서 호출) */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "RunPhase|Notify")
	void NotifyStageCleared();

	/** 관전 중인 플레이어의 카메라를 다음 살아있는 팀원으로 넘긴다 (AWHPlayerController::Server_SpectateNextTarget). 살아있으면 무시. */
	void CycleSpectateTarget(APlayerController* Spectator);

	/** 데디서버(런 서버)면 런 FSM을 Staging부터 시작 */
	virtual void StartPlay() override;

	/** 데디서버에서 마지막 플레이어가 나가면 맵을 재시작해 다음 파티를 Staging부터 받는다 */
	virtual void Logout(AController* Exiting) override;

	virtual FString InitNewPlayer(APlayerController* NewPlayerController, const FUniqueNetIdRepl& UniqueId, const FString& Options, const FString& Portal = TEXT("")) override;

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

private:
	UWHRunStateBase* GetCurrentRunState() const;
	void HandleAllPlayersLoaded();

	/** 다음 페이즈로 넘어가면 관전 중인 사망자를 부활시킨다 (GAME_FLOW.md §1 Spectate -> Rejoin) */
	UFUNCTION()
	void HandleRunPhaseChanged(EWHRunPhaseType NewPhase, EWHRunPhaseType PreviousPhase);

	/** 사망자를 살아있는 팀원 곁으로 부활시킨다 */
	void RejoinDeadPlayers();

	/** 사망자는 살아있는 팀원을, 생존자는 자기 캐릭터를 보도록 카메라 대상을 맞춘다 */
	void UpdateSpectatorViewTargets();

	/** 살아있는 플레이어 캐릭터 (접속 순서) */
	TArray<AWHCharacter*> GetAliveCharacters() const;

	/** 지금 보고 있는(블렌드 중이면 가고 있는) 대상 */
	static AActor* GetSpectateTarget(const APlayerController* Spectator);

	/** 로비가 ClientTravel URL에 붙여 보낸 ?PartySize=N. 없으면(에디터 직접 실행 등) 현재 접속 인원 기준. */
	int32 ExpectedPartySize = 0;
	TSet<TWeakObjectPtr<APlayerController>> LoadedPlayers;
	bool bAllPlayersLoaded = false;
	FTimerHandle LoadWaitTimeoutHandle;
};
