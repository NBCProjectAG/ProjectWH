#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "WH/Interaction/WHBonfire.h"
#include "WHPlayerController.generated.h"

class ALevelSequenceActor;
class ULevelSequencePlayer;
class UWHInGameHUDWidget;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FWHOnMapVisibilityChangedDelegate, bool, bVisible);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FWHOnBonfireCutsceneDelegate, EWHBonfireCutsceneType, Type);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FWHOnQuickSlotMenuRequestedDelegate);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FWHOnQuickSlotItemUsedDelegate);

UCLASS()
class PROJECTWH_API AWHPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	AWHPlayerController();

	/** Requests opening/closing the full map UI (Sudden Attack style Tab hold) */
	UFUNCTION(BlueprintCallable, Category = "WH|Input")
	virtual void RequestSetMapVisibility(bool bVisible);

	/** Requests using the registered quickslot item (Q tap) */
	UFUNCTION(BlueprintCallable, Category = "WH|Input")
	virtual void RequestUseQuickSlot();

	/** Requests opening the quickslot item selection dropdown (Q hold >= threshold) */
	UFUNCTION(BlueprintCallable, Category = "WH|Input")
	virtual void RequestOpenQuickSlotMenu();

	UPROPERTY(BlueprintAssignable, Category = "WH|Input")
	FWHOnMapVisibilityChangedDelegate OnMapVisibilityChanged;

	UPROPERTY(BlueprintAssignable, Category = "WH|Input")
	FWHOnQuickSlotMenuRequestedDelegate OnQuickSlotMenuRequested;

	UPROPERTY(BlueprintAssignable, Category = "WH|Input")
	FWHOnQuickSlotItemUsedDelegate OnQuickSlotItemUsed;

	/** 이 클라이언트의 런 서버 맵 로딩이 끝났음 (UWHLoadingSubsystem이 자동 호출) */
	UFUNCTION(Server, Reliable)
	void Server_NotifyLoadingComplete();

	/** 파티 전원 로딩 완료 — 로딩화면을 걷어라 (AWHGameMode가 호출) */
	UFUNCTION(Client, Reliable)
	void Client_NotifyAllPeersReady();

	/** 관전 중 다음 살아있는 팀원으로 카메라 전환 (사망 상태에서 좌클릭, AWHCharacter::Input_BasicAttack) */
	UFUNCTION(Server, Reliable)
	void Server_SpectateNextTarget();

	/**
	 * 테스트용: Steam 로비 없이 런 서버로 바로 접속 (로비 전원 레디와 같은 경로 — 프리로드 + 파티 로딩 동기화).
	 * 콘솔: Debug_TravelToRunServer 127.0.0.1:7777?PartySize=2
	 */
	UFUNCTION(Exec, Category = "WH|Debug")
	void Debug_TravelToRunServer(const FString& URL);

	/**
	 * 화톳불 방 컷신 (UWHRunState_Bonfire가 호출). 이 클라 화면에서만 재생, 서버 진행은 멈추지 않는다.
	 * 시퀀스는 AWHBonfire의 ReviveSequence/CollapseSequence. 비어 있으면 아무것도 안 한다.
	 */
	UFUNCTION(Client, Reliable)
	void Client_PlayBonfireCutscene(EWHBonfireCutsceneType Type, AWHBonfire* Bonfire);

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

	UPROPERTY(EditDefaultsOnly, Category = "WH|UI")
	TSubclassOf<UWHInGameHUDWidget> InGameHUDWidgetClass;

private:
	UPROPERTY(Transient)
	TObjectPtr<UWHInGameHUDWidget> InGameHUDWidget;

	UFUNCTION()
	void HandleCutsceneFinished();

	UPROPERTY(Config)
	bool bShowReviveCutscene = true;

	UPROPERTY(Transient)
	TObjectPtr<ULevelSequencePlayer> CutscenePlayer;

	UPROPERTY(Transient)
	TObjectPtr<ALevelSequenceActor> CutsceneActor;

	EWHBonfireCutsceneType CurrentCutsceneType = EWHBonfireCutsceneType::Revive;
};
