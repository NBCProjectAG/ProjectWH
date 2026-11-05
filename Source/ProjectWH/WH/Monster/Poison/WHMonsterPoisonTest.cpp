#include "Misc/AutomationTest.h"
#include "WH/Monster/Poison/WHMonsterPoisonState.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "WH/Monster/Poison/WHMonsterPoisonComponent.h"
#include "WH/Monster/WHMonsterCharacterBase.h"
#include "WH/Characters/WHCharacter.h"
#include "WH/AbilitySystem/Attribute/WHCharacterAttributeSet.h"
#include "AbilitySystemComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Misc/ScopeExit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWHMonsterPoisonTimingTest, "ProjectWH.Monster.Poison.Timing",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWHMonsterPoisonTimingTest::RunTest(const FString& Parameters)
{
	FWHMonsterPoisonState State;
	const auto Settings = UWHGoblinShamanPoisonComponent::MakeSettings();
	State.Start(0., 1000.f, 1000.f, Settings);
	TestFalse(TEXT("No immediate tick"), State.ConsumeTick(0.));
	float Total = 0.f;
	while (State.ConsumeTick(5.1)) Total += State.TickDamage;
	TestEqual(TEXT("Includes exactly five ticks, totaling 20%"), Total, 200.f);
	TestTrue(TEXT("Expired after fifth tick"), State.HasExpired(5.1));
	TestFalse(TEXT("No sixth tick"), State.ConsumeTick(10.));

	State.Start(10., 500.f, 1000.f, Settings);
	TestTrue(TEXT("First tick at 11"), State.ConsumeTick(11.));
	State.Refresh(11.5);
	TestEqual(TEXT("Refresh preserves initial damage"), State.TickDamage, 20.f);
	TestEqual(TEXT("Refresh preserves tick cadence"), State.NextTickAt, 12.);
	TestEqual(TEXT("Refresh extends to five seconds from hit"), State.ExpiresAt, 16.5);
	TestEqual(TEXT("Second hit increases stack"), State.Stacks, 2);
	for (int32 Hit = 3; Hit <= 9; ++Hit)
		TestFalse(TEXT("No premature burst"), State.Refresh(11.5 + Hit * 0.1));
	TestTrue(TEXT("Tenth hit bursts"), State.Refresh(12.5));
	TestEqual(TEXT("Ten stacks"), State.Stacks, 10);
	State.Start(20., 250.f, 1000.f, Settings);
	TestEqual(TEXT("Fresh poison resets stacks"), State.Stacks, 1);
	TestEqual(TEXT("Fresh poison snapshots new health"), State.TickDamage, 10.f);
	auto Other = Settings;
	Other.PoisonId = TEXT("Test.Other");
	Other.DamageBasis = EWHMonsterPoisonDamageBasis::InitialMaxHealth;
	Other.TickFraction = .01f;
	Other.bBurstAtMaxStacks = false;
	Other.MaxStacks = 2;
	State.Start(30., 200.f, 1000.f, Other);
	TestEqual(TEXT("Max health snapshot damage"), State.TickDamage, 10.f);
	for (int32 Hit = 0; Hit < 5; ++Hit)
		TestFalse(TEXT("Non-burst poison only refreshes at stack cap"), State.Refresh(31.));
	TestEqual(TEXT("Non-burst poison caps stacks"), State.Stacks, 2);
	Other.DamageBasis = EWHMonsterPoisonDamageBasis::FlatPerTick;
	Other.FlatTickDamage = 7.f;
	State.Start(40., 200.f, 1000.f, Other);
	TestEqual(TEXT("Flat poison uses configured tick damage"), State.TickDamage, 7.f);
	State.Start(50., 1000.f, 1000.f, Settings, 3);
	TestEqual(TEXT("Empowered first application starts at three"), State.Stacks, 3);
	TestFalse(TEXT("Three more stacks do not burst at six"), State.Refresh(51., 3));
	TestEqual(TEXT("Empowered refresh adds three"), State.Stacks, 6);
	State.Refresh(52., 2);
	TestTrue(TEXT("Eight plus three crosses burst threshold"), State.Refresh(53., 3));
	TestEqual(TEXT("Overflow does not leave eleven stacks"), State.Stacks, 10);
	State.Start(60., 1000.f, 1000.f, Settings, 3);
	TestFalse(TEXT("Zero stacks cannot refresh"), State.Refresh(61., 0));
	TestEqual(TEXT("Invalid refresh preserves duration"), State.ExpiresAt, 65.);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWHMonsterPoisonGameplayTest, "ProjectWH.Monster.Poison.Gameplay",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWHMonsterPoisonGameplayTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	FActorSpawnParameters Spawn;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	auto* Source = World->SpawnActor<AWHMonsterCharacterBase>(Spawn);
	auto* Source2 = World->SpawnActor<AWHMonsterCharacterBase>(Spawn);
	auto* Target = World->SpawnActor<AWHCharacter>(Spawn);
	auto* Controller = World->SpawnActor<APlayerController>(Spawn);
	Controller->Possess(Target);
	Target->SetPlayerState(World->SpawnActor<APlayerState>(Spawn));
	Source->GetAbilitySystemComponent()->InitAbilityActorInfo(Source, Source);
	Source2->GetAbilitySystemComponent()->InitAbilityActorInfo(Source2, Source2);
	UAbilitySystemComponent* ASC = Target->GetAbilitySystemComponent();
	ASC->InitAbilityActorInfo(Target, Target);
	ASC->AddAttributeSetSubobject(CastChecked<UWHCharacterAttributeSet>(Target->GetDefaultSubobjectByName(TEXT("AttributeSet"))));
	const auto Health = UWHCharacterAttributeSet::GetHealthAttribute();
	const auto MaxHealth = UWHCharacterAttributeSet::GetMaxHealthAttribute();
	const auto Speed = UWHCharacterAttributeSet::GetMoveSpeedAttribute();
	ASC->SetNumericAttributeBase(Speed, 600.f);
	ASC->SetNumericAttributeBase(MaxHealth, 1000.f);
	ASC->SetNumericAttributeBase(Health, 1000.f);
	const auto Settings = UWHGoblinShamanPoisonComponent::MakeSettings();
	auto* Poison = World->GetSubsystem<UWHMonsterPoisonSubsystem>();
	if (!TestNotNull(TEXT("Poison subsystem"), Poison)) return false;
	const FGameplayTag PoisonedTag = FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Poison"));
	TestTrue(TEXT("Player target accepted"), Poison->ApplyPoison(Source, Target, Settings));
	TestEqual(TEXT("First stack"), Poison->GetPoisonStacks(Target), 1);
	TestTrue(TEXT("Poisoned tag while poisoned"), ASC->HasMatchingGameplayTag(PoisonedTag));
	TestEqual(TEXT("Poison slows 600 to 480"), ASC->GetNumericAttribute(Speed), 480.f);
	ASC->SetNumericAttributeBase(Speed, 750.f);
	TestEqual(TEXT("Speed changes while poisoned remain scaled"), ASC->GetNumericAttribute(Speed), 600.f);
	for (int32 Second = 1; Second <= 5; ++Second)
	{
		World->TimeSeconds += 1.;
		Poison->Tick(1.f);
	}
	TestEqual(TEXT("Actual GE removes 20% in five seconds"), ASC->GetNumericAttribute(Health), 800.f);
	TestEqual(TEXT("Expired poison cleared"), Poison->GetPoisonStacks(Target), 0);
	TestEqual(TEXT("Expiry restores latest speed, not old snapshot"), ASC->GetNumericAttribute(Speed), 750.f);
	TestFalse(TEXT("Poisoned tag removed on expiry"), ASC->HasMatchingGameplayTag(PoisonedTag));

	// 감속 없는 독도 중독 태그는 붙고, 속도는 그대로
	auto NoSlow = Settings;
	NoSlow.PoisonId = TEXT("NoSlowTest");
	NoSlow.SlowFraction = 0.f;
	TestTrue(TEXT("No-slow poison accepted"), Poison->ApplyPoison(Source, Target, NoSlow));
	TestTrue(TEXT("Poisoned tag without slow"), ASC->HasMatchingGameplayTag(PoisonedTag));
	TestEqual(TEXT("No-slow poison keeps speed"), ASC->GetNumericAttribute(Speed), 750.f);
	for (int32 Second = 1; Second <= 5; ++Second)
	{
		World->TimeSeconds += 1.;
		Poison->Tick(1.f);
	}
	TestFalse(TEXT("No-slow poison tag removed on expiry"), ASC->HasMatchingGameplayTag(PoisonedTag));

	ASC->SetNumericAttributeBase(Health, 1000.f);
	for (int32 Hit = 1; Hit <= 9; ++Hit)
	{
		TestTrue(TEXT("Alternating shaman hit accepted"), Poison->ApplyPoison(Hit % 2 ? Source : Source2, Target, Settings));
	}
	TestEqual(TEXT("Sources share nine stacks"), Poison->GetPoisonStacks(Target), 9);
	TestEqual(TEXT("Nine hits still apply only one 20 percent slow"), ASC->GetNumericAttribute(Speed), 600.f);
	TestEqual(TEXT("No immediate DOT or premature burst"), ASC->GetNumericAttribute(Health), 1000.f);
	TestTrue(TEXT("Tenth hit accepted"), Poison->ApplyPoison(Source2, Target, Settings));
	TestEqual(TEXT("Burst removes 90% maximum health"), ASC->GetNumericAttribute(Health), 100.f);
	TestEqual(TEXT("Burst clears poison"), Poison->GetPoisonStacks(Target), 0);
	TestEqual(TEXT("Burst removes slow"), ASC->GetNumericAttribute(Speed), 750.f);
	World->TimeSeconds += 1.;
	Poison->Tick(1.f);
	TestEqual(TEXT("No lingering tick after burst"), ASC->GetNumericAttribute(Health), 100.f);
	Poison->ApplyPoison(Source, Target, Settings);
	ASC->SetNumericAttributeBase(Health, 0.f);
	Poison->Tick(0.f);
	TestEqual(TEXT("Death clears slow"), ASC->GetNumericAttribute(Speed), 750.f);
	TestFalse(TEXT("Death clears poisoned tag"), ASC->HasMatchingGameplayTag(PoisonedTag));
	return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWHMonsterPoisonKindsTest, "ProjectWH.Monster.Poison.KindsAndSlow",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWHMonsterPoisonKindsTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	FActorSpawnParameters Spawn;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	auto* Source = World->SpawnActor<AWHMonsterCharacterBase>(Spawn);
	auto* Target = World->SpawnActor<AWHCharacter>(Spawn);
	auto* Controller = World->SpawnActor<APlayerController>(Spawn);
	Controller->Possess(Target);
	Target->SetPlayerState(World->SpawnActor<APlayerState>(Spawn));
	Source->GetAbilitySystemComponent()->InitAbilityActorInfo(Source, Source);
	auto* ASC = Target->GetAbilitySystemComponent();
	ASC->InitAbilityActorInfo(Target, Target);
	ASC->AddAttributeSetSubobject(CastChecked<UWHCharacterAttributeSet>(Target->GetDefaultSubobjectByName(TEXT("AttributeSet"))));
	const auto Health = UWHCharacterAttributeSet::GetHealthAttribute();
	const auto MaxHealth = UWHCharacterAttributeSet::GetMaxHealthAttribute();
	const auto Speed = UWHCharacterAttributeSet::GetMoveSpeedAttribute();
	ASC->SetNumericAttributeBase(MaxHealth, 1000.f);
	ASC->SetNumericAttributeBase(Health, 1000.f);
	ASC->SetNumericAttributeBase(Speed, 600.f);
	auto* System = World->GetSubsystem<UWHMonsterPoisonSubsystem>();
	if (!TestNotNull(TEXT("Poison subsystem"), System)) return false;
	FWHMonsterPoisonSettings Weak;
	Weak.PoisonId = TEXT("Test.Weak");
	Weak.Duration = 10.f;
	Weak.SlowFraction = .2f;
	auto Strong = Weak;
	Strong.PoisonId = TEXT("Test.Strong");
	Strong.Duration = 2.f;
	Strong.SlowFraction = .3f;
	TestTrue(TEXT("First kind"), System->ApplyPoison(Source, Target, Weak));
	TestTrue(TEXT("Second kind"), System->ApplyPoison(Source, Target, Strong));
	TestEqual(TEXT("20 + 30 slow = 40 percent"), ASC->GetNumericAttribute(Speed), 360.f);
	System->ApplyPoison(Source, Target, Weak);
	TestEqual(TEXT("Same kind refresh does not increase slow"), ASC->GetNumericAttribute(Speed), 360.f);
	TestEqual(TEXT("Weak kind has two stacks"), System->GetPoisonStacks(Target, Weak.PoisonId), 2);
	TestEqual(TEXT("Strong kind has independent stack"), System->GetPoisonStacks(Target, Strong.PoisonId), 1);
	ASC->SetNumericAttributeBase(Speed, 750.f);
	TestEqual(TEXT("Other speed changes preserved with two poisons"), ASC->GetNumericAttribute(Speed), 450.f);
	World->TimeSeconds += 2.f;
	System->Tick(2.f);
	TestEqual(TEXT("Strong expiry promotes remaining weak to full strength"), ASC->GetNumericAttribute(Speed), 600.f);
	TestEqual(TEXT("Only strong kind expires"), System->GetPoisonStacks(Target, Strong.PoisonId), 0);
	World->TimeSeconds += 8.f;
	System->Tick(8.f);
	TestEqual(TEXT("All expired restores latest speed"), ASC->GetNumericAttribute(Speed), 750.f);
	ASC->SetNumericAttributeBase(Speed, 600.f);
	System->ApplyPoison(Source, Target, Strong);
	System->ApplyPoison(Source, Target, Weak);
	TestEqual(TEXT("Reversing application order gives same result"), ASC->GetNumericAttribute(Speed), 360.f);
	auto Third = Weak;
	Third.PoisonId = TEXT("Test.Third");
	Third.SlowFraction = .1f;
	System->ApplyPoison(Source, Target, Third);
	TestEqual(TEXT("Third kind contributes half: 45 percent total"), ASC->GetNumericAttribute(Speed), 330.f, .001f);
	World->TimeSeconds += 10.f;
	System->Tick(10.f);

	// 샤먼 독 폭발 시 같은 종류만 제거하고 다른 독은 유지되는지 확인
	const auto Shaman = UWHGoblinShamanPoisonComponent::MakeSettings();
	System->ApplyPoison(Source, Target, Strong);
	for (int32 Hit = 0; Hit < 10; ++Hit) System->ApplyPoison(Source, Target, Shaman);
	TestEqual(TEXT("Shaman burst damage unchanged"), ASC->GetNumericAttribute(Health), 100.f);
	TestEqual(TEXT("Other kind survives burst"), System->GetPoisonStacks(Target, Strong.PoisonId), 1);
	TestEqual(TEXT("Burst only removes shaman slow contribution"), ASC->GetNumericAttribute(Speed), 420.f);
	ASC->SetNumericAttributeBase(Health, 0.f);
	System->Tick(0.f);
	TestEqual(TEXT("Death clears every kind and slow"), ASC->GetNumericAttribute(Speed), 600.f);
	TestEqual(TEXT("Death clears all stacks"), System->GetPoisonStacks(Target), 0);
	ASC->SetNumericAttributeBase(Health, 1000.f);
	auto Invalid = Weak;
	Invalid.Interval = 0.f;
	TestFalse(TEXT("Invalid zero tick interval rejected"), System->ApplyPoison(Source, Target, Invalid));
	Weak.SlowFraction = .8f;
	Strong.SlowFraction = .8f;
	System->ApplyPoison(Source, Target, Weak);
	System->ApplyPoison(Source, Target, Strong);
	TestEqual(TEXT("Combined slow cannot exceed 100 percent"), ASC->GetNumericAttribute(Speed), 0.f);
	World->TimeSeconds += 10.f;
	System->Tick(10.f);
	TestEqual(TEXT("Capped slow fully restores"), ASC->GetNumericAttribute(Speed), 600.f);
	TestTrue(TEXT("Empowered hit applies three stacks atomically"), System->ApplyPoison(Source, Target, Shaman, 3));
	TestEqual(TEXT("Empowered stack count"), System->GetPoisonStacks(Target, Shaman.PoisonId), 3);
	TestEqual(TEXT("Empowered hit does not triple slow"), ASC->GetNumericAttribute(Speed), 480.f);
	TestFalse(TEXT("Zero-stack application rejected"), System->ApplyPoison(Source, Target, Shaman, 0));
	System->ApplyPoison(Source, Target, Shaman, 5);
	TestEqual(TEXT("Normal and empowered hits share one poison"), System->GetPoisonStacks(Target, Shaman.PoisonId), 8);
	System->ApplyPoison(Source, Target, Shaman, 3);
	TestEqual(TEXT("Crossing ten causes one burst"), ASC->GetNumericAttribute(Health), 100.f);
	TestEqual(TEXT("Burst discards overflow"), System->GetPoisonStacks(Target, Shaman.PoisonId), 0);
	TestEqual(TEXT("Empowered burst clears slow"), ASC->GetNumericAttribute(Speed), 600.f);

	// 저장된 블루프린트의 기존 컴포넌트 상속 관계가 유지되는지 확인
	UClass* ProjectileClass = LoadClass<AActor>(nullptr,
		TEXT("/Game/WH/Monster/Weapons/Projectile/BP_ShamanMagicProjectile.BP_ShamanMagicProjectile_C"));
	if (TestNotNull(TEXT("Existing projectile Blueprint loads"), ProjectileClass))
	{
		AActor* Projectile = World->SpawnActor<AActor>(ProjectileClass, FTransform::Identity, Spawn);
		if (TestNotNull(TEXT("Existing projectile spawns"), Projectile))
		{
			auto* Component = Projectile->FindComponentByClass<UWHMonsterPoisonComponentBase>();
			if (TestNotNull(TEXT("Existing poison component preserved"), Component))
			{
				TestTrue(TEXT("Legacy component inherits shaman child"), Component->IsA<UWHGoblinShamanPoisonComponent>());
				TestEqual(TEXT("Saved projectile gets shaman defaults"), Component->Poison.PoisonId, Shaman.PoisonId);
				TestEqual(TEXT("Saved projectile keeps 20 percent slow"), Component->Poison.SlowFraction, .2f);
			}
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWHMonsterDecayTest, "ProjectWH.Monster.Poison.Decay",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FWHMonsterDecayTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	FActorSpawnParameters Spawn;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	auto* Source = World->SpawnActor<AWHMonsterCharacterBase>(Spawn);
	auto* Target = World->SpawnActor<AWHCharacter>(Spawn);
	auto* Controller = World->SpawnActor<APlayerController>(Spawn);
	Controller->Possess(Target);
	Target->SetPlayerState(World->SpawnActor<APlayerState>(Spawn));
	Source->GetAbilitySystemComponent()->InitAbilityActorInfo(Source, Source);
	auto* ASC = Target->GetAbilitySystemComponent();
	ASC->InitAbilityActorInfo(Target, Target);
	ASC->AddAttributeSetSubobject(CastChecked<UWHCharacterAttributeSet>(Target->GetDefaultSubobjectByName(TEXT("AttributeSet"))));
	const auto Health = UWHCharacterAttributeSet::GetHealthAttribute();
	const auto MaxHealth = UWHCharacterAttributeSet::GetMaxHealthAttribute();
	const auto Speed = UWHCharacterAttributeSet::GetMoveSpeedAttribute();
	ASC->SetNumericAttributeBase(MaxHealth, 1000.f);
	ASC->SetNumericAttributeBase(Health, 1000.f);
	ASC->SetNumericAttributeBase(Speed, 600.f);
	auto* System = World->GetSubsystem<UWHMonsterPoisonSubsystem>();
	if (!TestNotNull(TEXT("Poison subsystem"), System)) return false;

    const auto Attack = UWHCharacterAttributeSet::GetAttackSpeedAttribute();
    ASC->SetNumericAttributeBase(Attack, 1.f);
    FWHMonsterPoisonSettings Decay;
    Decay.PoisonId = TEXT("ZombieDecay");
    Decay.Duration = 5.f;
    Decay.Interval = 1.f;
    Decay.DamageBasis = EWHMonsterPoisonDamageBasis::CurrentHealthPerTick;
    Decay.TickFraction = .05f;
    Decay.MaxStacks = 1;
    Decay.SlowFraction = .15f;
    Decay.AttackSlowFraction = .3f;
    TestTrue(TEXT("부패 독 적용"), System->ApplyPoison(Source, Target, Decay));
    TestTrue(TEXT("공속 30퍼센트 감소"), FMath::IsNearlyEqual(ASC->GetNumericAttribute(Attack), .7f));
    TestTrue(TEXT("이속 15퍼센트 감소"), FMath::IsNearlyEqual(ASC->GetNumericAttribute(Speed), 510.f));
    World->TimeSeconds += 1.f;
    System->Tick(1.f);
    TestEqual(TEXT("첫 틱 현재 체력 5퍼센트"), ASC->GetNumericAttribute(Health), 950.f);
    System->ApplyPoison(Source, Target, Decay);
    TestTrue(TEXT("재적중 시 공속 감소 중복 없음"), FMath::IsNearlyEqual(ASC->GetNumericAttribute(Attack), .7f));
    TestEqual(TEXT("부패 독은 한 중첩"), System->GetPoisonStacks(Target, Decay.PoisonId), 1);
    ASC->SetNumericAttributeBase(Attack, 2.f);
    TestTrue(TEXT("독 도중 공속 기본값 변경도 반영"), FMath::IsNearlyEqual(ASC->GetNumericAttribute(Attack), 1.4f));
    World->TimeSeconds += 4.f;
    System->Tick(4.f);
    TestTrue(TEXT("재적중으로 만료 연장"), FMath::IsNearlyEqual(ASC->GetNumericAttribute(Attack), 1.4f));
    World->TimeSeconds += 1.f;
    System->Tick(1.f);
    TestTrue(TEXT("연장 포함 여섯 틱마다 남은 체력으로 재계산"),
        FMath::IsNearlyEqual(ASC->GetNumericAttribute(Health), 1000.f * FMath::Pow(.95f, 6.f), .01f));
    TestEqual(TEXT("만료 시 최신 공속 복구"), ASC->GetNumericAttribute(Attack), 2.f);
    TestEqual(TEXT("만료 시 이속 복구"), ASC->GetNumericAttribute(Speed), 600.f);
    auto Shaman = UWHGoblinShamanPoisonComponent::MakeSettings();
    System->ApplyPoison(Source, Target, Shaman);
    TestEqual(TEXT("기존 샤먼 독은 공속 유지"), ASC->GetNumericAttribute(Attack), 2.f);
    System->ApplyPoison(Source, Target, Decay);
    TestTrue(TEXT("샤먼과 부패 독 공속 별도 적용"), FMath::IsNearlyEqual(ASC->GetNumericAttribute(Attack), 1.4f));
    TestTrue(TEXT("서로 다른 독의 이속 합산"), FMath::IsNearlyEqual(ASC->GetNumericAttribute(Speed), 435.f));
    ASC->SetNumericAttributeBase(Health, 0.f);
    System->Tick(0.f);
    TestEqual(TEXT("사망 시 공속 복구"), ASC->GetNumericAttribute(Attack), 2.f);
    TestEqual(TEXT("사망 시 이속 복구"), ASC->GetNumericAttribute(Speed), 600.f);
    ASC->SetNumericAttributeBase(Health, 1000.f);
    const auto Invulnerable = FGameplayTag::RequestGameplayTag(TEXT("State.Buff.Invulnerable"));
    ASC->AddLooseGameplayTag(Invulnerable);
    TestFalse(TEXT("무적 중 부패 독 적용 거부"), System->ApplyPoison(Source, Target, Decay));
    ASC->RemoveLooseGameplayTag(Invulnerable);
    return true;
}

#endif

