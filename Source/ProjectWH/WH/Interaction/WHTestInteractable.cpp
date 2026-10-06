#include "WHTestInteractable.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "WH/AbilitySystem/Attribute/WHCharacterAttributeSet.h"
#include "WH/Characters/WHCharacter.h"

namespace
{
	FText GetTestTypeText(EWHTestInteractType Type)
	{
		switch (Type)
		{
		case EWHTestInteractType::ToggleInvulnerable:	return NSLOCTEXT("WHTest", "Invulnerable", "무적 켜기/끄기");
		case EWHTestInteractType::AddAttackPower:		return NSLOCTEXT("WHTest", "AttackPower", "공격력 +100");
		default:										return NSLOCTEXT("WHTest", "Kill", "즉사");
		}
	}
}

void UWHTestInteractableComponent::SetTestType(EWHTestInteractType InType)
{
	TestType = InType;
	InteractionText = GetTestTypeText(InType);
}

void UWHTestInteractableComponent::Interact(APawn* Instigator)
{
	UAbilitySystemComponent* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Instigator);
	if (!ASC)
	{
		return;
	}

	switch (TestType)
	{
	case EWHTestInteractType::ToggleInvulnerable:
	{
		// 구르기 무적과 같은 태그. 모든 피해 경로가 이 태그를 확인한다
		const FGameplayTag InvulnerableTag = FGameplayTag::RequestGameplayTag(TEXT("State.Buff.Invulnerable"), false);
		const bool bOn = ASC->GetTagCount(InvulnerableTag) == 0;
		ASC->SetLooseGameplayTagCount(InvulnerableTag, bOn ? 1 : 0, EGameplayTagReplicationState::TagAndCountToAll);
		UE_LOG(LogTemp, Log, TEXT("[WHTest] Invulnerable %s: %s"), bOn ? TEXT("ON") : TEXT("OFF"), *GetNameSafe(Instigator));
		break;
	}
	case EWHTestInteractType::AddAttackPower:
	{
		const FGameplayAttribute Attribute = UWHCharacterAttributeSet::GetAttackPowerAttribute();
		ASC->SetNumericAttributeBase(Attribute, ASC->GetNumericAttributeBase(Attribute) + AttackPowerAmount);
		UE_LOG(LogTemp, Log, TEXT("[WHTest] AttackPower -> %.0f: %s"), ASC->GetNumericAttribute(Attribute), *GetNameSafe(Instigator));
		break;
	}
	case EWHTestInteractType::Kill:
		if (AWHCharacter* Character = Cast<AWHCharacter>(Instigator))
		{
			ASC->SetNumericAttributeBase(UWHCharacterAttributeSet::GetHealthAttribute(), 0.f);
			Character->HandleDeath();
		}
		break;
	}
}

AWHTestInteractable::AWHTestInteractable()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;

	// 캐릭터가 WorldDynamic 충돌체로 상호작용 대상을 찾는다
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetCollisionProfileName(UCollisionProfile::BlockAllDynamic_ProfileName);
	RootComponent = Mesh;

	Label = CreateDefaultSubobject<UTextRenderComponent>(TEXT("Label"));
	Label->SetupAttachment(Mesh);
	Label->SetRelativeLocation(FVector(0.f, 0.f, 160.f));
	Label->SetHorizontalAlignment(EHTA_Center);
	Label->SetWorldSize(36.f);
	Label->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	TestComponent = CreateDefaultSubobject<UWHTestInteractableComponent>(TEXT("TestComponent"));
	TestComponent->SetTestType(TestComponent->TestType);
}

void AWHTestInteractable::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	TestComponent->SetTestType(TestComponent->TestType);

	// TextRender는 데디 서버에서 로드되지 않아 null이다
	if (!Label)
	{
		return;
	}
	// TextRender 기본 폰트는 한글이 없어서 머리 위 글자는 영문으로 둔다 (상호작용 안내는 한글)
	static const TCHAR* LabelTexts[] = { TEXT("INVULNERABLE"), TEXT("ATK +100"), TEXT("KILL") };
	Label->SetText(FText::FromString(LabelTexts[static_cast<uint8>(TestComponent->TestType)]));
}
