#include "WHBreakableProp.h"

#include "WHBreakableComponent.h"
#include "WH/AbilitySystem/Attribute/WHCharacterAttributeSet.h"
#include "WH/Characters/WHCharacter.h"
#include "AbilitySystemComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/Controller.h"
#include "GameplayEffect.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"

AWHBreakableProp::AWHBreakableProp()
{
	bReplicates = true;
	SetReplicateMovement(true);
	PrimaryActorTick.bCanEverTick = false;
	AutoPossessAI = EAutoPossessAI::Disabled;
	AutoPossessPlayer = EAutoReceiveInput::Disabled;
	AIControllerClass = nullptr;
	bCanAffectNavigationGeneration = false;

	PropMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PropMesh"));
	SetRootComponent(PropMesh);
	PropMesh->SetMobility(EComponentMobility::Movable);
	PropMesh->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	PropMesh->SetGenerateOverlapEvents(true);
	Breakable = CreateDefaultSubobject<UWHBreakableComponent>(TEXT("Breakable"));
	Breakable->AllowSource(EWHBreakSourceType::PlayerAttack);
	PropAbilitySystem = CreateDefaultSubobject<UAbilitySystemComponent>(TEXT("PropAbilitySystem"));
	PropAbilitySystem->SetIsReplicated(true);
	PropAbilitySystem->SetReplicationMode(EGameplayEffectReplicationMode::Minimal);
	PropAttributes = CreateDefaultSubobject<UWHCharacterAttributeSet>(TEXT("PropAttributes"));
}

UAbilitySystemComponent* AWHBreakableProp::GetAbilitySystemComponent() const
{
	return PropAbilitySystem;
}

void AWHBreakableProp::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	ApplyAppearance();
}

void AWHBreakableProp::BeginPlay()
{
	Super::BeginPlay();
	PropAbilitySystem->AddAttributeSetSubobject(PropAttributes.Get());
	PropAbilitySystem->InitAbilityActorInfo(this, this);
	ApplyAppearance();
	if (!HasAuthority()) return;

	PropAttributes->InitMaxHealth(FMath::Max(1.f, MaxHealth));
	PropAttributes->InitHealth(PropAttributes->GetMaxHealth());
	PropAttributes->InitDefense(0.f);
	CurrentHealth = PropAttributes->GetHealth();
	PropAbilitySystem->GetGameplayAttributeValueChangeDelegate(UWHCharacterAttributeSet::GetHealthAttribute())
		.AddUObject(this, &ThisClass::HandleHealthChanged);
	const TWeakObjectPtr<AWHBreakableProp> WeakThis(this);
	PropAbilitySystem->GameplayEffectApplicationQueries.Add(FGameplayEffectApplicationQuery::CreateLambda(
		[WeakThis](const FActiveGameplayEffectsContainer& Container, const FGameplayEffectSpec& Spec)
		{
			return WeakThis.IsValid() && WeakThis->CanApplyEffect(Container, Spec);
		}));
	ForceNetUpdate();
}

bool AWHBreakableProp::CanApplyEffect(const FActiveGameplayEffectsContainer& Container, const FGameplayEffectSpec& Spec) const
{
	const UAbilitySystemComponent* SourceASC = Spec.GetContext().GetOriginalInstigatorAbilitySystemComponent();
	AActor* Attacker = SourceASC ? SourceASC->GetAvatarActor() : Spec.GetContext().GetOriginalInstigator();
	if (!HasAuthority() || bBroken || bBreakQueued || IsActorBeingDestroyed() || !IsValid(Attacker)
		|| !Attacker->IsA<AWHCharacter>()) return false;
	FWHBreakRequestStruct Request;
	Request.Source = EWHBreakSourceType::PlayerAttack;
	Request.InstigatorActor = Attacker;
	Spec.GetAllAssetTags(Request.AttackTags);
	return Breakable->CanAcceptBreakRequest(Request);
}

float AWHBreakableProp::TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent,
	AController* EventInstigator, AActor* DamageCauser)
{
	AActor* Attacker = EventInstigator ? EventInstigator->GetPawn() : nullptr;
	if (!Attacker && DamageCauser) Attacker = DamageCauser->GetInstigator();
	if (!Attacker) Attacker = DamageCauser;
	if (!HasAuthority() || bBroken || bBreakQueued || IsActorBeingDestroyed() || !IsValid(Attacker)
		|| !Attacker->IsA<AWHCharacter>() || !FMath::IsFinite(DamageAmount) || DamageAmount <= 0.f) return 0.f;
	FWHBreakRequestStruct Request;
	Request.Source = EWHBreakSourceType::PlayerAttack;
	Request.InstigatorActor = Attacker;
	if (!Breakable->CanAcceptBreakRequest(Request)) return 0.f;
	const float Applied = FMath::Min(CurrentHealth, DamageAmount);
	PropAbilitySystem->ApplyModToAttribute(UWHCharacterAttributeSet::GetHealthAttribute(), EGameplayModOp::Additive, -Applied);
	return Applied;
}

void AWHBreakableProp::HandleHealthChanged(const FOnAttributeChangeData& Data)
{
	CurrentHealth = FMath::Clamp(Data.NewValue, 0.f, PropAttributes->GetMaxHealth());
	ForceNetUpdate();
	if (CurrentHealth <= 0.f && !bBroken && !bBreakQueued)
	{
		// Finish after GAS has completed damage callbacks for this hit.
		bBreakQueued = true;
		BreakTimer = GetWorldTimerManager().SetTimerForNextTick(this, &ThisClass::FinishBreak);
	}
}

void AWHBreakableProp::FinishBreak()
{
	if (!HasAuthority() || bBroken || !bBreakQueued || IsActorBeingDestroyed()) return;
	bBroken = true;
	bBreakQueued = false;
	PropAbilitySystem->CancelAllAbilities();
	PropAbilitySystem->RemoveActiveEffects(FGameplayEffectQuery());
	ApplyAppearance();
	ForceNetUpdate();
	OnBroken.Broadcast(this);
}

void AWHBreakableProp::ApplyAppearance()
{
	PropMesh->SetStaticMesh(bBroken ? RuinedMesh.Get() : IntactMesh.Get());
	// This actor is a damageable Pawn; Pawn-only area queries must include its mesh too.
	PropMesh->SetCollisionObjectType(ECC_Pawn);
	PropMesh->SetCollisionEnabled(PropMesh->GetStaticMesh() ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
	// Optional room-authored doorway covers must disappear with the intact structure on every peer.
	if (bBroken)
	{
		TInlineComponentArray<UPrimitiveComponent*> Components(this);
		for (UPrimitiveComponent* Component : Components)
			if (Component->ComponentHasTag(TEXT("BreakableIntactOnly")))
			{
				Component->SetVisibility(false, true);
				Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			}
	}
}

void AWHBreakableProp::OnRep_Broken()
{
	ApplyAppearance();
}

void AWHBreakableProp::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AWHBreakableProp, CurrentHealth);
	DOREPLIFETIME(AWHBreakableProp, bBroken);
}

void AWHBreakableProp::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(BreakTimer);
	PropAbilitySystem->GetGameplayAttributeValueChangeDelegate(UWHCharacterAttributeSet::GetHealthAttribute()).RemoveAll(this);
	Super::EndPlay(EndPlayReason);
}
