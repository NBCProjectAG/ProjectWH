#include "WHRoomInfChallengeComponent.h"
#include "WHInfChallengeActors.h"
#include "WHInfChallengePlayerComponent.h"
#include "WHInfChallengeParticipantComponent.h"
#include "WH/PCG/Spawning/WHMonsterSpawnExitComponent.h"
#include "WH/PCG/WHRoomComponent.h"
#include "WH/PCG/WHRoomMonsterSpawnerComponent.h"
#include "WH/PCG/Orb/Lighting/WHRoomLightController.h"
#include "WH/Interaction/WHRoomCompletionButton.h"
#include "WH/Monster/WHMonsterCharacterBase.h"
#include "WH/Characters/WHCharacter.h"
#include "Components/DungeonContentZoneComponent.h"
#include "Generation/DungeonContentSet.h"
#include "Rooms/DungeonRoomBase.h"
#include "Components/ChildActorComponent.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/AudioComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "GameFramework/GameStateBase.h"
#include "Net/UnrealNetwork.h"
#include "Kismet/GameplayStatics.h"

namespace
{
	float InfServerTime(const UObject* Context)
	{
		const UWorld* World=Context->GetWorld();
		const auto* GS=World?World->GetGameState():nullptr;
		return GS?GS->GetServerWorldTimeSeconds():(World?World->GetTimeSeconds():0.f);
	}
	bool InfAlive(const APawn* Pawn)
	{
		const auto* Character=Cast<AWHCharacter>(Pawn);
		return IsValid(Pawn) && (!Character || !Character->IsDead());
	}
	UWHRoomMonsterSpawnerComponent* FindInfSpawner(AActor* Room,FName Name)
	{
		TInlineComponentArray<UWHRoomMonsterSpawnerComponent*> Spawners(Room);
		for (auto* S:Spawners) if (S->GetFName()==Name) return S;
		return nullptr;
	}
}

UWHRoomInfChallengeComponent::UWHRoomInfChallengeComponent()
{
	SetIsReplicatedByDefault(true); PrimaryComponentTick.bCanEverTick=true;
	WarningText=NSLOCTEXT("WHInf","Warning","알 수 없는 위험이 느껴진다. 하지만 그 문 끝에 보상이 기다리고 있을 것도 같다.");
	RiskButtonText=NSLOCTEXT("WHInf","Risk","위험을 무릅쓴다");
	PassButtonText=NSLOCTEXT("WHInf","Pass","그냥 지나간다");
	RiskResultText=NSLOCTEXT("WHInf","RiskResult","도전이 시작됩니다.");
	PassResultText=NSLOCTEXT("WHInf","PassResult","위험을 피해 지나갑니다.");
	ChoiceWidgetClass=UWHInfChallengeChoiceWidget::StaticClass(); HUDWidgetClass=UWHInfChallengeHUDWidget::StaticClass();
	const TArray<FName> Names={TEXT("Spawner_Bare"),TEXT("Spawner_Sword"),TEXT("Spawner_Archer"),TEXT("Spawner_Shield"),TEXT("Spawner_SwordElite"),TEXT("Spawner_ArcherElite"),TEXT("Spawner_ShieldElite"),TEXT("Spawner_Shaman")};
	for (int32 I=0;I<Names.Num();++I) { FWHInfWaveStruct Wave; for (int32 J=0;J<=I;++J) Wave.SpawnerComponentNames.Add(Names[J]); Waves.Add(Wave); }
}

void UWHRoomInfChallengeComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
#define INF_REP(Member) DOREPLIFETIME(UWHRoomInfChallengeComponent,Member)
	INF_REP(State); INF_REP(DecidedChoice); INF_REP(EffectiveDecisionType); INF_REP(DecisionId); INF_REP(RiskVotes); INF_REP(PassVotes); INF_REP(VoterCount);
	INF_REP(CurrentWave); INF_REP(ClearedWaveCount); INF_REP(bAllWavesCleared); INF_REP(bChallengeAborted); INF_REP(ChallengeStartServerTime); INF_REP(DecisionEndServerTime);
	INF_REP(CompletionElapsed); INF_REP(RewardGrade); INF_REP(Participants); INF_REP(ChoiceHost); INF_REP(LiftMotion);
#undef INF_REP
}

void UWHRoomInfChallengeComponent::FindParts()
{
	if (!LiftRoot.IsValid())
	{
		TInlineComponentArray<USceneComponent*> Components(GetOwner());
		for (auto* C:Components) if (C->ComponentHasTag(LiftRootTag)) { LiftRoot=C; break; }
	}
	TInlineComponentArray<UChildActorComponent*> Children(GetOwner());
	for (auto* C:Children)
	{
		if (auto* Part=Cast<AWHInfChallengeCage>(C->GetChildActor())) Cage=Part;
		if (auto* Part=Cast<AWHInfChallengeChest>(C->GetChildActor())) Chest=Part;
		if (auto* Part=Cast<AWHRoomLightController>(C->GetChildActor())) Lighting=Part;
	}
}

void UWHRoomInfChallengeComponent::BeginPlay()
{
	Super::BeginPlay(); Room=GetOwner()->FindComponentByClass<UWHRoomComponent>(); FindParts();
	// 하강 중 착지 구역 차단벽. 이동 예측이 어긋나지 않도록 서버·클라이언트가 각자 같은 조건으로 켜고 끈다.
	LandingBlocker=NewObject<UBoxComponent>(GetOwner(),TEXT("InfLandingBlocker"));
	LandingBlocker->SetupAttachment(GetOwner()->GetRootComponent());
	LandingBlocker->SetAbsolute(false,false,true);
	LandingBlocker->SetMobility(EComponentMobility::Movable);
	LandingBlocker->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	LandingBlocker->SetCollisionObjectType(ECC_WorldDynamic);
	LandingBlocker->SetCollisionResponseToAllChannels(ECR_Ignore);
	LandingBlocker->SetCollisionResponseToChannel(ECC_Pawn,ECR_Block);
	LandingBlocker->SetGenerateOverlapEvents(false);
	LandingBlocker->SetCanEverAffectNavigation(false);
	LandingBlocker->SetHiddenInGame(true);
	LandingBlocker->RegisterComponent();
	if (!GetOwner()->HasAuthority()) return;
	if (!Room.IsValid() || !Room->ConfigureManualClearRule()) { UE_LOG(LogTemp,Error,TEXT("[InfChallenge] Manual room rule unavailable")); return; }
	Room->OnRoomMonsterRegistered.AddUObject(this,&ThisClass::HandleMonsterRegistered);
	if (LiftRoot.IsValid()) LiftMotion.RestLocation=LiftRoot->GetRelativeLocation();
	if (bInitializeStandalonePreview && GetNetMode()==NM_Standalone) { Room->InitRoom({}); Room->StartRoom(); }
}

void UWHRoomInfChallengeComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	bResultFrozen=true;
	if (Room.IsValid()) Room->OnRoomMonsterRegistered.RemoveAll(this);
	for (auto It=GetWorld()->GetPlayerControllerIterator();It;++It)
		if (auto* PC=It->Get()) if (auto* T=PC->FindComponentByClass<UWHInfChallengePlayerComponent>()) if (T->Decision==this) T->AssignDecision(nullptr);
	for (auto& Pair:LocalHUDs) if (Pair.Value.IsValid()) Pair.Value->RemoveFromParent();
	if (LiftAudio) LiftAudio->Stop();
	Super::EndPlay(Reason);
}

bool UWHRoomInfChallengeComponent::IsLocalViewerInRoom(const APawn* Pawn) const
{
	const auto* Base=Cast<ADungeonRoomBase>(GetOwner());
	if (!InfAlive(Pawn) || !Base || !Base->OverlapVolume) return false;
	const FVector Local=Base->OverlapVolume->GetComponentTransform().InverseTransformPosition(Pawn->GetActorLocation());
	const FVector Extent=Base->OverlapVolume->GetUnscaledBoxExtent();
	// 동굴 바닥은 로컬 Z=-100 부근입니다. 방 경계와 캐릭터 캡슐이 겹치는 경우도 포함합니다.
	const auto* Character=Cast<ACharacter>(Pawn);
	const float Height=Character?Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight():100.f;
	const float Radius=Character?Character->GetCapsuleComponent()->GetScaledCapsuleRadius():40.f;
	return FMath::Abs(Local.X)<=Extent.X+Radius && FMath::Abs(Local.Y)<=Extent.Y+Radius && FMath::Abs(Local.Z)<=Extent.Z+Height;
}

bool UWHRoomInfChallengeComponent::CanInteract(const APawn* Pawn) const
{
	if (!InfAlive(Pawn) || State!=EWHInfChallengeStateType::WaitingChoice || !IsLocalViewerInRoom(Pawn)) return false;
	return !GetOwner()->HasAuthority() || (Room.IsValid() && Room->GetRoomState()==EWHRoomStateType::Active);
}

bool UWHRoomInfChallengeComponent::ValidateSettings(FString& Reason) const
{
	auto Fail=[&Reason](const TCHAR* Message){ Reason=Message; return false; };
	if (!Room.IsValid() || !Cage || !Chest || !LiftRoot.IsValid()) return Fail(TEXT("감옥/상자/승강 기준점 누락"));
	if (Waves.IsEmpty() || !FMath::IsFinite(WaveInterval) || WaveInterval<=0.f || !FMath::IsFinite(LiftDuration) || LiftDuration<=0.f
		|| !FMath::IsFinite(LiftHeight) || LiftHeight<0.f || !FMath::IsFinite(VoteTimeout) || VoteTimeout<=0.f
		|| (bUseTimeLimit && (!FMath::IsFinite(TimeLimit) || TimeLimit<=0.f))) return Fail(TEXT("시간/웨이브/승강 설정 오류"));
	const auto* Base=Cast<ADungeonRoomBase>(GetOwner());
	if (bSpawnFromVillages)
	{
		const auto Exits=GetVillageExits();
		if (Exits.IsEmpty()) return Fail(TEXT("몬스터 출구(MonsterSpawnExit) 누락"));
		for (auto* Exit:Exits) if (!FMath::IsFinite(Exit->SpawnInterval) || Exit->SpawnInterval<.1f || !FMath::IsFinite(Exit->EmergenceDuration) || Exit->EmergenceDuration<.1f || !FMath::IsFinite(Exit->ReleaseDistance) || Exit->ReleaseDistance<100.f) return Fail(TEXT("움막 출현 간격/거리 설정 오류"));
	}
	for (const auto& Wave:Waves)
	{
		if (Wave.SpawnerComponentNames.IsEmpty()) return Fail(TEXT("빈 웨이브"));
		TSet<FName> Unique;
		for (FName Name:Wave.SpawnerComponentNames)
		{
			const auto* S=FindInfSpawner(GetOwner(),Name);
			if (!S || Unique.Contains(Name)) return Fail(TEXT("스포너 이름 누락/중복"));
			Unique.Add(Name);
			if (S->bSpawnOnRoomStart || S->bStartByTimedCombatRule || S->SpawnerNumber!=0 || S->RepeatInterval!=0.f
				|| S->MinSpawnCount<1 || S->MinSpawnCount!=S->MaxSpawnCount || !S->MonsterSet || S->MonsterSet->Entries.Num()!=1)
				return Fail(TEXT("스포너는 수동/고정 수량/단일 몬스터 풀이어야 함"));
			const UClass* MonsterClass=S->MonsterSet->Entries[0].ContentClass.Get();
			if (!MonsterClass || !MonsterClass->IsChildOf(AWHMonsterCharacterBase::StaticClass()) || MonsterClass->HasAnyClassFlags(CLASS_Abstract|CLASS_Deprecated)) return Fail(TEXT("유효한 몬스터 클래스 필요"));
			bool bZone=false;
			if (Base) for (auto* Zone:Base->GetContentZones(EDungeonContentCategoryType::Monster))
				if (Zone && (S->ZoneTag.IsNone() || Zone->ComponentHasTag(S->ZoneTag)) && (S->ZoneComponentName.IsNone() || Zone->GetFName()==S->ZoneComponentName)) bZone=true;
			if (!bSpawnFromVillages && !bZone) return Fail(TEXT("사용 가능한 Monster Zone 없음"));
		}
	}
	if (RewardRules.IsEmpty()) return Fail(TEXT("보상 규칙 없음"));
	TSet<int32> Thresholds; bool bHasZero=false;
	auto ProfileValid=[](const FWHInfRewardStruct& Rule)
	{
		const auto* Row=Rule.LootProfile.GetRow<FWHLootTableRowStruct>(TEXT("InfChallenge validation"));
		if (!Row || Rule.Grade.IsNone() || Row->GoldMin<0 || Row->GoldMax<Row->GoldMin) return false;
		for (const auto& E:Row->Entries) if (E.ItemId.IsNone() || E.MinCount<1 || E.MaxCount<E.MinCount || !FMath::IsFinite(E.DropChance) || E.DropChance<0.f || E.DropChance>1.f) return false;
		return true;
	};
	for (const auto& R:RewardRules) { if (R.MinClearedWaves<0 || Thresholds.Contains(R.MinClearedWaves) || !ProfileValid(R)) return Fail(TEXT("보상 행/임계값 오류")); Thresholds.Add(R.MinClearedWaves); bHasZero|=R.MinClearedWaves==0; }
	if (!bHasZero || !ProfileValid(AllClearedReward) || !ProfileValid(FallbackReward)) return Fail(TEXT("0웨이브/전체완료/대체 보상 필요"));
	return true;
}

bool UWHRoomInfChallengeComponent::TryInteract(APawn* Pawn)
{
	if (!GetOwner()->HasAuthority() || !CanInteract(Pawn))
	{
		UE_LOG(LogTemp,Warning,TEXT("[InfChallenge] Interaction rejected: authority=%d state=%d roomValid=%d roomState=%d alive=%d inside=%d owner=%s"),
			GetOwner()->HasAuthority(),int32(State),Room.IsValid(),Room.IsValid()?int32(Room->GetRoomState()):-1,InfAlive(Pawn),IsLocalViewerInRoom(Pawn),*GetOwner()->GetPathName());
		return false;
	}
	FindParts(); FString Reason;
	if (!ValidateSettings(Reason)) { UE_LOG(LogTemp,Error,TEXT("[InfChallenge] %s"),*Reason); return false; }
	Participants.Reset(); for (auto* P:Room->GetPlayersInRoom()) Participants.Add(P);
	if (!bUseChoicePopup) { ResolveChoice(EWHInfChoiceType::Risk); return true; }
	++DecisionId; Votes.Reset(); Voters.Reset();
	for (APlayerState* P:Participants) Voters.Add(P);
	VoterCount=Voters.Num(); RiskVotes=PassVotes=0;
	EffectiveDecisionType=DecisionType;
	if (DecisionType==EWHInfDecisionType::Host && (!ChoiceHost || !Participants.Contains(ChoiceHost)))
	{
		EffectiveDecisionType=HostFallback==EWHInfDecisionType::AnyPlayer?EWHInfDecisionType::AnyPlayer:EWHInfDecisionType::MajorityVote;
		UE_LOG(LogTemp,Warning,TEXT("[InfChallenge] Host unavailable; fallback decision=%d"),int32(EffectiveDecisionType));
	}
	State=EWHInfChallengeStateType::Deciding; DecisionEndServerTime=InfServerTime(this)+VoteTimeout;
	for (APlayerState* P:Participants) if (auto* PC=Cast<APlayerController>(P->GetOwner())) if (auto* T=UWHInfChallengePlayerComponent::GetOrCreate(PC)) T->AssignDecision(this);
	OnRep_State(); GetOwner()->ForceNetUpdate(); return true;
}

void UWHRoomInfChallengeComponent::SetChoiceHost(APlayerState* Player) { if (GetOwner()->HasAuthority() && State==EWHInfChallengeStateType::WaitingChoice) { ChoiceHost=Player; GetOwner()->ForceNetUpdate(); } }
bool UWHRoomInfChallengeComponent::CanPlayerVote(const APlayerState* Player) const
{
	return Player && State==EWHInfChallengeStateType::Deciding && Participants.Contains(Player)
		&& (EffectiveDecisionType!=EWHInfDecisionType::Host || Player==ChoiceHost);
}
void UWHRoomInfChallengeComponent::SubmitChoice(APlayerState* Player,int32 Id,EWHInfChoiceType Choice)
{
	if (!GetOwner()->HasAuthority() || Id!=DecisionId || !CanPlayerVote(Player) || (Choice!=EWHInfChoiceType::Risk && Choice!=EWHInfChoiceType::Pass))
	{ UE_LOG(LogTemp,Warning,TEXT("[InfChallenge] Vote rejected: authority=%d id=%d expected=%d eligible=%d choice=%d player=%s"),GetOwner()->HasAuthority(),Id,DecisionId,CanPlayerVote(Player),int32(Choice),*GetNameSafe(Player)); return; }
	const auto* PC=Cast<APlayerController>(Player->GetOwner());
	if (!PC || !InfAlive(PC->GetPawn()) || !IsLocalViewerInRoom(PC->GetPawn()))
	{ UE_LOG(LogTemp,Warning,TEXT("[InfChallenge] Vote player no longer in room: %s"),*GetNameSafe(Player)); return; }
	Votes.Add(Player,Choice);
	UE_LOG(LogTemp,Log,TEXT("[InfChallenge] Vote accepted: %s choice=%d total=%d"),*GetNameSafe(Player),int32(Choice),Votes.Num());
	if (EffectiveDecisionType!=EWHInfDecisionType::MajorityVote) ResolveChoice(Choice); else EvaluateVotes();
}

void UWHRoomInfChallengeComponent::EvaluateVotes()
{
	if (State!=EWHInfChallengeStateType::Deciding) return;
	Voters.RemoveAll([this](const TWeakObjectPtr<APlayerState>& P)
	{
		const auto* PC=P.IsValid()?Cast<APlayerController>(P->GetOwner()):nullptr;
		const bool bRemove=!PC || !InfAlive(PC->GetPawn()) || !IsLocalViewerInRoom(PC->GetPawn());
		if (bRemove) { Votes.Remove(P); Participants.Remove(P.Get()); } return bRemove;
	});
	VoterCount=Voters.Num(); RiskVotes=PassVotes=0;
	for (const auto& Pair:Votes) { RiskVotes+=Pair.Value==EWHInfChoiceType::Risk; PassVotes+=Pair.Value==EWHInfChoiceType::Pass; }
	if (VoterCount==0) { ResolveChoice(EWHInfChoiceType::Pass); return; }
	if (EffectiveDecisionType==EWHInfDecisionType::Host && !Participants.Contains(ChoiceHost)) EffectiveDecisionType=HostFallback==EWHInfDecisionType::AnyPlayer?EWHInfDecisionType::AnyPlayer:EWHInfDecisionType::MajorityVote;
	if (EffectiveDecisionType==EWHInfDecisionType::MajorityVote)
	{
		if (RiskVotes>VoterCount/2) { ResolveChoice(EWHInfChoiceType::Risk); return; }
		if (PassVotes>VoterCount/2) { ResolveChoice(EWHInfChoiceType::Pass); return; }
	}
	if (InfServerTime(this)>=DecisionEndServerTime) ResolveChoice(VoteTimeoutResult==EWHInfChoiceType::Risk?EWHInfChoiceType::Risk:EWHInfChoiceType::Pass);
}

void UWHRoomInfChallengeComponent::ResolveChoice(EWHInfChoiceType Choice)
{
	if (DecidedChoice!=EWHInfChoiceType::None || !Room.IsValid() || Room->GetRoomState()!=EWHRoomStateType::Active) return;
	DecidedChoice=Choice;
	if (Choice==EWHInfChoiceType::Pass)
	{
		State=EWHInfChallengeStateType::Passed; bOwnCompletion=true; Room->CompleteRoom(EWHRoomCompletionResultType::GiveUp); bOwnCompletion=false;
		OnRep_State(); GetOwner()->ForceNetUpdate(); return;
	}
	BeginCombat();
}

void UWHRoomInfChallengeComponent::BeginCombat()
{
	State=EWHInfChallengeStateType::Combat; ChallengeStartServerTime=InfServerTime(this);
	ExpectedCounts.Init(0,Waves.Num()); SpawnedCounts.Init(0,Waves.Num()); DefeatedCounts.Init(0,Waves.Num()); CompletedWaves.Init(false,Waves.Num()); InvalidWaves.Init(false,Waves.Num());
	Room->SetCompletionButtonsEnabled(EWHRoomCompletionResultType::GiveUp,false);
	MoveLift(LiftHeight); SetLighting(true); OnRep_State(); BeginWave(); GetOwner()->ForceNetUpdate();
}

void UWHRoomInfChallengeComponent::BeginWave()
{
	if (State!=EWHInfChallengeStateType::Combat || CurrentWave>=Waves.Num()) return;
	LastWaveTime=InfServerTime(this); PendingSpawners=Waves[CurrentWave].SpawnerComponentNames; SpawnAttempt=0;
	ExpectedCounts[CurrentWave]=GetWaveTargetCount(CurrentWave);
	++CurrentWave;
	if (bSpawnFromVillages)
	{
		// MaxLivingMonsters로 대기 중인 이전 웨이브 요청은 지우지 않고 뒤에 이어 붙인다.
		// MinSpawnCount는 웨이브 총 소환 수. 움막마다 균등 분배하고 나머지는 무작위 움막에 1마리씩 더한다.
		const auto Exits=GetVillageExits();
		for (FName Name:PendingSpawners)
		{
			auto* S=FindInfSpawner(GetOwner(),Name);
			if (!S || Exits.IsEmpty()) continue;
			TArray<UWHMonsterSpawnExitComponent*> Shuffled=Exits;
			for (int32 I=Shuffled.Num()-1;I>0;--I) Shuffled.Swap(I,FMath::RandRange(0,I));
			const int32 Base=S->MinSpawnCount/Shuffled.Num(), Extra=S->MinSpawnCount%Shuffled.Num();
			for (int32 I=0;I<Shuffled.Num();++I)
			{
				const int32 Count=Base+(I<Extra?1:0);
				if (Count>0) PendingVillageSpawns.Add({Name,Shuffled[I],Count,0,CurrentWave-1});
			}
		}
		PendingSpawners.Reset();
		UE_LOG(LogTemp,Log,TEXT("[InfChallenge] Wave %d: %d villages, %d monsters total"),CurrentWave,GetVillageExits().Num(),ExpectedCounts[CurrentWave-1]);
	}
	SpawnPending();
}
TArray<UWHMonsterSpawnExitComponent*> UWHRoomInfChallengeComponent::GetVillageExits() const
{
	TArray<UWHMonsterSpawnExitComponent*> Result;
	if (GetOwner()) GetOwner()->GetComponents<UWHMonsterSpawnExitComponent>(Result);
	Result.Sort([](const auto& A,const auto& B){return A.GetFName().LexicalLess(B.GetFName());});
	return Result;
}
int32 UWHRoomInfChallengeComponent::GetWaveTargetCount(int32 WaveIndex) const
{
	if (!Waves.IsValidIndex(WaveIndex)) return 0;
	int32 Total=0;
	for (FName Name:Waves[WaveIndex].SpawnerComponentNames) if (auto* S=FindInfSpawner(GetOwner(),Name)) Total+=S->MinSpawnCount;
	return Total;
}
bool UWHRoomInfChallengeComponent::ShouldAdvanceWave(EWHInfWaveAdvanceType Mode,bool bClear,bool bTimer)
{
	return (Mode!=EWHInfWaveAdvanceType::OnTimer && bClear) || (Mode!=EWHInfWaveAdvanceType::OnClear && bTimer);
}
void UWHRoomInfChallengeComponent::SpawnVillagePending()
{
	const float Now=InfServerTime(this);
	for (int32 I=0;I<PendingVillageSpawns.Num();)
	{
		auto& Request=PendingVillageSpawns[I];
		auto* Exit=Request.Exit.Get(); auto* S=FindInfSpawner(GetOwner(),Request.Spawner);
		if (!Exit || !S || !S->MonsterSet || S->MonsterSet->Entries.IsEmpty()) { FinishCombat(true); return; }
		auto& Next=NextVillageSpawnTimes.FindOrAdd(Exit);
		if (Now<Next) { ++I; continue; }
		auto& Living=VillageMonstersBySpawner.FindOrAdd(Request.Spawner);
		if (S->MaxLivingMonsters>0)
		{
			// 스포너 MaxLivingMonsters는 움막 전체 합계 기준. 자리가 날 때까지 소환을 미루며 실패 횟수에는 넣지 않는다.
			Living.RemoveAll([](const TWeakObjectPtr<AActor>& M){ const auto* Monster=Cast<AWHMonsterCharacterBase>(M.Get()); return !Monster || Monster->IsDead(); });
			if (Living.Num()>=S->MaxLivingMonsters) { ++I; continue; }
		}
		const TSubclassOf<AWHMonsterCharacterBase> Class=S->MonsterSet->Entries[0].ContentClass.Get();
		CurrentSpawningWave=Request.WaveIndex;
		auto* Monster=Exit->SpawnMonster(Class);
		if (Monster) { Room->RegisterRoomMonster(Monster); Living.Add(Monster); }
		CurrentSpawningWave=INDEX_NONE;
		Next=Now+Exit->SpawnInterval;
		if (Monster) { --Request.Remaining; Request.Attempts=0; }
		else if (++Request.Attempts>=40)
		{
			// Structural failures must not be silently counted as a completed wave.
			UE_LOG(LogTemp,Error,TEXT("[InfChallenge] %s could not release %s after 40 attempts"),*Exit->GetName(),*Request.Spawner.ToString());
			FinishCombat(true); return;
		}
		if (Request.Remaining<=0) PendingVillageSpawns.RemoveAt(I); else ++I;
	}
	NextSpawnRetry=Now+.1f;
}
void UWHRoomInfChallengeComponent::SpawnPending()
{
	if (bSpawnFromVillages) { SpawnVillagePending(); return; }
	TArray<FName> Failed; ++SpawnAttempt;
	for (FName N:PendingSpawners)
	{
		auto* S=FindInfSpawner(GetOwner(),N); if (!S) { FinishCombat(true); return; }
		CurrentSpawningWave=CurrentWave-1;
		const int32 Count=S->SpawnWave(); CurrentSpawningWave=INDEX_NONE;
		if (Count==0) Failed.Add(N);
		else if (Count!=S->MinSpawnCount) { FinishCombat(true); return; }
	}
	PendingSpawners=MoveTemp(Failed); NextSpawnRetry=InfServerTime(this)+.5f;
	if (!PendingSpawners.IsEmpty() && SpawnAttempt>=3)
	{
		// 일시적인 출현 공간 부족으로 생존 보상을 빼앗지 않습니다. 미출현 웨이브는 완전 클리어가 아닙니다.
		InvalidWaves[CurrentWave-1]=true; PendingSpawners.Reset();
		UE_LOG(LogTemp,Warning,TEXT("[InfChallenge] Wave %d placement incomplete; full-clear credit disabled"),CurrentWave);
	}
}

void UWHRoomInfChallengeComponent::HandleMonsterRegistered(AActor* Monster)
{
	if (CurrentSpawningWave==INDEX_NONE || !Cast<AWHMonsterCharacterBase>(Monster)) return;
	SpawnedMonsters.Add(Monster); ++SpawnedCounts[CurrentSpawningWave];
	auto* Participant=NewObject<UWHInfChallengeParticipantComponent>(Monster); Monster->AddInstanceComponent(Participant); Participant->RegisterComponent(); Participant->Initialize(this,CurrentSpawningWave);
}
void UWHRoomInfChallengeComponent::RecordMonsterDeath(AActor* Monster,int32 WaveIndex,bool bKilled)
{
	if (!GetOwner()->HasAuthority() || bResultFrozen || State!=EWHInfChallengeStateType::Combat || !SpawnedCounts.IsValidIndex(WaveIndex) || DeathRecorded.Contains(Monster)) return;
	if (bUseTimeLimit && InfServerTime(this)>ChallengeStartServerTime+TimeLimit) return;
	DeathRecorded.Add(Monster);
	if (bKilled) ++DefeatedCounts[WaveIndex]; else InvalidWaves[WaveIndex]=true;
}
int32 UWHRoomInfChallengeComponent::CountCompleted(const TArray<bool>& Completed,EWHInfClearedCountType Mode)
{
	int32 Count=0; for (bool Done:Completed) { if (Done) ++Count; else if (Mode==EWHInfClearedCountType::Consecutive) break; } return Count;
}
void UWHRoomInfChallengeComponent::UpdateCompleted()
{
	for (int32 I=0;I<CurrentWave;++I) CompletedWaves[I]=!InvalidWaves[I] && ExpectedCounts[I]>0 && SpawnedCounts[I]==ExpectedCounts[I] && DefeatedCounts[I]==ExpectedCounts[I];
	ClearedWaveCount=CountCompleted(CompletedWaves,ClearedCountType);
	bAllWavesCleared=CurrentWave==Waves.Num() && !Waves.IsEmpty() && CountCompleted(CompletedWaves,EWHInfClearedCountType::EachWave)==Waves.Num();
}
bool UWHRoomInfChallengeComponent::SelectReward(FWHInfRewardStruct& Out) const
{
	if (bChallengeAborted) return false;
	if (bAllWavesCleared) { Out=AllClearedReward; return true; }
	const FWHInfRewardStruct* Best=nullptr;
	for (const auto& R:RewardRules) if (R.MinClearedWaves<=ClearedWaveCount && (!Best || R.MinClearedWaves>Best->MinClearedWaves)) Best=&R;
	if (Best) { Out=*Best; return true; } return false;
}
float UWHRoomInfChallengeComponent::GetElapsedSeconds() const
{
	return State==EWHInfChallengeStateType::Combat?FMath::Max(0.f,InfServerTime(this)-ChallengeStartServerTime):CompletionElapsed;
}
float UWHRoomInfChallengeComponent::GetRemainingSeconds() const { return bUseTimeLimit?FMath::Max(0.f,TimeLimit-GetElapsedSeconds()):0.f; }
float UWHRoomInfChallengeComponent::GetDecisionRemainingSeconds() const { return State==EWHInfChallengeStateType::Deciding?FMath::Max(0.f,DecisionEndServerTime-InfServerTime(this)):0.f; }

void UWHRoomInfChallengeComponent::FinishCombat(bool bAbort)
{
	if (State!=EWHInfChallengeStateType::Combat) return;
	UpdateCompleted(); bResultFrozen=true; bChallengeAborted=bAbort;
	CompletionElapsed=GetElapsedSeconds(); if (bUseTimeLimit) CompletionElapsed=FMath::Min(CompletionElapsed,TimeLimit);
	PendingSpawners.Reset(); PendingVillageSpawns.Reset(); NextVillageSpawnTimes.Reset();
	TInlineComponentArray<UWHRoomMonsterSpawnerComponent*> Spawners(GetOwner()); for (auto* S:Spawners) S->StopSpawning();
	for (auto M:SpawnedMonsters) if (M.IsValid()) if (auto* Monster=Cast<AWHMonsterCharacterBase>(M.Get())) if (!Monster->IsDead()) Monster->Destroy();
	FWHInfRewardStruct Selected; if (SelectReward(Selected)) RewardGrade=Selected.Grade;
	State=EWHInfChallengeStateType::Lowering; SetLighting(false); bLandingStarted=false;
	OnRep_State(); GetOwner()->ForceNetUpdate();
	if (bAbort) UE_LOG(LogTemp,Error,TEXT("[InfChallenge] Spawn/configuration failure; challenge aborted without reward"));
}

void UWHRoomInfChallengeComponent::MoveLift(float Target)
{
	const float Height=GetLiftHeight(); ++LiftMotion.Revision; LiftMotion.FromHeight=Height; LiftMotion.ToHeight=Target;
	LiftMotion.StartServerTime=InfServerTime(this); LiftMotion.Duration=LiftDuration; OnRep_Lift(); GetOwner()->ForceNetUpdate();
}
float UWHRoomInfChallengeComponent::GetLiftHeight() const
{
	const float Alpha=LiftMotion.Duration>0.f?FMath::Clamp((InfServerTime(this)-LiftMotion.StartServerTime)/LiftMotion.Duration,0.f,1.f):1.f;
	return FMath::Lerp(LiftMotion.FromHeight,LiftMotion.ToHeight,Alpha*Alpha*(3.f-2.f*Alpha));
}
void UWHRoomInfChallengeComponent::ApplyLift()
{
	if (LiftRoot.IsValid() && LiftMotion.Revision>0) LiftRoot->SetRelativeLocation(LiftMotion.RestLocation+FVector(0,0,GetLiftHeight()));
}
void UWHRoomInfChallengeComponent::OnRep_Lift()
{
	FindParts(); ApplyLift();
	if (GetNetMode()==NM_DedicatedServer) return;
	if (LiftAudio) { LiftAudio->Stop(); LiftAudio=nullptr; }
	if (LiftLoopSound && LiftMotion.Duration>0 && InfServerTime(this)<LiftMotion.StartServerTime+LiftMotion.Duration && LiftRoot.IsValid())
		LiftAudio=UGameplayStatics::SpawnSoundAttached(LiftLoopSound,LiftRoot.Get());
}
void UWHRoomInfChallengeComponent::SetLighting(bool bCombat)
{
	if (Lighting)
	{
		Lighting->SetLightGroupEnabled(CenterLightGroup,!bCombat);
		Lighting->SetLightGroupEnabled(CombatLightGroup,bCombat || bKeepTorchLightsOn);
	}
}
bool UWHRoomInfChallengeComponent::ClearLandingArea()
{
	if (!Room.IsValid() || !LiftRoot.IsValid()) return false;
	const FVector Center=GetOwner()->GetActorTransform().TransformPosition(LiftMotion.RestLocation);
	TArray<FVector> Used;
	TArray<FVector> Candidates;
	TInlineComponentArray<USceneComponent*> Components(GetOwner());
	for (auto* C:Components) if (C->ComponentHasTag(TEXT("InfSafeExit"))) Candidates.Add(C->GetComponentLocation());
	if (Candidates.IsEmpty()) for (FVector Offset:{FVector(500,0,100),FVector(-500,0,100),FVector(0,500,100),FVector(0,-500,100)}) Candidates.Add(Center+GetOwner()->GetActorRotation().RotateVector(Offset));
	for (auto* P:Room->GetPlayersInRoom())
	{
		auto* PC=Cast<APlayerController>(P->GetOwner()); APawn* Pawn=PC?PC->GetPawn():nullptr;
		if (!Pawn) continue;
		const FVector Local=GetOwner()->GetActorTransform().InverseTransformVectorNoScale(Pawn->GetActorLocation()-Center);
		if (FMath::Abs(Local.X)>LandingClearanceExtent.X || FMath::Abs(Local.Y)>LandingClearanceExtent.Y) continue;
		bool bMoved=false;
		for (FVector Target:Candidates)
		{
			bool bUsed=false; for (const auto& U:Used) if (FVector::DistSquared2D(Target,U)<FMath::Square(150.f)) bUsed=true;
			if (bUsed) continue;
			FRotator Rotation=Pawn->GetActorRotation();
			if (GetWorld()->FindTeleportSpot(Pawn,Target,Rotation) && Pawn->TeleportTo(Target,Rotation)) { Used.Add(Target); bMoved=true; break; }
		}
		if (!bMoved) return false;
	}
	return true;
}

void UWHRoomInfChallengeComponent::UpdateLandingBlocker()
{
	if (!LandingBlocker) return;
	// MoveLift(0)은 하강 시작 때 한 번만 호출되므로 ToHeight==0이면 하강이 시작된 것이다.
	const bool bBlock=State==EWHInfChallengeStateType::Lowering && LiftMotion.Revision>0 && LiftMotion.ToHeight==0.f;
	if (bBlock==(LandingBlocker->GetCollisionEnabled()!=ECollisionEnabled::NoCollision)) return;
	if (bBlock)
	{
		LandingBlocker->SetWorldLocationAndRotation(GetOwner()->GetActorTransform().TransformPosition(LiftMotion.RestLocation),GetOwner()->GetActorQuat());
		LandingBlocker->SetBoxExtent(LandingClearanceExtent,false);
	}
	LandingBlocker->SetCollisionEnabled(bBlock?ECollisionEnabled::QueryAndPhysics:ECollisionEnabled::NoCollision);
}

void UWHRoomInfChallengeComponent::FinishLanding()
{
	if (State!=EWHInfChallengeStateType::Lowering || !Room.IsValid()) return;
	if (Cage) Cage->OpenForReward(LandingResult==EWHInfLandingType::Broken);
	FWHInfRewardStruct Selected; bool bReady=false;
	if (!bChallengeAborted && Chest && SelectReward(Selected))
	{
		Chest->EligiblePlayers=Participants;
		bReady=Chest->ActivateReward(Selected.LootProfile,Selected.Grade);
		if (!bReady) { Selected=FallbackReward; bReady=Chest->ActivateReward(Selected.LootProfile,Selected.Grade); }
	}
	bOwnCompletion=true;
	if (bReady) { RewardGrade=Selected.Grade; State=EWHInfChallengeStateType::RewardReady; Room->ClearRoom(); OnChallengeFinished.Broadcast(ClearedWaveCount,bAllWavesCleared,CompletionElapsed,RewardGrade); }
	else { State=EWHInfChallengeStateType::Failed; Room->CompleteRoom(EWHRoomCompletionResultType::GiveUp); UE_LOG(LogTemp,Error,TEXT("[InfChallenge] No reward activated; room released as GiveUp")); }
	bOwnCompletion=false; OnRep_State(); GetOwner()->ForceNetUpdate();
}

void UWHRoomInfChallengeComponent::OnRep_State()
{
	LastLocalStateTime=InfServerTime(this); LastLocalState=State;
	if (GetNetMode()!=NM_DedicatedServer) OnCombatMusicChanged(State==EWHInfChallengeStateType::Combat);
}

void UWHRoomInfChallengeComponent::UpdateLocalHUD()
{
	if (GetNetMode()==NM_DedicatedServer) return;
	if (State!=LastLocalState) OnRep_State();
	for (auto& Pair:LocalHUDs) if (Pair.Value.IsValid() && (!Pair.Key.IsValid() || !IsLocalViewerInRoom(Pair.Key->GetPawn()))) Pair.Value->RemoveFromParent();
	for (auto It=GetWorld()->GetPlayerControllerIterator();It;++It)
	{
		auto* PC=It->Get(); if (!PC || !PC->IsLocalController()) continue;
		const bool bRelevant=Participants.Contains(PC->PlayerState) && IsLocalViewerInRoom(PC->GetPawn());
		auto& Weak=LocalHUDs.FindOrAdd(PC);
		if (!bRelevant) { if (Weak.IsValid()) Weak->RemoveFromParent(); Weak.Reset(); continue; }
		if (!Weak.IsValid() && HUDWidgetClass) { auto* W=CreateWidget<UWHInfChallengeHUDWidget>(PC,HUDWidgetClass); if (W) { W->AddToPlayerScreen(5); Weak=W; } }
		FText Message;
		if (bShowResultMessage && InfServerTime(this)-LastLocalStateTime<3.f)
		{
			if (State==EWHInfChallengeStateType::Passed) Message=PassResultText;
			else if (State==EWHInfChallengeStateType::Combat) Message=RiskResultText;
		}
		if (Weak.IsValid()) Weak->ShowChallenge(this,Message);
	}
}

void UWHRoomInfChallengeComponent::TickComponent(float Delta,ELevelTick Type,FActorComponentTickFunction* Fn)
{
	Super::TickComponent(Delta,Type,Fn); FindParts(); ApplyLift(); UpdateLandingBlocker(); UpdateLocalHUD();
	if (LiftAudio && InfServerTime(this)>=LiftMotion.StartServerTime+LiftMotion.Duration) { LiftAudio->Stop(); LiftAudio=nullptr; }
	const float SinceLanding=InfServerTime(this)-(LiftMotion.StartServerTime+LiftMotion.Duration);
	if (GetNetMode()!=NM_DedicatedServer && LiftMotion.Revision>0 && LiftMotion.ToHeight==0.f && SinceLanding>=0.f && LastLandingSoundRevision!=LiftMotion.Revision)
	{
		LastLandingSoundRevision=LiftMotion.Revision;
		if (LandSound && SinceLanding<.4f && LiftRoot.IsValid()) UGameplayStatics::PlaySoundAtLocation(this,LandSound,LiftRoot->GetComponentLocation());
	}
	if (!GetOwner()->HasAuthority() || !Room.IsValid() || GetWorld()->GetTimeSeconds()<NextServerCheck) return;
	NextServerCheck=GetWorld()->GetTimeSeconds()+.1f;
	if (Room->GetRoomState()==EWHRoomStateType::Cleared && !bOwnCompletion && State!=EWHInfChallengeStateType::RewardReady && State!=EWHInfChallengeStateType::Passed && State!=EWHInfChallengeStateType::Failed)
	{ bResultFrozen=true; State=EWHInfChallengeStateType::Passed; DecidedChoice=EWHInfChoiceType::Pass; OnRep_State(); GetOwner()->ForceNetUpdate(); return; }
	if (State==EWHInfChallengeStateType::WaitingChoice)
	{
		FString Reason;
		const bool bAllowPass=!bUseChoicePopup || !ValidateSettings(Reason);
		TInlineComponentArray<UChildActorComponent*> Children(GetOwner());
		for (auto* C:Children) if (auto* B=Cast<AWHRoomCompletionButton>(C->GetChildActor()))
			if (B->GetCompletionResult()==EWHRoomCompletionResultType::GiveUp && B->IsAvailable()!=bAllowPass) B->SetButtonEnabled(bAllowPass);
	}
	if (State==EWHInfChallengeStateType::Deciding) EvaluateVotes();
	if (State==EWHInfChallengeStateType::Combat)
	{
		UpdateCompleted();
		if (bAllWavesCleared) { FinishCombat(); return; }
		if (bUseTimeLimit && GetElapsedSeconds()>=TimeLimit) { FinishCombat(); return; }
		if (!PendingSpawners.IsEmpty()) { if (InfServerTime(this)>=NextSpawnRetry) SpawnPending(); return; }
		// 움막 소환 대기는 웨이브 타이머를 막지 않는다. 대기 소환이 남아 있으면 '처치 완료'로는 넘어가지 않는다.
		if (!PendingVillageSpawns.IsEmpty() && InfServerTime(this)>=NextSpawnRetry) SpawnVillagePending();
		if (State!=EWHInfChallengeStateType::Combat) return;
		bool bAlive=false; for (auto M:SpawnedMonsters) if (auto* Monster=Cast<AWHMonsterCharacterBase>(M.Get())) if (!Monster->IsDead()) bAlive=true;
		const bool bClear=!bAlive && PendingVillageSpawns.IsEmpty();
		if (CurrentWave==Waves.Num() && bClear) { FinishCombat(); return; }
		const bool bTimer=InfServerTime(this)>=LastWaveTime+WaveInterval;
		if (CurrentWave<Waves.Num() && ShouldAdvanceWave(AdvanceType,bClear,bTimer)) BeginWave();
	}
	if (State==EWHInfChallengeStateType::Lowering)
	{
		// 하강 시작 전에 한 번만 구역 밖으로 옮기고, 하강 중에는 순간이동 대신 차단벽으로 진입을 막는다.
		if (!bLandingStarted) { if (!ClearLandingArea()) return; bLandingStarted=true; MoveLift(0.f); UpdateLandingBlocker(); }
		else if (InfServerTime(this)>=LiftMotion.StartServerTime+LiftMotion.Duration) FinishLanding();
	}
}
