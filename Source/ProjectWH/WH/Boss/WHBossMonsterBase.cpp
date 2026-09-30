#include "WHBossMonsterBase.h"

#include "Abilities/GameplayAbility.h"
#include "AbilitySystemComponent.h"
#include "AIController.h"
#include "BrainComponent.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameplayAbilitySpec.h"
#include "Net/UnrealNetwork.h"
#include "WH/AbilitySystem/Attribute/WHCharacterAttributeSet.h"

AWHBossMonsterBase::AWHBossMonsterBase()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;
	SetReplicateMovement(true);
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;
	AIControllerClass = AAIController::StaticClass();
	bUseControllerRotationYaw = false;
	GetCharacterMovement()->bOrientRotationToMovement = true;
	GetCharacterMovement()->MaxWalkSpeed = InitialMoveSpeed;

	AbilitySystemComponent = CreateDefaultSubobject<UAbilitySystemComponent>(TEXT("AbilitySystemComponent"));
	AbilitySystemComponent->SetIsReplicated(true);
	AbilitySystemComponent->SetReplicationMode(EGameplayEffectReplicationMode::Minimal);
	AttributeSet = CreateDefaultSubobject<UWHCharacterAttributeSet>(TEXT("AttributeSet"));
}

UAbilitySystemComponent* AWHBossMonsterBase::GetAbilitySystemComponent() const
{
	return AbilitySystemComponent;
}

void AWHBossMonsterBase::BeginPlay()
{
	Super::BeginPlay();
	AbilitySystemComponent->InitAbilityActorInfo(this, this);
	if (HasAuthority() == true)
	{
		InitializeStats();
	}
	HealthDelegateHandle = AbilitySystemComponent->GetGameplayAttributeValueChangeDelegate(
		UWHCharacterAttributeSet::GetHealthAttribute()).AddUObject(this, &ThisClass::HandleHealthChanged);
	MaxHealthDelegateHandle = AbilitySystemComponent->GetGameplayAttributeValueChangeDelegate(
		UWHCharacterAttributeSet::GetMaxHealthAttribute()).AddUObject(this, &ThisClass::HandleMaxHealthChanged);
	MoveSpeedDelegateHandle = AbilitySystemComponent->GetGameplayAttributeValueChangeDelegate(
		UWHCharacterAttributeSet::GetMoveSpeedAttribute()).AddUObject(this, &ThisClass::HandleMoveSpeedChanged);

	if (bIsDead == true)
	{
		ApplyDeathState();
		return;
	}
	if (HasAuthority() == false)
	{
		return;
	}
	for (const TSubclassOf<UGameplayAbility>& AbilityClass : StartupAbilities)
	{
		if (bIsDead == true) break;
		if (AbilityClass && AbilitySystemComponent->FindAbilitySpecFromClass(AbilityClass)  == nullptr)
		{
			AbilitySystemComponent->GiveAbility(FGameplayAbilitySpec(AbilityClass, 1, INDEX_NONE, this));
		}
	}
	if (bIsDead == false) OnBossReady();
}

void AWHBossMonsterBase::InitializeStats()
{
	const float Maximum = FMath::Max(1.f, InitialMaxHealth);
	AttributeSet->InitMaxHealth(Maximum);
	AttributeSet->InitHealth(Maximum);
	AttributeSet->InitAttackPower(FMath::Max(0.f, InitialAttackPower));
	AttributeSet->InitDefense(FMath::Max(0.f, InitialDefense));
	AttributeSet->InitMoveSpeed(FMath::Max(0.f, InitialMoveSpeed));
	GetCharacterMovement()->MaxWalkSpeed = AttributeSet->GetMoveSpeed();
}

void AWHBossMonsterBase::HandleHealthChanged(const FOnAttributeChangeData& Data)
{
	// 공유된 AttributeSet의 플레이어 전용 사망 캐스팅이 이 액터를 처리하지 않음.
	if (HasAuthority() == true
		&& Data.NewValue <= 0.f
		&& bIsDead == false)
	{
		HandleDeath();
	}
	OnHealthChanged.Broadcast(GetHealth(), GetMaxHealth());
}

void AWHBossMonsterBase::HandleMaxHealthChanged(const FOnAttributeChangeData& Data)
{
	OnHealthChanged.Broadcast(GetHealth(), GetMaxHealth());
}

void AWHBossMonsterBase::HandleMoveSpeedChanged(const FOnAttributeChangeData& Data)
{
	// 서버에서 이동속도 바꿈
	if (bIsDead == false)
	{
		GetCharacterMovement()->MaxWalkSpeed = FMath::Max(0.f, Data.NewValue);
	}
}

void AWHBossMonsterBase::HandleDeath()
{
	if (HasAuthority() == false || bIsDead == true) return;
	
	bIsDead = true;
	
	const FGameplayTag DeadTag = FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Dead"), false);
	if (DeadTag.IsValid())
	{
		AbilitySystemComponent->AddLooseGameplayTag(DeadTag, 1, EGameplayTagReplicationState::TagAndCountToAll);
	}
	
	if (AAIController* AI = Cast<AAIController>(GetController()))
	{
		if (UBrainComponent* Brain = AI->GetBrainComponent()) Brain->StopLogic(TEXT("Boss died"));
		AI->StopMovement();
		AI->ClearFocus(EAIFocusPriority::Gameplay);
	}
	
	AbilitySystemComponent->CancelAllAbilities();
	AbilitySystemComponent->ClearAllAbilities();
	ApplyDeathState();
	ForceNetUpdate();
}

void AWHBossMonsterBase::OnRep_IsDead()
{
	if (bIsDead == true) ApplyDeathState();
}

void AWHBossMonsterBase::ApplyDeathState()
{
	if (bDeathStateApplied == true) return;
	
	bDeathStateApplied = true;
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->DisableMovement();
	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	OnDeath();
}

void AWHBossMonsterBase::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	AbilitySystemComponent->GetGameplayAttributeValueChangeDelegate(
		UWHCharacterAttributeSet::GetHealthAttribute()).Remove(HealthDelegateHandle);
	AbilitySystemComponent->GetGameplayAttributeValueChangeDelegate(
		UWHCharacterAttributeSet::GetMaxHealthAttribute()).Remove(MaxHealthDelegateHandle);
	AbilitySystemComponent->GetGameplayAttributeValueChangeDelegate(
		UWHCharacterAttributeSet::GetMoveSpeedAttribute()).Remove(MoveSpeedDelegateHandle);
	if (HasAuthority()) AbilitySystemComponent->CancelAllAbilities();
	Super::EndPlay(EndPlayReason);
}

void AWHBossMonsterBase::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AWHBossMonsterBase, bIsDead);
}

float AWHBossMonsterBase::GetHealth() const
{
	return AttributeSet ? AttributeSet->GetHealth() : 0.f;
}

float AWHBossMonsterBase::GetMaxHealth() const
{
	return AttributeSet ? AttributeSet->GetMaxHealth() : 0.f;
}

float AWHBossMonsterBase::GetHealthPercent() const
{
	const float Maximum = GetMaxHealth();
	
	return Maximum > 0.f ? FMath::Clamp(GetHealth() / Maximum, 0.f, 1.f) : 0.f;
}
