#include "WHRoomLightController.h"

#include "Components/ChildActorComponent.h"
#include "Components/LightComponent.h"
#include "Components/SceneComponent.h"
#include "GameFramework/GameStateBase.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"
#include "WH/PCG/WHRoomComponent.h"

namespace
{
	void GatherRoomLights(AActor* Actor, TSet<const AActor*>& Visited, TArray<ULightComponent*>& Lights)
	{
		if (!IsValid(Actor) || Visited.Contains(Actor))
		{
			return;
		}
		Visited.Add(Actor);
		TArray<ULightComponent*> ActorLights;
		Actor->GetComponents<ULightComponent>(ActorLights);
		Lights.Append(ActorLights);

		TArray<UChildActorComponent*> ChildComponents;
		Actor->GetComponents<UChildActorComponent>(ChildComponents);
		for (UChildActorComponent* ChildComponent : ChildComponents)
		{
			GatherRoomLights(ChildComponent ? ChildComponent->GetChildActor() : nullptr, Visited, Lights);
		}
	}
}

AWHRoomLightController::AWHRoomLightController()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	bReplicates = true;
	bAlwaysRelevant = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot")));
}

void AWHRoomLightController::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	ApplyLightStates();
}

void AWHRoomLightController::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AWHRoomLightController, LightStates);
}

void AWHRoomLightController::BeginPlay()
{
	Super::BeginPlay();

	AActor* ParentRoom = GetParentActor();
	UWHRoomComponent* Room = ParentRoom ? ParentRoom->FindComponentByClass<UWHRoomComponent>() : nullptr;
	if (!Room)
	{
		if (HasAuthority())
		{
			UE_LOG(LogTemp, Error, TEXT("[WHRoomLighting] %s must be a Child Actor of a room with UWHRoomComponent"), *GetName());
		}
		else
		{
			if (LightStates.IsEmpty())
			{
				InitializeLightStates();
			}
			StartInitialLightRetry();
		}
		return;
	}
	RoomActor = ParentRoom;
	RoomComponent = Room;

	if (HasAuthority())
	{
		InitializeLightStates();
		Room->OnRoomStateChanged.AddUObject(this, &AWHRoomLightController::HandleRoomStateChanged);
		Room->OnRoomCombatStarted.AddUObject(this, &AWHRoomLightController::HandleCombatStarted);
		Room->OnRoomSpawnerGroupSelected.AddUObject(this, &AWHRoomLightController::HandleSpawnerGroupSelected);

		// Child Actors may begin play after their room has already changed state.
		if (Room->GetRoomState() != EWHRoomStateType::Unvisited)
		{
			ApplyRules(EWHRoomLightEvent::RoomStarted);
			if (Room->GetSelectedSpawnerNumber() > 0)
			{
				ApplyRules(EWHRoomLightEvent::SpawnerGroupSelected, Room->GetSelectedSpawnerNumber());
			}
			if (Room->HasCombatStarted())
			{
				ApplyRules(EWHRoomLightEvent::CombatStarted);
			}
			if (Room->GetRoomState() == EWHRoomStateType::Cleared)
			{
				ApplyRules(EWHRoomLightEvent::RoomCompleted, 0, Room->GetCompletionResult());
			}
		}
	}
	else if (LightStates.IsEmpty())
	{
		InitializeLightStates();
	}

	if (!ApplyLightStates() && !HasAuthority())
	{
		StartInitialLightRetry();
	}
	GetWorldTimerManager().SetTimerForNextTick(this, &AWHRoomLightController::ValidateLightGroups);
}

void AWHRoomLightController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(InitialLightRetryHandle);
	if (UWHRoomComponent* Room = RoomComponent.Get())
	{
		Room->OnRoomStateChanged.RemoveAll(this);
		Room->OnRoomCombatStarted.RemoveAll(this);
		Room->OnRoomSpawnerGroupSelected.RemoveAll(this);
	}
	Super::EndPlay(EndPlayReason);
}

void AWHRoomLightController::InitializeLightStates()
{
	LightStates.Reset();
	for (const FWHRoomLightGroup& Group : LightGroups)
	{
		if (Group.GroupTag.IsNone() || LightStates.ContainsByPredicate([&Group](const FWHRoomLightState& State)
		{
			return State.GroupTag == Group.GroupTag;
		}))
		{
			UE_LOG(LogTemp, Warning, TEXT("[WHRoomLighting] %s has an empty or duplicate light group: %s"),
				*GetName(), *Group.GroupTag.ToString());
			continue;
		}

		FWHRoomLightState& State = LightStates.AddDefaulted_GetRef();
		State.GroupTag = Group.GroupTag;
		State.bOn = Group.bInitiallyOn;
		State.StartAlpha = Group.bInitiallyOn ? 1.f : 0.f;
	}
	if (HasAuthority())
	{
		ForceNetUpdate();
	}
}

void AWHRoomLightController::SetLightGroupEnabled(FName GroupTag, bool bEnabled)
{
	if (!HasAuthority())
	{
		return;
	}
	if (!LightStates.ContainsByPredicate([GroupTag](const FWHRoomLightState& State)
	{
		return State.GroupTag == GroupTag;
	}))
	{
		UE_LOG(LogTemp, Warning, TEXT("[WHRoomLighting] %s has no configured light group: %s"),
			*GetName(), *GroupTag.ToString());
		return;
	}
	if (SetGroupTarget(GroupTag, bEnabled, ManualFadeDuration, GetServerTime()))
	{
		ApplyLightStates();
		ForceNetUpdate();
	}
}

void AWHRoomLightController::HandleRoomStateChanged(UWHRoomComponent* Room)
{
	if (Room != RoomComponent.Get())
	{
		return;
	}
	if (Room->GetRoomState() == EWHRoomStateType::Active)
	{
		ApplyRules(EWHRoomLightEvent::RoomStarted);
	}
	else if (Room->GetRoomState() == EWHRoomStateType::Cleared)
	{
		ApplyRules(EWHRoomLightEvent::RoomCompleted, 0, Room->GetCompletionResult());
	}
}

void AWHRoomLightController::HandleCombatStarted(UWHRoomComponent* Room)
{
	if (Room == RoomComponent.Get())
	{
		ApplyRules(EWHRoomLightEvent::CombatStarted);
	}
}

void AWHRoomLightController::HandleSpawnerGroupSelected(UWHRoomComponent* Room, int32 SpawnerNumber)
{
	if (Room == RoomComponent.Get())
	{
		ApplyRules(EWHRoomLightEvent::SpawnerGroupSelected, SpawnerNumber);
	}
}

void AWHRoomLightController::ApplyRules(EWHRoomLightEvent Event, int32 SpawnerNumber,
	EWHRoomCompletionResultType CompletionResult)
{
	bool bChanged = false;
	const float ServerTime = GetServerTime();
	for (const FWHRoomLightRule& Rule : Rules)
	{
		if (Rule.Event != Event || (Event == EWHRoomLightEvent::SpawnerGroupSelected
			&& Rule.SpawnerNumber > 0 && Rule.SpawnerNumber != SpawnerNumber)
			|| (Event == EWHRoomLightEvent::RoomCompleted
				&& Rule.CompletionResult != EWHRoomCompletionResultType::None
				&& Rule.CompletionResult != CompletionResult))
		{
			continue;
		}

		bChanged |= SetGroupTarget(Rule.GroupTag, Rule.bTurnOn, Rule.FadeDuration, ServerTime);
	}
	if (bChanged)
	{
		ApplyLightStates();
		ForceNetUpdate();
	}
}

float AWHRoomLightController::GetServerTime() const
{
	const UWorld* World = GetWorld();
	const AGameStateBase* GameState = World ? World->GetGameState() : nullptr;
	return GameState ? GameState->GetServerWorldTimeSeconds() : (World ? World->GetTimeSeconds() : 0.f);
}

float AWHRoomLightController::GetLightAlpha(const FWHRoomLightState& State, float ServerTime) const
{
	const float TargetAlpha = State.bOn ? 1.f : 0.f;
	if (State.FadeDuration <= 0.f)
	{
		return TargetAlpha;
	}
	const float Progress = FMath::Clamp((ServerTime - State.FadeStartServerTime) / State.FadeDuration, 0.f, 1.f);
	const float SmoothProgress = Progress * Progress * (3.f - 2.f * Progress);
	return FMath::Lerp(State.StartAlpha, TargetAlpha, SmoothProgress);
}

bool AWHRoomLightController::SetGroupTarget(FName GroupTag, bool bEnabled, float FadeDuration, float ServerTime)
{
	FWHRoomLightState* State = LightStates.FindByPredicate([GroupTag](const FWHRoomLightState& Candidate)
	{
		return Candidate.GroupTag == GroupTag;
	});
	if (!State || State->bOn == bEnabled)
	{
		return false;
	}
	State->StartAlpha = GetLightAlpha(*State, ServerTime);
	State->bOn = bEnabled;
	State->FadeStartServerTime = ServerTime;
	State->FadeDuration = FMath::Max(0.f, FadeDuration);
	return true;
}

void AWHRoomLightController::OnRep_LightStates()
{
	if (!ApplyLightStates())
	{
		StartInitialLightRetry();
	}
	GetWorldTimerManager().SetTimerForNextTick(this, &AWHRoomLightController::ValidateLightGroups);
}

bool AWHRoomLightController::ApplyLightStates()
{
	AActor* ParentRoom = RoomActor.Get();
	if (!ParentRoom)
	{
		ParentRoom = GetParentActor();
	}
	if (!ParentRoom)
	{
		return false;
	}

	const float ServerTime = GetServerTime();
	bool bFading = false;
	for (const FWHRoomLightState& State : LightStates)
	{
		bFading |= State.FadeDuration > 0.f && ServerTime < State.FadeStartServerTime + State.FadeDuration;
	}
	SetActorTickEnabled(bFading);

	TArray<ULightComponent*> Lights;
	TSet<const AActor*> Visited;
	TSet<FName> MatchedGroups;
	TMap<FName, int32> MatchCounts;
	GatherRoomLights(ParentRoom, Visited, Lights);
	for (ULightComponent* Light : Lights)
	{
		if (!IsValid(Light))
		{
			continue;
		}
		for (const FWHRoomLightState& State : LightStates)
		{
			if (Light->ComponentTags.Contains(State.GroupTag))
			{
				MatchedGroups.Add(State.GroupTag);
				MatchCounts.FindOrAdd(State.GroupTag)++;
				const TWeakObjectPtr<ULightComponent> LightKey(Light);
				float* OriginalIntensity = OriginalIntensities.Find(LightKey);
				if (!OriginalIntensity)
				{
					OriginalIntensity = &OriginalIntensities.Add(LightKey, Light->Intensity);
				}
				const float Alpha = GetLightAlpha(State, ServerTime);
				const bool bVisible = Alpha > KINDA_SMALL_NUMBER;
				if (Light->IsVisible() != bVisible)
				{
					Light->SetVisibility(bVisible);
				}
				const float NewIntensity = *OriginalIntensity * Alpha;
				if (!FMath::IsNearlyEqual(Light->Intensity, NewIntensity, 0.01f))
				{
					Light->SetIntensity(NewIntensity);
				}
				break;
			}
		}
	}
	const bool bAllGroupsApplied = !LightStates.IsEmpty() && MatchedGroups.Num() == LightStates.Num();
	if (bAllGroupsApplied && !HasAuthority() && !bLoggedInitialClientState)
	{
		bLoggedInitialClientState = true;
		for (const FWHRoomLightState& State : LightStates)
		{
			UE_LOG(LogTemp, Log, TEXT("[WHRoomLighting] Client %s group '%s': applied %s to %d light(s)"),
				*GetName(), *State.GroupTag.ToString(), State.bOn ? TEXT("on") : TEXT("off"),
				MatchCounts.FindRef(State.GroupTag));
		}
	}
	return bAllGroupsApplied;
}

void AWHRoomLightController::StartInitialLightRetry()
{
	if (!HasAuthority() && !GetWorldTimerManager().IsTimerActive(InitialLightRetryHandle))
	{
		InitialLightRetryCount = 0;
		GetWorldTimerManager().SetTimer(InitialLightRetryHandle, this,
			&AWHRoomLightController::RetryInitialLightStates, 0.1f, true);
	}
}

void AWHRoomLightController::RetryInitialLightStates()
{
	if (ApplyLightStates())
	{
		GetWorldTimerManager().ClearTimer(InitialLightRetryHandle);
		return;
	}
	if (++InitialLightRetryCount >= 30)
	{
		UE_LOG(LogTemp, Warning, TEXT("[WHRoomLighting] Client %s could not apply initial lighting after 3 seconds (room: %s, groups: %d)"),
			*GetName(), *GetNameSafe(GetParentActor()), LightStates.Num());
		GetWorldTimerManager().ClearTimer(InitialLightRetryHandle);
	}
}

void AWHRoomLightController::ValidateLightGroups()
{
	AActor* ParentRoom = RoomActor.Get();
	if (!ParentRoom)
	{
		ParentRoom = GetParentActor();
	}
	if (!ParentRoom)
	{
		return;
	}

	// Child Actor lights may finish initializing after the controller's BeginPlay.
	if (!ApplyLightStates() && !HasAuthority())
	{
		StartInitialLightRetry();
	}
	if (!HasAuthority())
	{
		return;
	}
	TArray<ULightComponent*> Lights;
	TSet<const AActor*> Visited;
	GatherRoomLights(ParentRoom, Visited, Lights);
	for (const FWHRoomLightState& State : LightStates)
	{
		const int32 MatchCount = Lights.FilterByPredicate([&State](const ULightComponent* Light)
		{
			return IsValid(Light) && Light->ComponentTags.Contains(State.GroupTag);
		}).Num();
		if (MatchCount == 0)
		{
			UE_LOG(LogTemp, Warning, TEXT("[WHRoomLighting] %s group '%s' found no light components in %s. Add this name to the light component's Component Tags."),
				*GetName(), *State.GroupTag.ToString(), *GetNameSafe(ParentRoom));
		}
		else
		{
			UE_LOG(LogTemp, Log, TEXT("[WHRoomLighting] %s group '%s': %d light component(s), currently %s"),
				*GetName(), *State.GroupTag.ToString(), MatchCount, State.bOn ? TEXT("on") : TEXT("off"));
		}
	}
}
