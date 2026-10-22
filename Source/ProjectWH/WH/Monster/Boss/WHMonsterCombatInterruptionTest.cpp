#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "WHChampionAIController.h"
#include "WHChampionCombatComponent.h"
#include "WH/Monster/WHMonsterCharacterBase.h"
#include "WH/Monster/Shaman/WHShamanPoisonRain.h"
#include "WH/Monster/Ability/WHMonsterAbility_Stagger.h"
#include "WH/AbilitySystem/Attribute/WHCharacterAttributeSet.h"
#include "AbilitySystemComponent.h"
#include "Animation/AnimMontage.h"
#include "GameplayEffect.h"
#include "BrainComponent.h"
#include "Engine/World.h"
#include "GameplayEffectExtension.h"
#include "Misc/ScopeExit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWHMonsterCombatInterruptionTest,
	"ProjectWH.Monster.Combat.Interruption",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWHMonsterCombatInterruptionTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	World->CreateAISystem();
	FActorSpawnParameters Spawn;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	auto* Monster = World->SpawnActor<AWHMonsterCharacterBase>(Spawn);
	auto* ASC = Monster->GetAbilitySystemComponent();
	ASC->InitAbilityActorInfo(Monster, Monster);
	ASC->AddAttributeSetSubobject(CastChecked<UWHCharacterAttributeSet>(
		Monster->GetDefaultSubobjectByName(TEXT("AttributeSet"))));
	ASC->SetNumericAttributeBase(UWHCharacterAttributeSet::GetMaxHealthAttribute(), 100.f);
	ASC->SetNumericAttributeBase(UWHCharacterAttributeSet::GetHealthAttribute(), 100.f);
	Monster->SpeciesTag = FGameplayTag::RequestGameplayTag(TEXT("Monster.Species.Goblin"));
	Monster->bEnableHealthStagger = false;
	const auto Handle = ASC->GiveAbility(FGameplayAbilitySpec(UWHMonsterAbility_Stagger::StaticClass(), 1));
	const auto Stagger = FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Staggered"));
	const auto ClearStagger = [&]()
	{
		ASC->RemoveActiveEffectsWithGrantedTags(FGameplayTagContainer(Stagger));
	};

	// 1/3 체력 구간을 넘지 않는 작은 피해도 실제 경직 GA가 발동해야 함
	FOnAttributeChangeData Damage;
	Damage.OldValue = 100.f;
	Damage.NewValue = 99.f;
	Monster->HandleHealthChanged(Damage);
	TestTrue(TEXT("Small damage applies stagger"), ASC->HasMatchingGameplayTag(Stagger));
	TestTrue(TEXT("Stagger ability is active"), ASC->FindAbilitySpecFromHandle(Handle)->IsActive());
	ClearStagger();
	TestFalse(TEXT("Removing effect ends stagger ability"), ASC->FindAbilitySpecFromHandle(Handle)->IsActive());

	Damage.NewValue = 100.f;
	Monster->HandleHealthChanged(Damage);
	TestFalse(TEXT("Unchanged health does not stagger"), ASC->HasMatchingGameplayTag(Stagger));
	Damage.NewValue = 101.f;
	Monster->HandleHealthChanged(Damage);
	TestFalse(TEXT("Healing does not stagger"), ASC->HasMatchingGameplayTag(Stagger));


	// 근접 평타 전용 태그가 없는 피해도 정면에서 막으면 일반 경직으로 넘어가지 않아야 함
	auto* Attacker = World->SpawnActor<AWHMonsterCharacterBase>(Spawn);
	auto* SourceASC = Attacker->GetAbilitySystemComponent();
	SourceASC->InitAbilityActorInfo(Attacker, Attacker);
	Monster->SetActorLocation(FVector::ZeroVector);
	Monster->SetActorRotation(FRotator::ZeroRotator);
	Attacker->SetActorLocation(FVector(200.f, 0.f, 0.f));
	Monster->bCanBlock = true;
	Monster->BlockHitMontage = NewObject<UAnimMontage>();
	FGameplayEffectContextHandle Context = SourceASC->MakeEffectContext();
	FGameplayEffectSpec Spec(GetDefault<UGameplayEffect>(), Context, 1.f);
	FGameplayModifierEvaluatedData Evaluated(UWHCharacterAttributeSet::GetHealthAttribute(), EGameplayModOp::Additive, -1.f);
	FGameplayEffectModCallbackData ModData(Spec, Evaluated, *ASC);
	Damage.GEModData = &ModData;
	Damage.OldValue = 100.f;
	Damage.NewValue = 99.f;
	TestTrue(TEXT("정면 피해 테스트 가드 시작"), Monster->StartBlocking());
	Monster->HandleHealthChanged(Damage);
	TestTrue(TEXT("원거리·스킬처럼 근접 전용 태그가 없는 정면 피해도 가드 유지"), Monster->IsBlocking());
	TestFalse(TEXT("정면 방어는 일반 피격 경직 없음"), ASC->HasMatchingGameplayTag(Stagger));
	Monster->HandleHealthChanged(Damage);
	TestTrue(TEXT("방어 몽타주 재생 제한 중 연타도 가드 유지"), Monster->IsBlocking());
	TestFalse(TEXT("연타도 일반 피격 경직 없음"), ASC->HasMatchingGameplayTag(Stagger));

	// 뒤에서 맞거나 공격자를 알 수 없는 피해까지 방어 처리하면 안 됨
	Attacker->SetActorLocation(FVector(-200.f, 0.f, 0.f));
	Monster->HandleHealthChanged(Damage);
	TestFalse(TEXT("후방 피해는 가드 해제"), Monster->IsBlocking());
	TestTrue(TEXT("후방 피해는 기존 피격 경직"), ASC->HasMatchingGameplayTag(Stagger));
	ClearStagger();
	Monster->StartBlocking();
	Damage.GEModData = nullptr;
	Monster->HandleHealthChanged(Damage);
	TestFalse(TEXT("공격자가 없는 피해는 정면 방어로 취급하지 않음"), Monster->IsBlocking());
	ClearStagger();

	// 정면 방어 중에도 체력 1/3 구간 대경직은 우선 처리
	Attacker->SetActorLocation(FVector(200.f, 0.f, 0.f));
	Monster->bEnableHealthStagger = true;
	Monster->StartBlocking();
	Damage.GEModData = &ModData;
	Damage.NewValue = 60.f;
	Monster->HandleHealthChanged(Damage);
	TestFalse(TEXT("체력 구간 대경직은 정면 방어도 해제"), Monster->IsBlocking());
	TestTrue(TEXT("체력 구간 대경직 GA 발동"), ASC->FindAbilitySpecFromHandle(Handle)->IsActive());
	ClearStagger();
	Monster->bEnableHealthStagger = false;
	Damage.GEModData = nullptr;

	auto* AI = World->SpawnActor<AWHChampionAIController>(Spawn);
	AI->Possess(Monster);
	auto* Boss = Monster->FindComponentByClass<UWHChampionCombatComponent>();
	if (!TestNotNull(TEXT("Champion controller preserves monster and adds settings"), Boss)) return false;
	TestNotNull(TEXT("Champion blackboard initialized"), AI->GetBlackboardComponent());
	TestFalse(TEXT("Boss ignores automatic damage stagger"), Monster->TryDamageStagger(nullptr));
	Monster->bEnableHealthStagger = true;
	TestFalse(TEXT("Boss ignores health threshold stagger"), Monster->CanStartHealthStagger());

	// 보스용 제외 설정이 일반 몬스터의 수동 경직까지 막으면 안 됨
	Boss->bIgnoreDamageStagger = false;
	auto* Rain = NewObject<UWHShamanPoisonRainComponent>(Monster);
	Monster->AddInstanceComponent(Rain);
	Rain->RegisterComponent();
	auto* Brain = AI->GetBrainComponent();
	if (!TestNotNull(TEXT("Champion brain exists"), Brain)) return false;
	Brain->PauseLogic(TEXT("Test rain cast"));
	Rain->PausedBrain = Brain;
	Rain->Phase = EWHShamanCastPhaseType::Hold;
	TestTrue(TEXT("Damage interrupts paused shaman cast"), Monster->TryDamageStagger(nullptr));
	TestFalse(TEXT("Cast is cancelled synchronously"), Rain->IsCasting());
	ClearStagger();
	TestFalse(TEXT("Stagger releases inherited cast pause"), Brain->IsPaused());
	TestTrue(TEXT("Brain can run again"), Brain->IsRunning());
	Monster->bIsDead = true;
	TestFalse(TEXT("Dead monster cannot stagger"), Monster->TryDamageStagger(nullptr));
	return true;
}
#endif
