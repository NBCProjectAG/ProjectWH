#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "UObject/PrimaryAssetId.h"
#include "WHLoadingSubsystem.generated.h"

struct FTransitionRequest;
class AWHPlayerController;
class UWHFloorLoadingWidget;

DECLARE_DYNAMIC_DELEGATE(FWHOnLoadingScreenHiddenDelegate);

/** GMR payload: Message.Loading.Started / Message.Loading.Finished */
USTRUCT(BlueprintType)
struct PROJECTWH_API FWHLoadingMessageStruct
{
	GENERATED_BODY()

	/** 이동 목적지 (레벨 이름 또는 접속 주소) */
	UPROPERTY(BlueprintReadOnly, Category = "WH|Loading")
	FString Destination;

	/** Finished 전용: 프리로드가 타임아웃으로 강제 통과됐는지 */
	UPROPERTY(BlueprintReadOnly, Category = "WH|Loading")
	bool bPreloadTimedOut = false;
};

/**
 * UWHLoadingSubsystem
 * 프로젝트의 모든 레벨 이동 창구. AsyncTransitionScreen 플러그인(로딩화면/프리로드/피어 동기화)을 그대로 쓰고,
 * 플러그인이 모르는 프로젝트 사정만 여기서 채운다:
 *  - 목적지별로 AssetManager에서 미리 불러올 에셋 결정 (영웅은 고른 영웅만 + Game 번들)
 *  - 런(데디) 서버 접속 시 "내 로딩 끝" 서버 보고 / "전원 로딩 끝" 수신 -> 로딩화면 동시 해제
 *  - 로딩 시작/끝 GMR 발행
 */
UCLASS()
class PROJECTWH_API UWHLoadingSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	// DefaultGame.ini [/Script/Engine.AssetManagerSettings] PrimaryAssetTypesToScan과 이름이 일치해야 한다.
	static const FPrimaryAssetType AugmentTableAssetType;

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	/** 서버 연결 없는 로컬 레벨 이동 (MainMenu / Tutorial / Hub) */
	void OpenLevel(FName LevelName);

	/** 방장이 서버가 되어 이동 (Hub -> L_Lobby?listen) */
	void ServerTravel(const FString& URL);

	/**
	 * 다른 서버로 접속. bIsRunServer면 런 에셋을 프리로드하고, 파티 전원 로딩이 끝날 때까지 로딩화면을 유지한다.
	 * 런 서버 URL의 ?PartyHeroes=(로비가 붙임)로 파티원 영웅까지 미리 올린다.
	 */
	void ClientTravel(const FString& URL, bool bIsRunServer);

	/** 서버가 "파티 전원 로딩 완료"를 알려왔을 때 (AWHPlayerController::Client_NotifyAllPeersReady) */
	void NotifyAllPeersReady();

	/** 런 서버의 내 PlayerController가 도착했을 때 (AWHPlayerController::BeginPlay). 못 보낸 로딩 완료 보고가 있으면 이때 보낸다. */
	void NotifyLocalPlayerControllerReady(AWHPlayerController* PlayerController);

	/**
	 * 로딩화면이 떠 있으면 내려간 직후에, 이미 없으면 즉시 Callback을 실행한다.
	 * HUD 등 새 레벨의 UI는 BeginPlay에서 바로 만들지 말고 이걸로 만들 것 — 로딩화면 뒤에 미리 그려지는 걸 막는다.
	 * Message.Loading.Finished GMR 구독과 달리, 로딩이 BeginPlay보다 먼저 끝나버린 경우에도 놓치지 않는다.
	 */
	UFUNCTION(BlueprintCallable, Category = "WH|Loading")
	void RunAfterLoadingScreenHidden(FWHOnLoadingScreenHiddenDelegate Callback);

	UFUNCTION(BlueprintPure, Category = "WH|Loading")
	bool IsLoadingScreenActive() const;

	/** 지금 이동이 런 시작인가 (이어 하기 제외) — 레벨 로딩화면에 1층 카드를 보여줄지 */
	bool IsRunStartTransition() const;

	/** 지금(마지막) 이동 목적지 (레벨 이름 또는 접속 주소) — 레벨 로딩화면 카드 글씨를 고를 때 */
	const FString& GetCurrentDestination() const { return CurrentDestination; }

	/** 층 카드 위젯이 레벨 로딩화면으로 띄워졌을 때 자기를 알린다. 걷을 때 카드 퇴장 연출을 먼저 보여준다 */
	void SetLevelLoadingCard(UWHFloorLoadingWidget* Card);

private:
	/** 플러그인의 피어 게이트를 푼다 → MinDisplayDurationSeconds 뒤 로딩화면 제거 */
	void ReleasePeerGate();

	void BeginTransition(FTransitionRequest& Request, const FString& Destination, const TArray<FPrimaryAssetType>& PreloadTypes, const TArray<FPrimaryAssetId>& PreloadHeroIds);
	TArray<FPrimaryAssetId> GetPreloadHeroIdsForLevel(const FString& LevelName) const;
	TArray<FPrimaryAssetId> GetLocalHeroIds() const;

	UFUNCTION()
	void HandleTransitionBegan(const FTransitionRequest& Request);

	UFUNCTION()
	void HandleTransitionHidden();

	UFUNCTION()
	void HandlePreloadTimedOut();

	void HandleLocalReady();

	FString CurrentDestination;
	bool bCurrentRequiresPeerSync = false;
	bool bPreloadTimedOut = false;

	/** 로딩은 끝났는데 PlayerController가 아직 없어서 서버 보고를 못 한 상태 */
	bool bPendingLoadingReport = false;

	TArray<FWHOnLoadingScreenHiddenDelegate> PendingHiddenCallbacks;

	TWeakObjectPtr<UWHFloorLoadingWidget> LevelLoadingCard;
};
