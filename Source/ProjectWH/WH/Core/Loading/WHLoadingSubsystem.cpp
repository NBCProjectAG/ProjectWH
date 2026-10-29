#include "WHLoadingSubsystem.h"
#include "TransitionScreenSubsystem.h"
#include "TransitionScreenMultiplayerSubsystem.h"
#include "TransitionScreenTypes.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/PackageName.h"
#include "WH/Core/WHPlayerController.h"
#include "WH/Core/Message/WHMessageTags.h"
#include "WH/Core/Flow/WHFrontendFlowSubsystem.h"
#include "WH/Characters/WHHeroData.h"
#include "WH/UI/InGame/WHFloorLoadingWidget.h"

const FPrimaryAssetType UWHLoadingSubsystem::AugmentTableAssetType(TEXT("WHAugmentTable"));

void UWHLoadingSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	Collection.InitializeDependency<UTransitionScreenSubsystem>();
	Collection.InitializeDependency<UTransitionScreenMultiplayerSubsystem>();

	if (UTransitionScreenSubsystem* Transition = GetGameInstance()->GetSubsystem<UTransitionScreenSubsystem>())
	{
		Transition->OnTransitionBegan.AddDynamic(this, &UWHLoadingSubsystem::HandleTransitionBegan);
		Transition->OnTransitionScreenHidden.AddDynamic(this, &UWHLoadingSubsystem::HandleTransitionHidden);
		Transition->OnTransitionPreloadTimedOut.AddDynamic(this, &UWHLoadingSubsystem::HandlePreloadTimedOut);
		Transition->OnLocalWarmupAndAssetsReady.AddUObject(this, &UWHLoadingSubsystem::HandleLocalReady);
	}
}

void UWHLoadingSubsystem::OpenLevel(FName LevelName)
{
	const FString LevelString = LevelName.ToString();

	// 레벨 이동은 항상 여기서 직접 한다 (bPerformLocalOpenLevel=false). 로딩화면 요청이 무시되는 상황에서도
	// 이동 자체는 반드시 일어나야 하기 때문 — 플러그인의 로드 완료 감지는 어떤 레벨 로드든 반응하므로 그대로 동작.
	FTransitionRequest Request;
	Request.bPerformLocalOpenLevel = false;
	BeginTransition(Request, LevelString, {}, GetPreloadHeroIdsForLevel(FPackageName::GetShortName(LevelString)));

	// 패키지 경로를 가정하지 않고 단축 이름도 받아서 엔진의 기본 맵 탐색에 맡긴다
	UGameplayStatics::OpenLevel(this, LevelName);
}

void UWHLoadingSubsystem::ServerTravel(const FString& URL)
{
	UWorld* World = GetGameInstance()->GetWorld();
	if (!World)
	{
		return;
	}

	FString MapPath;
	FString Options;
	if (!URL.Split(TEXT("?"), &MapPath, &Options))
	{
		MapPath = URL;
	}

	// 레벨 로드는 엔진 ServerTravel이 하므로 플러그인은 로딩화면/프리로드/로드 완료 감지만 담당
	FTransitionRequest Request;
	Request.bPerformLocalOpenLevel = false;
	BeginTransition(Request, MapPath, {}, GetPreloadHeroIdsForLevel(FPackageName::GetShortName(MapPath)));

	World->ServerTravel(URL);
}

void UWHLoadingSubsystem::ClientTravel(const FString& URL, bool bIsRunServer)
{
	APlayerController* PC = GetGameInstance()->GetFirstLocalPlayerController();
	if (!PC)
	{
		UE_LOG(LogTemp, Error, TEXT("[WHLoadingSubsystem] ClientTravel(%s) failed: no local PlayerController"), *URL);
		return;
	}

	FTransitionRequest Request;
	Request.bPerformLocalOpenLevel = false;
	Request.bRequiresPeerSync = bIsRunServer;

	TArray<FPrimaryAssetType> PreloadTypes;
	TArray<FPrimaryAssetId> PreloadHeroIds;
	if (bIsRunServer)
	{
		PreloadTypes = { AugmentTableAssetType };

		// 파티원 화면에도 각자의 영웅이 나오므로 내 영웅만이 아니라 파티 전원 것. 없으면(디버그 이동) 내 영웅만.
		FString Address;
		FString Options;
		URL.Split(TEXT("?"), &Address, &Options);
		TArray<FString> HeroNames;
		UGameplayStatics::ParseOption(TEXT("?") + Options, TEXT("PartyHeroes")).ParseIntoArray(HeroNames, TEXT(","));
		for (const FString& HeroName : HeroNames)
		{
			PreloadHeroIds.AddUnique(UWHHeroData::MakeValidHeroId(HeroName));
		}
		if (PreloadHeroIds.IsEmpty())
		{
			PreloadHeroIds = GetLocalHeroIds();
		}
	}
	BeginTransition(Request, URL, PreloadTypes, PreloadHeroIds);

	PC->ClientTravel(URL, ETravelType::TRAVEL_Absolute);
}

void UWHLoadingSubsystem::NotifyAllPeersReady()
{
	// 층 카드가 레벨 로딩화면이면 등장 연출이 끝나고 퇴장을 시작할 때 게이트를 푼다.
	// 플러그인은 그 뒤 MinDisplayDurationSeconds(1.5초)만큼 더 붙잡고 위젯을 지우므로, 퇴장(0.9초)이 끝까지 보인다.
	UWHFloorLoadingWidget* Card = LevelLoadingCard.Get();
	LevelLoadingCard.Reset();
	if (Card && Card->IsWaitingForOutro())
	{
		Card->OnOutroStarted.AddWeakLambda(this, [this]() { ReleasePeerGate(); });
		Card->RequestOutro();
		return;
	}
	ReleasePeerGate();
}

void UWHLoadingSubsystem::ReleasePeerGate()
{
	if (UTransitionScreenMultiplayerSubsystem* Multiplayer = GetGameInstance()->GetSubsystem<UTransitionScreenMultiplayerSubsystem>())
	{
		Multiplayer->NotifyAllPeersReady();
	}
}

void UWHLoadingSubsystem::SetLevelLoadingCard(UWHFloorLoadingWidget* Card)
{
	LevelLoadingCard = Card;
}

bool UWHLoadingSubsystem::IsRunStartTransition() const
{
	return bCurrentRequiresPeerSync && !CurrentDestination.Contains(TEXT("?Resume"));
}

void UWHLoadingSubsystem::BeginTransition(FTransitionRequest& Request, const FString& Destination, const TArray<FPrimaryAssetType>& PreloadTypes, const TArray<FPrimaryAssetId>& PreloadHeroIds)
{
	UTransitionScreenSubsystem* Transition = GetGameInstance()->GetSubsystem<UTransitionScreenSubsystem>();
	if (!Transition)
	{
		return;
	}

	// 이전 전환이 아직 안 끝났으면 플러그인이 새 요청을 무시한다. 흔한 원인은 런 서버 접속 실패로
	// "전원 로딩 완료"를 영원히 못 받는 피어 게이트 — 풀어줘서 다음 전환부터는 정상 동작하게 한다.
	// 이번 이동은 로딩화면 없이 진행된다.
	if (IsLoadingScreenActive())
	{
		UE_LOG(LogTemp, Warning, TEXT("[WHLoadingSubsystem] Transition to '%s' skipped: previous transition still active (state=%s)"),
			*Destination, *UEnum::GetValueAsString(Transition->GetCurrentState()));
		if (bCurrentRequiresPeerSync)
		{
			ReleasePeerGate();
		}
		return;
	}

	CurrentDestination = Destination;
	bCurrentRequiresPeerSync = Request.bRequiresPeerSync;
	bPendingLoadingReport = false;
	Request.AssetTypesToPreload = PreloadTypes;
	Request.AssetIdsToPreload = PreloadHeroIds;
	Request.PreloadBundles = { UWHHeroData::GameBundle };

	UE_LOG(LogTemp, Log, TEXT("[WHLoadingSubsystem] Transition to '%s' (preload %d types, %d heroes, peer sync %s)"),
		*Destination, PreloadTypes.Num(), PreloadHeroIds.Num(), Request.bRequiresPeerSync ? TEXT("on") : TEXT("off"));
	Transition->RequestTransition(Request);
}

TArray<FPrimaryAssetId> UWHLoadingSubsystem::GetPreloadHeroIdsForLevel(const FString& LevelName) const
{
	// 캐릭터를 직접 조작하는 로컬 레벨만 내 영웅을 미리 올린다. 메인메뉴/로비는 UI뿐이라 없음.
	// 런 서버 접속(ClientTravel bIsRunServer)은 레벨 이름을 모르므로 ClientTravel에서 따로 지정한다.
	if (LevelName == TEXT("L_Tutorial") || LevelName == TEXT("L_Hub"))
	{
		return GetLocalHeroIds();
	}
	return {};
}

TArray<FPrimaryAssetId> UWHLoadingSubsystem::GetLocalHeroIds() const
{
	const UWHFrontendFlowSubsystem* FrontendFlow = GetGameInstance()->GetSubsystem<UWHFrontendFlowSubsystem>();
	const FPrimaryAssetId HeroId = FrontendFlow ? FrontendFlow->GetSelectedHeroId() : FPrimaryAssetId();
	if (!HeroId.IsValid())
	{
		return {};
	}
	return { HeroId };
}

void UWHLoadingSubsystem::HandleTransitionBegan(const FTransitionRequest& Request)
{
	bPreloadTimedOut = false;

	FWHLoadingMessageStruct Message;
	Message.Destination = CurrentDestination;
	WHMessageTags::Broadcast(this, WHMessageTags::Loading_Started, Message);
}

void UWHLoadingSubsystem::HandleTransitionHidden()
{
	LevelLoadingCard.Reset();

	FWHLoadingMessageStruct Message;
	Message.Destination = CurrentDestination;
	Message.bPreloadTimedOut = bPreloadTimedOut;
	WHMessageTags::Broadcast(this, WHMessageTags::Loading_Finished, Message);

	// 실행 중 콜백이 다시 등록할 수 있으므로 목록을 먼저 떼어낸 뒤 실행
	const TArray<FWHOnLoadingScreenHiddenDelegate> Callbacks = MoveTemp(PendingHiddenCallbacks);
	PendingHiddenCallbacks.Reset();
	for (const FWHOnLoadingScreenHiddenDelegate& Callback : Callbacks)
	{
		// 등록한 객체가 트래블로 사라졌으면 ExecuteIfBound가 알아서 건너뛴다
		Callback.ExecuteIfBound();
	}
}

void UWHLoadingSubsystem::RunAfterLoadingScreenHidden(FWHOnLoadingScreenHiddenDelegate Callback)
{
	if (IsLoadingScreenActive())
	{
		PendingHiddenCallbacks.Add(Callback);
	}
	else
	{
		Callback.ExecuteIfBound();
	}
}

bool UWHLoadingSubsystem::IsLoadingScreenActive() const
{
	const UTransitionScreenSubsystem* Transition = GetGameInstance()->GetSubsystem<UTransitionScreenSubsystem>();
	if (!Transition)
	{
		return false;
	}

	const ETransitionScreenStateType State = Transition->GetCurrentState();
	return State != ETransitionScreenStateType::Idle && State != ETransitionScreenStateType::Hidden;
}

void UWHLoadingSubsystem::HandlePreloadTimedOut()
{
	bPreloadTimedOut = true;
}

void UWHLoadingSubsystem::HandleLocalReady()
{
	if (!bCurrentRequiresPeerSync)
	{
		return;
	}

	// 내 쪽 로딩은 끝났다 — 서버에 보고하고, 파티 전원이 끝날 때까지 로딩화면은 피어 게이트에서 대기.
	// 맵이 빨리 뜨면 서버의 PlayerController가 아직 복제되기 전일 수 있다 — 그땐 PC가 도착할 때 보낸다.
	if (AWHPlayerController* WHPC = Cast<AWHPlayerController>(GetGameInstance()->GetFirstLocalPlayerController()))
	{
		WHPC->Server_NotifyLoadingComplete();
	}
	else
	{
		bPendingLoadingReport = true;
	}
}

void UWHLoadingSubsystem::NotifyLocalPlayerControllerReady(AWHPlayerController* PlayerController)
{
	if (bPendingLoadingReport && PlayerController)
	{
		bPendingLoadingReport = false;
		PlayerController->Server_NotifyLoadingComplete();
	}
}
