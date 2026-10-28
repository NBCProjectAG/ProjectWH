#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "WHMonsterCharacterBase.h"
#include "Shield/WHGoblinShieldRushComponent.h"
#include "Ability/WHMonsterAbility_Stagger.h"
#include "WH/AbilitySystem/Attribute/WHCharacterAttributeSet.h"
#include "AbilitySystemComponent.h"
#include "Animation/AnimMontage.h"
#include "GameplayEffect.h"
#include "GameplayEffectExtension.h"
#include "Engine/World.h"
#include "Misc/ScopeExit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWHMonsterGuardTest,
    "ProjectWH.Monster.Guard.Reaction",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWHMonsterGuardTest::RunTest(const FString& Parameters)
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

	FOnAttributeChangeData Damage;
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
    const auto Attacking = FGameplayTag::RequestGameplayTag(TEXT("State.Attacking"));
    ASC->AddLooseGameplayTag(Attacking);
    TestFalse(TEXT("일반 공격 중에는 방어 시작 불가"),Monster->StartBlocking());
    auto* Rush=NewObject<UWHGoblinShieldRushComponent>(Monster);Monster->AddInstanceComponent(Rush);Rush->RegisterComponent();Rush->bRushActive=true;
    TestTrue(TEXT("방패 돌진 중에는 공격 태그와 가드 공존"),Monster->StartBlocking());
    Monster->HandleHealthChanged(Damage);
    TestTrue(TEXT("방패 돌진 정면 피격에도 가드 유지"),Monster->IsBlocking());
    TestFalse(TEXT("방패 돌진 정면 피격은 소경직 없음"),ASC->HasMatchingGameplayTag(Stagger));
    Monster->StopBlocking();Rush->bRushActive=false;ASC->RemoveLooseGameplayTag(Attacking);
	TestTrue(TEXT("정면 피해 테스트 가드 시작"), Monster->StartBlocking());
	TestEqual(TEXT("방어 시작 시 전체 유지시간 확보"), Monster->GetRemainingGuardTime(1.5f), 1.5f);
	Monster->LastGuardRefreshTime = World->GetTimeSeconds() - 1.4;
	TestTrue(TEXT("피격 직전 방어 종료가 가까워짐"), Monster->GetRemainingGuardTime(1.5f) < .11f);
	Monster->HandleHealthChanged(Damage);
	TestEqual(TEXT("정면 방어 성공 시 전체 유지시간 갱신"), Monster->GetRemainingGuardTime(1.5f), 1.5f);
	TestTrue(TEXT("원거리·스킬처럼 근접 전용 태그가 없는 정면 피해도 가드 유지"), Monster->IsBlocking());
	TestFalse(TEXT("정면 방어는 일반 피격 경직 없음"), ASC->HasMatchingGameplayTag(Stagger));
	Monster->LastGuardRefreshTime = World->GetTimeSeconds() - 1.0;
	Monster->HandleHealthChanged(Damage);
	TestEqual(TEXT("연출 재생 제한 중 연타도 유지시간 갱신"), Monster->GetRemainingGuardTime(1.5f), 1.5f);
	Monster->LastGuardRefreshTime = World->GetTimeSeconds() - 1.6;
	TestEqual(TEXT("추가 공격 없이 유지시간이 지나면 종료 가능"), Monster->GetRemainingGuardTime(1.5f), 0.f);
	TestTrue(TEXT("방어 몽타주 재생 제한 중 연타도 가드 유지"), Monster->IsBlocking());
	TestFalse(TEXT("연타도 일반 피격 경직 없음"), ASC->HasMatchingGameplayTag(Stagger));

	// 뒤에서 맞거나 공격자를 알 수 없는 피해까지 방어 처리하면 안 됨
	Attacker->SetActorLocation(FVector(-200.f, 0.f, 0.f));
	Monster->HandleHealthChanged(Damage);
	TestFalse(TEXT("후방 피해는 가드 해제"), Monster->IsBlocking());
	TestEqual(TEXT("종료된 가드의 남은 시간은 0"), Monster->GetRemainingGuardTime(1.5f), 0.f);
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
	TestEqual(TEXT("대경직은 방어 시간을 갱신하지 않음"), Monster->GetRemainingGuardTime(1.5f), 0.f);
	TestTrue(TEXT("체력 구간 대경직 GA 발동"), ASC->FindAbilitySpecFromHandle(Handle)->IsActive());
	ClearStagger();
	Monster->bEnableHealthStagger = false;
	Damage.GEModData = nullptr;


	// 병합된 방패병 효과가 실제로 피해 배율을 절반으로 만들고 해제 시 복원하는지 확인
	Monster->GuardEffectClass = LoadClass<UGameplayEffect>(nullptr,
		TEXT("/Game/WH/Monster/Data/GE_WHMonsterGuard.GE_WHMonsterGuard_C"));
	if (!TestNotNull(TEXT("방패병 방어 효과 에셋"), Monster->GuardEffectClass.Get())) return false;
	const auto TakenAttribute = UWHCharacterAttributeSet::GetDamageTakenMultiplierAttribute();
	ASC->SetNumericAttributeBase(TakenAttribute, 1.f);
	Monster->StartBlocking();
	TestEqual(TEXT("방어 중 받는 피해 배율"), ASC->GetNumericAttribute(TakenAttribute), .5f);
	Monster->StopBlocking();
	TestEqual(TEXT("방어 해제 시 피해 배율 복원"), ASC->GetNumericAttribute(TakenAttribute), 1.f);
	return true;
}
#endif
