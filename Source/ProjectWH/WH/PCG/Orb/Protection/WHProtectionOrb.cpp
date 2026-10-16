#include "WHProtectionOrb.h"

#include "WH/PCG/Orb/Effects/WHOrbInvulnerabilityEffect.h"
#include "WH/AbilitySystem/Attribute/WHCharacterAttributeSet.h"
#include "WH/Characters/WHCharacter.h"
#include "WH/Monster/WHMonsterCharacterBase.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "CollisionQueryParams.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SphereComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Net/UnrealNetwork.h"


AWHProtectionOrb::AWHProtectionOrb()
{
	MovementMode = EWHLightOrbMovementMode::Stationary;
	bCanBeDestroyed = true;
	bEnableContactActivation = false;
	bLaserDealsDamage = false;
	bClearRoomOnBreak = false;

	ProtectionBody = CreateDefaultSubobject<USphereComponent>(TEXT("ProtectionBody"));
	ProtectionBody->SetupAttachment(MovingOrbRoot);
	ProtectionBody->SetCollisionObjectType(ECC_WorldDynamic);
	// 시야/바닥 검사 같은 공용 Trace는 막지 않고 기존 공격 채널만 기본 차단한다.
	ProtectionBody->SetCollisionResponseToAllChannels(ECR_Ignore);
	ProtectionBody->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	ProtectionBody->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
	ProtectionBody->SetGenerateOverlapEvents(false);
	ProtectionBody->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

void AWHProtectionOrb::BeginPlay()
{
	Super::BeginPlay();
	if (IsActorBeingDestroyed()) return;

	OnOrbBroken.AddDynamic(this, &AWHProtectionOrb::HandleSourceBroken);
	ActorSpawnHandle = GetWorld()->AddOnActorSpawnedHandler(
		FOnActorSpawned::FDelegate::CreateUObject(this, &AWHProtectionOrb::HandleActorSpawned));
	OnRep_ProtectedActor();
	if (HasAuthority()) RefreshProtection();
}

void AWHProtectionOrb::GetLifetimeReplicatedProps(
	TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AWHProtectionOrb, ProtectedActor);
	DOREPLIFETIME(AWHProtectionOrb, bProtectionActive);
}

bool AWHProtectionOrb::BindProtectedActor(AActor* NewTarget)
{
	if (!HasAuthority() || bEnding || IsActorBeingDestroyed() || NewTarget == this)
		return false;

	if (NewTarget)
	{
		if (!IsValid(NewTarget) || NewTarget->IsActorBeingDestroyed()) return false;
		UAbilitySystemComponent* ASC =
			UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(NewTarget);
		if (!IsValid(ASC)) return false;
		const FGameplayAttribute Health = UWHCharacterAttributeSet::GetHealthAttribute();
		if (ASC->HasAttributeSetForAttribute(Health) && ASC->GetNumericAttribute(Health) <= 0.f)
			return false;
	}

	if (ProtectedActor.Get() == NewTarget)
	{
		RefreshProtection();
		return true;
	}

	ClearProtection();
	ClearMovementIgnores();
	ProtectedActor = NewTarget;
	bHasTargetBinding = NewTarget != nullptr;
	OnRep_ProtectedActor();
	RefreshProtection();
	ForceNetUpdate();
	return true;
}

void AWHProtectionOrb::SetSuppressionSource(UObject* Source, bool bSuppress)
{
	if (!HasAuthority() || !Source || bEnding) return;
	const TWeakObjectPtr<UObject> Key(Source);
	if (bSuppress)
	{
		if (!IsValid(Source)) return;
		Suppressors.Add(Key);
	}
	else
	{
		Suppressors.Remove(Key);
	}
	RefreshProtection();
}

void AWHProtectionOrb::UpdateOrbMovement(float DeltaSeconds)
{
	if (bEnding || IsActorBeingDestroyed())
	{
		return;
	}

	// 서버가 대상을 선택한다. 연결 후에는 같은 대상을 유지한다.
	if (HasAuthority()
		&& bAutoFindProtectedActor
		&& !bHasTargetBinding)
	{
		TargetSearchCountdown -= DeltaSeconds;

		if (TargetSearchCountdown <= 0.f)
		{
			TargetSearchCountdown = 0.25f;

			if (AActor* Target = FindAutomaticProtectionTarget())
			{
				BindProtectedActor(Target);
			}
		}
	}

	UpdateTargetMoveIgnore();

	if (bFollowProtectedActor && IsValid(ProtectedActor.Get()))
	{
		const FVector Offset =
			ProtectionMode == EWHOrbProtectionModeType::Shield
			? FVector::ZeroVector
			: CompanionOffset;

		MovingOrbRoot->SetWorldLocation(
			ProtectedActor->GetActorTransform()
				.TransformPositionNoScale(Offset));
	}

	if (HasAuthority())
	{
		RefreshProtection();
	}

	UpdateProtectionBody();
}

void AWHProtectionOrb::RefreshProtection()
{
	if (!HasAuthority() || bEnding || bRefreshing) return;
	TGuardValue<bool> RefreshGuard(bRefreshing, true);

	for (auto It = Suppressors.CreateIterator(); It; ++It)
	{
		UObject* Source = It->Get();
		const AActor* SourceActor = Cast<AActor>(Source);
		if (const UActorComponent* Component = Cast<UActorComponent>(Source))
			SourceActor = Component->GetOwner();
		if (!IsValid(Source) || (SourceActor && SourceActor->IsActorBeingDestroyed()))
			It.RemoveCurrent();
	}

	const TWeakObjectPtr<AActor> ExpectedTarget(ProtectedActor.Get());
	UAbilitySystemComponent* ASC = ExpectedTarget.IsValid()
		? UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(ExpectedTarget.Get()) : nullptr;
	const FGameplayAttribute Health = UWHCharacterAttributeSet::GetHealthAttribute();
	const bool bTargetDead = IsValid(ASC) && ASC->HasAttributeSetForAttribute(Health)
		&& ASC->GetNumericAttribute(Health) <= 0.f;
	const bool bTargetUnavailable = !ExpectedTarget.IsValid()
		|| ExpectedTarget->IsActorBeingDestroyed();

	if (bHasTargetBinding && bDestroyWithProtectedActor && (bTargetUnavailable || bTargetDead))
	{
		ClearProtection();
		Destroy();
		return;
	}

	const FWHOrbHealthViewStruct View = GetOrbHealthView();
	if (!View.bReady || View.bBroken || (View.bDamageable && View.Current <= 0.f)
		|| bTargetUnavailable || !IsValid(ASC) || bTargetDead || !Suppressors.IsEmpty())
	{
		ClearProtection();
		return;
	}

	if (AppliedASC.Get() == ASC && AppliedHandle.IsValid())
	{
		if (const FActiveGameplayEffect* Active = ASC->GetActiveGameplayEffect(AppliedHandle))
		{
			SetProtectionActive(!Active->bIsInhibited);
			return;
		}
	}

	ClearProtection();
	if (bEnding || IsActorBeingDestroyed() || !IsValid(ASC)
		|| ExpectedTarget.Get() != ProtectedActor.Get()) return;

	FGameplayEffectContextHandle Context = ASC->MakeEffectContext();
	Context.AddSourceObject(this);
	FGameplayEffectSpecHandle Spec = ASC->MakeOutgoingSpec(
		UWHOrbInvulnerabilityEffect::StaticClass(), 1.f, Context);
	if (!Spec.IsValid()) return;

	const TWeakObjectPtr<UAbilitySystemComponent> EffectTarget(ASC);
	const FActiveGameplayEffectHandle NewHandle =
		ASC->ApplyGameplayEffectSpecToSelf(*Spec.Data.Get());
	const FWHOrbHealthViewStruct CurrentView = GetOrbHealthView();

	// 태그 변경 콜백에서 종료나 대상 변경이 발생해도 효과를 남기지 않는다.
	if (bEnding || IsActorBeingDestroyed() || ExpectedTarget.Get() != ProtectedActor.Get()
		|| !EffectTarget.IsValid() || !Suppressors.IsEmpty() || CurrentView.bBroken
		|| (CurrentView.bDamageable && CurrentView.Current <= 0.f))
	{
		if (EffectTarget.IsValid() && NewHandle.IsValid())
			EffectTarget->RemoveActiveGameplayEffect(NewHandle);
		return;
	}
	AppliedASC = EffectTarget;
	AppliedHandle = NewHandle;
	SetProtectionActive(AppliedHandle.IsValid());
}

void AWHProtectionOrb::ClearProtection()
{
	UAbilitySystemComponent* ASC = AppliedASC.Get();
	const FActiveGameplayEffectHandle Handle = AppliedHandle;
	AppliedASC.Reset();
	AppliedHandle = FActiveGameplayEffectHandle();
	SetProtectionActive(false);
	if (IsValid(ASC) && Handle.IsValid()) ASC->RemoveActiveGameplayEffect(Handle);
}

void AWHProtectionOrb::SetProtectionActive(bool bActive)
{
	if (bProtectionActive == bActive) return;
	bProtectionActive = bActive;
	OnRep_ProtectionActive();
	ForceNetUpdate();
}

float AWHProtectionOrb::GetProtectionBodyRadius() const
{
	return ProtectionBody ? ProtectionBody->GetScaledSphereRadius() : 0.f;
}

void AWHProtectionOrb::UpdateProtectionBody()
{
	const float Radius = FMath::Max(1.f, ProtectionMode == EWHOrbProtectionModeType::Shield
		? ShieldRadius : CompanionRadius);
	if (!FMath::IsNearlyEqual(ProtectionBody->GetUnscaledSphereRadius(), Radius))
		ProtectionBody->SetSphereRadius(Radius);
	const FWHOrbHealthViewStruct View = GetOrbHealthView();
	const bool bCanHit = !bEnding && !IsActorBeingDestroyed() && View.bReady
		&& View.bDamageable && !View.bBroken && View.Current > 0.f
		&& (ProtectionMode != EWHOrbProtectionModeType::Shield || bProtectionActive);
	ProtectionBody->SetCollisionEnabled(bCanHit
		? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
}

void AWHProtectionOrb::OnRep_ProtectionActive()
{
	UpdateProtectionBody();
}

void AWHProtectionOrb::OnRep_ProtectedActor()
{
	ClearMovementIgnores();
	UpdateTargetMoveIgnore();
	IgnoreExistingProjectiles();
	UpdateProtectionBody();
}

void AWHProtectionOrb::UpdateTargetMoveIgnore()
{
	UPrimitiveComponent* Root = IsValid(ProtectedActor.Get())
		? Cast<UPrimitiveComponent>(ProtectedActor->GetRootComponent()) : nullptr;
	if (IgnoredTargetRoot.Get() == Root) return;
	if (bAddedTargetMoveIgnore && IgnoredTargetRoot.IsValid())
		IgnoredTargetRoot->IgnoreActorWhenMoving(this, false);
	IgnoredTargetRoot = Root;
	bAddedTargetMoveIgnore = false;
	if (Root && !Root->GetMoveIgnoreActors().Contains(this))
	{
		Root->IgnoreActorWhenMoving(this, true);
		bAddedTargetMoveIgnore = true;
	}
}

void AWHProtectionOrb::AddOwnProtectionToIgnoreList(
	const AActor* Attacker, FCollisionQueryParams& QueryParams)
{
	if (!IsValid(Attacker) || !Attacker->GetWorld()) return;
	for (TActorIterator<AWHProtectionOrb> It(Attacker->GetWorld()); It; ++It)
		if (IsValid(*It) && !It->IsActorBeingDestroyed() && It->GetProtectedActor() == Attacker)
			QueryParams.AddIgnoredActor(*It);
}

void AWHProtectionOrb::RegisterOutgoingAttack(
	AActor* AttackActor,
	const AActor* Attacker)
{
	if (!IsValid(AttackActor)
		|| !IsValid(Attacker)
		|| !Attacker->GetWorld())
	{
		return;
	}

	for (TActorIterator<AWHProtectionOrb> It(
			Attacker->GetWorld()); It; ++It)
	{
		AWHProtectionOrb* Orb = *It;

		if (IsValid(Orb)
			&& !Orb->IsActorBeingDestroyed()
			&& Orb->IsFriendlyProtectionActor(Attacker))
		{
			Orb->IgnoreOutgoingAttackActor(AttackActor);
		}
	}
}

void AWHProtectionOrb::IgnoreOutgoingAttackActor(AActor* AttackActor)
{
	if (!IsValid(AttackActor) || AttackActor == this) return;
	UPrimitiveComponent* Collision = nullptr;
	if (UProjectileMovementComponent* Movement =
		AttackActor->FindComponentByClass<UProjectileMovementComponent>())
		Collision = Cast<UPrimitiveComponent>(Movement->UpdatedComponent);
	if (!Collision) Collision = Cast<UPrimitiveComponent>(AttackActor->GetRootComponent());
	if (Collision && !Collision->GetMoveIgnoreActors().Contains(this))
	{
		Collision->IgnoreActorWhenMoving(this, true);
		IgnoredProjectileRoots.Add(Collision);
	}
}

void AWHProtectionOrb::HandleActorSpawned(AActor* Actor)
{
	if (!IsValid(Actor)
		|| Actor == this
		|| Actor->IsActorBeingDestroyed())
	{
		return;
	}

	// 캐릭터 이동은 보호 대상 여부와 관계없이 통과시킨다.
	if (Cast<APawn>(Actor))
	{
		IgnoreOutgoingAttackActor(Actor);
		return;
	}

	// 이동 컴포넌트로 움직이는 투사체를 처리한다.
	if (!Actor->FindComponentByClass<UProjectileMovementComponent>())
	{
		return;
	}

	const AActor* Shooter = Actor->GetInstigator();

	if (!Shooter)
	{
		Shooter = Actor->GetOwner();
	}

	if (IsFriendlyProtectionActor(Shooter))
	{
		IgnoreOutgoingAttackActor(Actor);
	}
}

void AWHProtectionOrb::IgnoreExistingProjectiles()
{
	if (!GetWorld()) return;
	for (TActorIterator<AActor> It(GetWorld()); It; ++It) HandleActorSpawned(*It);
}

void AWHProtectionOrb::ClearMovementIgnores()
{
	if (bAddedTargetMoveIgnore && IgnoredTargetRoot.IsValid())
		IgnoredTargetRoot->IgnoreActorWhenMoving(this, false);
	IgnoredTargetRoot.Reset();
	bAddedTargetMoveIgnore = false;
	for (const TWeakObjectPtr<UPrimitiveComponent>& Entry : IgnoredProjectileRoots)
		if (Entry.IsValid()) Entry->IgnoreActorWhenMoving(this, false);
	IgnoredProjectileRoots.Reset();
}

void AWHProtectionOrb::HandleSourceBroken(AWHRoomLightOrb* BrokenOrb)
{
	ClearProtection();
	if (IsValid(ProtectedActor.Get())) OnProtectionBroken.Broadcast(ProtectedActor.Get(), this);
}

void AWHProtectionOrb::EndPlay(const EEndPlayReason::Type Reason)
{
	bEnding = true;
	if (GetWorld()) GetWorld()->RemoveOnActorSpawnedHandler(ActorSpawnHandle);
	OnOrbBroken.RemoveDynamic(this, &AWHProtectionOrb::HandleSourceBroken);
	ClearProtection();
	ClearMovementIgnores();
	UpdateProtectionBody();
	Super::EndPlay(Reason);
}

bool AWHProtectionOrb::IsEligibleProtectionTarget(
    AActor* Candidate) const
{
    if (!IsValid(Candidate)
        || Candidate == this
        || Candidate->IsActorBeingDestroyed())
    {
        return false;
    }

    UAbilitySystemComponent* ASC =
        UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(
            Candidate);

    if (!IsValid(ASC))
    {
        return false;
    }

    const FGameplayAttribute Health =
        UWHCharacterAttributeSet::GetHealthAttribute();

    if (ASC->HasAttributeSetForAttribute(Health)
        && ASC->GetNumericAttribute(Health) <= 0.f)
    {
        return false;
    }

    return true;
}

AActor* AWHProtectionOrb::FindAutomaticProtectionTarget() const
{
    // 특정 액터를 지정했다면 다른 대상으로 임의 변경하지 않는다.
    if (PreferredProtectionTarget.Get() != nullptr)
    {
        return IsEligibleProtectionTarget(
            PreferredProtectionTarget.Get())
            ? PreferredProtectionTarget.Get()
            : nullptr;
    }

    // 일반 오브젝트 등 별도 클래스를 대상으로 사용할 때.
    if (ProtectionTargetClass)
    {
        UWorld* World = GetWorld();
        if (!World)
        {
            return nullptr;
        }

        AActor* Nearest = nullptr;
        float BestDistanceSquared = TNumericLimits<float>::Max();

        for (TActorIterator<AActor> It(World); It; ++It)
        {
            AActor* Candidate = *It;

            if (!Candidate->IsA(ProtectionTargetClass.Get())
                || !IsEligibleProtectionTarget(Candidate))
            {
                continue;
            }

            const float DistanceSquared = FVector::DistSquared(
                GetOrbWorldLocation(),
                Candidate->GetActorLocation());

            if (DistanceSquared < BestDistanceSquared)
            {
                BestDistanceSquared = DistanceSquared;
                Nearest = Candidate;
            }
        }

        return Nearest;
    }

    // 몬스터와 플레이어는 기존 구슬의 검색 기능을 재사용한다.
    if (MovementMode == EWHLightOrbMovementMode::FollowMonster
        || MovementMode == EWHLightOrbMovementMode::FollowPlayer)
    {
        AActor* Candidate = FindMovementTarget();

        return IsEligibleProtectionTarget(Candidate)
            ? Candidate
            : nullptr;
    }

    return nullptr;
}

bool AWHProtectionOrb::ConsumeBySuppressor()
{
	if (!HasAuthority() || bEnding || IsActorBeingDestroyed())
	{
		return false;
	}

	bEnding = true;

	SetActorEnableCollision(false);
	SetActorHiddenInGame(true);

	ClearProtection();
	Destroy();

	return true;
}


bool AWHProtectionOrb::IsFriendlyProtectionActor(
	const AActor* OtherActor) const
{
	const AActor* Target = ProtectedActor.Get();

	if (!IsValid(Target) || !IsValid(OtherActor))
	{
		return false;
	}

	if (Target == OtherActor)
	{
		return true;
	}

	// 현재 몬스터 클래스끼리는 같은 편으로 취급한다.
	if (Cast<AWHMonsterCharacterBase>(Target)
		&& Cast<AWHMonsterCharacterBase>(OtherActor))
	{
		return true;
	}

	const AWHCharacter* TargetPlayer = Cast<AWHCharacter>(Target);
	const AWHCharacter* OtherPlayer = Cast<AWHCharacter>(OtherActor);

	if (TargetPlayer && OtherPlayer)
	{
		const FGameplayTag TargetTeam = TargetPlayer->GetTeamTag();
		const FGameplayTag OtherTeam = OtherPlayer->GetTeamTag();

		return TargetTeam.IsValid()
			&& OtherTeam.IsValid()
			&& TargetTeam.MatchesTagExact(OtherTeam);
	}

	return false;
}