#include "WHBossMonsterBase.h"

#include "AbilitySystemComponent.h"
#include "GameplayAbilitySpec.h"

#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "WH/AbilitySystem/Attribute/WHCharacterAttributeSet.h"
#include "WH/Boss/Ability/WHGA_BossCharge.h"

AWHBossMonsterBase::AWHBossMonsterBase()
{
	PrimaryActorTick.bCanEverTick = false;
	
	// 서버의 보스 이동을 클라이언트에 복제
	bReplicates = true;
	SetReplicateMovement(true);

	// 보스가 카메라 암을 밀어내지 않게 한다 (Pawn 프리셋은 Camera를 Block)
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	GetMesh()->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);

	AbilitySystemComponent = CreateDefaultSubobject<UAbilitySystemComponent>(TEXT("AbilitySystemComponent"));
	AbilitySystemComponent->SetIsReplicated(true);
	AbilitySystemComponent->SetReplicationMode(EGameplayEffectReplicationMode::Minimal);
	
	AttributeSet = CreateDefaultSubobject<UWHCharacterAttributeSet>(TEXT("AttributeSet"));
	
	BossChargeAbilityClass = UWHGA_BossCharge::StaticClass();
}

UAbilitySystemComponent* AWHBossMonsterBase::GetAbilitySystemComponent() const
{
	return AbilitySystemComponent;
}

void AWHBossMonsterBase::BeginPlay()
{
	Super::BeginPlay();
	
	/*if (IsValid(AbilitySystemComponent) == false)
	{
		return;
	}
	AbilitySystemComponent->InitAbilityActorInfo(this, this);
	InitializeBossStats();*/
}

void AWHBossMonsterBase::PossessedBy(AController* NewController)
{
	Super::PossessedBy(NewController);
	
	if (IsValid(AbilitySystemComponent) == false)
	{
		return;
	}
	AbilitySystemComponent->InitAbilityActorInfo(this, this);
	InitializeBossStats();
	GiveBossAbilities();
}

void AWHBossMonsterBase::GiveBossAbilities()
{
	if (HasAuthority() == false) return;
	if (IsValid(AbilitySystemComponent) == false) return;
	if (IsValid(BossChargeAbilityClass) == false) return;

	// 재빙의 시 중복 부여 방지
	if (AbilitySystemComponent->FindAbilitySpecFromClass(BossChargeAbilityClass))
	{
		return;
	}

	AbilitySystemComponent->GiveAbility(FGameplayAbilitySpec(
			BossChargeAbilityClass,
			1,
			INDEX_NONE,
			this));
}

void AWHBossMonsterBase::InitializeBossStats()
{
	if (HasAuthority() == false)
	{
		return;
	}

	// 초기값 범위 보정
	const float MaxHealth = FMath::Max(1.f, InitialMaxHealth);
	const float AttackPower = FMath::Max(0.f, InitialAttackPower);
	const float Defense = FMath::Max(0.f, InitialDefense);
	const float MoveSpeed = FMath::Max(0.f, InitialMoveSpeed);

	// 최대 체력을 먼저 설정
	AttributeSet->InitMaxHealth(MaxHealth);
	AttributeSet->InitHealth(MaxHealth);

	AttributeSet->InitAttackPower(AttackPower);
	AttributeSet->InitDefense(Defense);
	AttributeSet->InitMoveSpeed(MoveSpeed);

	// 이동 속도 속성을 실제 이동 컴포넌트에 적용
	GetCharacterMovement()->MaxWalkSpeed = MoveSpeed;
}
