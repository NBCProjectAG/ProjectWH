#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "WH/Combat/WHDamageTypes.h"
#include "WH/Interaction/WHBonfire.h"
#include "WH/Record/WHRecordTypes.h"
#include "WH/Tutorial/WHTutorialTypes.h"
#include "WHPlayerController.generated.h"

class ALevelSequenceActor;
class AWHHubEnvironmentTransition;
class ULevelSequencePlayer;

/** 맞는 소리 한 종류의 올려 쥔 소리들 (WH Combat HitSounds 또는 기본 HitDealtSound) */
USTRUCT()
struct FWHLoadedHitSoundsStruct
{
	GENERATED_BODY()

	UPROPERTY(Transient)
	TArray<TObjectPtr<class USoundBase>> Sounds;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FWHOnBonfireCutsceneDelegate, EWHBonfireCutsceneType, Type);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FWHOnQuickSlotMenuRequestedDelegate);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FWHOnQuickSlotItemUsedDelegate);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FWHOnQuickSlotNextRequestedDelegate);

UCLASS()
class PROJECTWH_API AWHPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	AWHPlayerController();

	/** Requests using the registered quickslot item (Q tap) */
	UFUNCTION(BlueprintCallable, Category = "WH|Input")
	virtual void RequestUseQuickSlot();

	/** Requests opening the quickslot item selection dropdown (Q hold >= threshold) */
	UFUNCTION(BlueprintCallable, Category = "WH|Input")
	virtual void RequestOpenQuickSlotMenu();

	/** Requests selecting the next registered quickslot (E) */
	UFUNCTION(BlueprintCallable, Category = "WH|Input")
	virtual void RequestNextQuickSlot();
	UPROPERTY(BlueprintAssignable, Category = "WH|Input")
	FWHOnQuickSlotMenuRequestedDelegate OnQuickSlotMenuRequested;

	UPROPERTY(BlueprintAssignable, Category = "WH|Input")
	FWHOnQuickSlotItemUsedDelegate OnQuickSlotItemUsed;

	UPROPERTY(BlueprintAssignable, Category = "WH|Input")
	FWHOnQuickSlotNextRequestedDelegate OnQuickSlotNextRequested;

	/** 이 클라이언트의 런 서버 맵 로딩이 끝났음 (UWHLoadingSubsystem이 자동 호출) */
	UFUNCTION(Server, Reliable)
	void Server_NotifyLoadingComplete();

	/** 파티 전원 로딩 완료 — 로딩화면을 걷어라 (AWHGameMode가 호출) */
	UFUNCTION(Client, Reliable)
	void Client_NotifyAllPeersReady();

	/** ESC 메뉴 "등반 포기": 솔로 중단 저장을 지운다 (이어서 클라가 허브로 나간다. 기록은 중단 판으로 남는다) */
	UFUNCTION(Server, Reliable)
	void Server_AbandonRun();

	/** 관전 중 다음 살아있는 팀원으로 카메라 전환 (사망 상태에서 좌클릭, AWHCharacter::Input_BasicAttack) */
	UFUNCTION(Server, Reliable)
	void Server_SpectateNextTarget();

	/**
	 * 테스트용: Steam 로비 없이 런 서버로 바로 접속 (로비 전원 레디와 같은 경로 — 프리로드 + 파티 로딩 동기화).
	 * 콘솔: Debug_TravelToRunServer 127.0.0.1:7777?PartySize=2
	 * |로 여러 서버를 주면 로비처럼 앞에서부터 시도한다 (쉼표는 -ExecCmds 구분자라 못 씀): 127.0.0.1:7777?Party=A|127.0.0.1:7778?Party=A
	 */
	UFUNCTION(Exec, Category = "WH|Debug")
	void Debug_TravelToRunServer(const FString& URL);

	/** 테스트용: 솔로 중단 저장을 이어 한다 (허브 비석 UI 전까지). 콘솔: Debug_ResumeRun */
	UFUNCTION(Exec, Category = "WH|Debug")
	void Debug_ResumeRun();

	/**
	 * 화톳불 방 컷신 (UWHRunState_Bonfire가 호출). 이 클라 화면에서만 재생, 서버 진행은 멈추지 않는다.
	 * 시퀀스는 AWHBonfire의 ReviveSequence/CollapseSequence. 비어 있으면 아무것도 안 한다.
	 */
	UFUNCTION(Client, Reliable)
	void Client_PlayBonfireCutscene(EWHBonfireCutsceneType Type, AWHBonfire* Bonfire);

	/** 판 종료 결과 패킷 (UWHRunRecordComponent). 로컬 기록 서브시스템이 받아 저장하고 결과 화면 데이터를 만든다 */
	UFUNCTION(Client, Reliable)
	void Client_ReceiveRunResult(const FWHRunResultStruct& Result);

	/** 허브 기록 보관소 NPC와 상호작용 → 이 화면에 기록 보관소 창 (Message.Record.ArchiveOpened) */
	UFUNCTION(Client, Reliable)
	void Client_OpenRecordArchive(AActor* Keeper);

	/** 허브 파티 오브젝트와 상호작용 → 이 화면에 파티 창 (방 목록 / 만들기 / 참가) (Message.Party.BoardOpened) */
	UFUNCTION(Client, Reliable)
	void Client_OpenPartyBoard();

	UFUNCTION(Client, Reliable)
	void Client_BeginHubEnvironmentFade(AWHHubEnvironmentTransition* Transition, uint32 Sequence, bool bRuined);

	UFUNCTION(Server, Reliable)
	void Server_ConfirmHubEnvironmentFade(AWHHubEnvironmentTransition* Transition, uint32 Sequence);

	UFUNCTION(Client, Reliable)
	void Client_RevealHubEnvironment(AWHHubEnvironmentTransition* Transition, uint32 Sequence, bool bRuined);

	UFUNCTION(Server, Reliable)
	void Server_ConfirmHubEnvironmentReady(AWHHubEnvironmentTransition* Transition, uint32 Sequence);

	/** 층 이동 로딩화면 덮기 / 걷기 (UWHRunState_Floor가 층 생성 시작·완료 때 호출). 이 클라 화면에서만 */
	UFUNCTION(Client, Reliable)
	void Client_ShowFloorLoading(int32 Floor, const FText& RegionName, const FText& Lore);

	UFUNCTION(Client, Reliable)
	void Client_HideFloorLoading();

	/** 층 전환 포탈 컷신 (UWHRunState_Floor가 호출). Origin 위치/회전을 원점으로 재생. */
	UFUNCTION(Client, Reliable)
	void Client_PlayCutscene(EWHBonfireCutsceneType Type, const TSoftObjectPtr<ULevelSequence>& Sequence, const FTransform& Origin);

	/**
	 * 머리 위 전투 숫자 (UWHCharacterAttributeSet). 연출이라 Unreliable. 받으면 Message.Combat.TextShown으로 UI에 넘긴다.
	 * 내가 입힌 피해면 HitSoundTag(타격 표 줄의 맞는 소리 종류, 비면 기본) 소리를 낸다
	 */
	UFUNCTION(Client, Unreliable)
	void Client_ShowCombatText(FVector_NetQuantize Location, int32 Amount, EWHCombatTextType Type, FGameplayTag HitSoundTag);

	/** 튜토리얼 진행 (AWHTutorialGameMode). 받으면 저장해 두고 Message.Tutorial.ProgressChanged로 UI에 넘긴다 */
	UFUNCTION(Client, Reliable)
	void Client_UpdateTutorialProgress(const FWHTutorialProgressStruct& Progress);

	/** 마지막으로 받은 튜토리얼 진행 (위젯이 늦게 만들어졌을 때 처음 상태를 읽는다). 튜토리얼이 아니면 IsValid() false */
	const FWHTutorialProgressStruct& GetTutorialProgress() const { return TutorialProgress; }

	/**
	 * 서버: 새 층의 시작 방을 이 클라에 알린다 (UWHRunState_Floor). 그 방 액터가 이 클라에 실제로 복제되면
	 * OnRep이 Server_NotifyFloorReady를 보내고, 서버는 전원이 받은 뒤에 플레이어를 시작 방으로 옮긴다.
	 */
	void SetFloorStartRoom(AActor* StartRoom);

	/** 서버가 이 플레이어가 볼 방을 지정한다. 횃불 이펙트는 소유 클라이언트에서만 켠다. */
	void SetActiveTorchRoom(AActor* Room);
	AActor* GetActiveTorchRoom() const { return ActiveTorchRoom; }
	void MarkCandelabraRoomStarted(AActor* Room);
	AActor* GetStartedCandelabraRoom() const { return StartedCandelabraRoom; }

	UFUNCTION(Server, Reliable)
	void Server_NotifyFloorReady(AActor* StartRoom);

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** 재생 중인 컷신 건너뛰기 (UI 건너뛰기 버튼) */
	UFUNCTION(BlueprintCallable, Category = "WH|Cutscene")
	void SkipCutscene();

	UFUNCTION(BlueprintPure, Category = "WH|Cutscene")
	bool IsPlayingCutscene() const { return CutscenePlayer != nullptr; }

	/** 컷신 시작/끝 — UI가 건너뛰기 버튼 표시/숨김에 쓴다 */
	UPROPERTY(BlueprintAssignable, Category = "WH|Cutscene")
	FWHOnBonfireCutsceneDelegate OnCutsceneStarted;

	UPROPERTY(BlueprintAssignable, Category = "WH|Cutscene")
	FWHOnBonfireCutsceneDelegate OnCutsceneFinished;

	/** 옵션 "동료 부활 컷신 보기". 끄면 화면 전환 없이 제자리 역 디졸브만. 로컬 설정 파일에 저장된다. */
	UFUNCTION(BlueprintCallable, Category = "WH|Option")
	void SetShowReviveCutscene(bool bShow);

	UFUNCTION(BlueprintPure, Category = "WH|Option")
	bool GetShowReviveCutscene() const { return bShowReviveCutscene; }

protected:
	virtual void BeginPlay() override;
	virtual void SetupInputComponent() override;

	/** 로딩화면(레벨 이동·층 이동)이 떠 있는 동안은 입력을 아무 데도 보내지 않는다 (캐릭터·컨트롤러 모두) */
	virtual void BuildInputStack(TArray<UInputComponent*>& InputStack) override;

	/** 폰을 새로 잡으면 캐릭터가 입력 매핑을 전부 지운다 (AWHCharacter::PawnClientRestart) → 튜토리얼 매핑을 다시 붙인다 */
	virtual void ClientRestart_Implementation(APawn* NewPawn) override;

	/** 유물 보관함 창 여닫기 (기본 IA_Inventory = I) */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Input")
	TObjectPtr<class UInputAction> RelicStorageAction;

	void ToggleRelicStorage();

	/** 캐릭터 정보 창 여닫기 (WH UI 설정 → Character Info → ToggleAction, 기본 U) */
	void ToggleCharacterInfo();

public:
	/** 창이 떠 있으면 게임 입력이 막히니, 창이 받은 키가 창 여닫기 키면 여기서 해당 창을 여닫는다 */
	bool ToggleWindowByKey(const FKey& Key);

private:
	/** 튜토리얼 나가기 입력 (WH UI 설정 → Tutorial). 진행을 받을 때·폰을 새로 잡을 때 매핑이 없으면 붙인다. 액션 연결은 한 번만 */
	void AddTutorialInput();
	void RequestFinishTutorial();

	UFUNCTION(Server, Reliable)
	void Server_RequestFinishTutorial();

	FWHTutorialProgressStruct TutorialProgress;
	bool bTutorialExitBound = false;

	/** 맞는 소리 종류별로 처음 맞혔을 때 올려 쥔다 (빈 태그 = 기본 소리) */
	UPROPERTY(Transient)
	TMap<FGameplayTag, FWHLoadedHitSoundsStruct> LoadedHitSounds;

	void PlayCutscene(EWHBonfireCutsceneType Type, ULevelSequence* Sequence, const FTransform& Origin);

	UFUNCTION()
	void HandleCutsceneFinished();

	/** 참조가 이 클라에서 풀리는 순간(= 방 액터 도착) 호출된다 — 방이 아직 없으면 null이라 무시 */
	UFUNCTION()
	void OnRep_FloorStartRoom();

	UFUNCTION()
	void OnRep_ActiveTorchRoom();

	UFUNCTION()
	void OnRep_StartedCandelabraRoom();

	UPROPERTY(ReplicatedUsing = OnRep_FloorStartRoom)
	TObjectPtr<AActor> FloorStartRoom;

	UPROPERTY(ReplicatedUsing = OnRep_ActiveTorchRoom)
	TObjectPtr<AActor> ActiveTorchRoom;

	UPROPERTY(ReplicatedUsing = OnRep_StartedCandelabraRoom)
	TObjectPtr<AActor> StartedCandelabraRoom;

	TWeakObjectPtr<AActor> LocallyActiveTorchRoom;

	UPROPERTY(Config)
	bool bShowReviveCutscene = true;

	UPROPERTY(Transient)
	TObjectPtr<ULevelSequencePlayer> CutscenePlayer;

	UPROPERTY(Transient)
	TObjectPtr<ALevelSequenceActor> CutsceneActor;

	EWHBonfireCutsceneType CurrentCutsceneType = EWHBonfireCutsceneType::Revive;
};
