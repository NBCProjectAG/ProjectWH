#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "WHShamanPoisonRain.h"
#include "WHGoblinCloudBuffComponent.h"
#include "WH/Monster/Poison/WHMonsterPoisonComponent.h"
#include "WH/Monster/WHMonsterCharacterBase.h"
#include "WH/Characters/WHCharacter.h"
#include "WH/AbilitySystem/Attribute/WHCharacterAttributeSet.h"
#include "AbilitySystemComponent.h"
#include "Animation/AnimMontage.h"
#include "NiagaraSystem.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Misc/ScopeExit.h"
#include "UObject/UnrealType.h"

// BP에서 이펙트를 교체했을 때도 원본 경로가 아닌 교체한 경로를 미리 읽는지 확인한다.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWHShamanRainPreloadPathsTest, "ProjectWH.Monster.Shaman.PreloadPaths",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWHShamanRainPreloadPathsTest::RunTest(const FString& Parameters)
{
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    ON_SCOPE_EXIT { World->DestroyWorld(false); };
    auto* Rain = World->SpawnActor<AWHShamanPoisonRain>();
    if (!TestNotNull(TEXT("검사 액터 생성"), Rain)) return false;
    const FSoftObjectPath Override(TEXT("/Game/Test/CustomRain.CustomRain"));
    Rain->ImpactEffect = TSoftObjectPtr<UNiagaraSystem>(Override);
    Rain->ShockwaveEffect = Rain->ImpactEffect;
    Rain->CloudEffect.Reset();
    TArray<FSoftObjectPath> Paths;
    Rain->GatherVisualAssets(Paths);
    Rain->GatherVisualAssets(Paths);
    TestTrue(TEXT("교체한 착탄 이펙트를 준비"), Paths.Contains(Override));
    TestEqual(TEXT("중복 경로와 비어 있는 경로 제외"), Paths.Num(), 3);
    TestFalse(TEXT("빈 경로는 로딩하지 않음"), Paths.Contains(FSoftObjectPath()));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWHShamanRainGameplayTest, "ProjectWH.Monster.Shaman.PoisonRain",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWHShamanRainGameplayTest::RunTest(const FString& Parameters)
{
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    ON_SCOPE_EXIT { World->DestroyWorld(false); };
    FActorSpawnParameters Spawn;
    Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto* Goblin = World->SpawnActor<AWHMonsterCharacterBase>(Spawn);
    auto* OtherMonster = World->SpawnActor<AWHMonsterCharacterBase>(Spawn);
    // 종족 필터를 테스트하기 위해 테스트 인스턴스의 태그만 설정한다.
    auto* Species = FindFProperty<FStructProperty>(AWHMonsterCharacterBase::StaticClass(), TEXT("SpeciesTag"));
    *Species->ContainerPtrToValuePtr<FGameplayTag>(Goblin) = FGameplayTag::RequestGameplayTag(TEXT("Monster.Species.Goblin"));
    auto* ASC = Goblin->GetAbilitySystemComponent();
    ASC->InitAbilityActorInfo(Goblin, Goblin);
    // BeginPlay 전의 테스트 월드에서는 속성 세트를 직접 등록한다.
    ASC->AddAttributeSetSubobject(CastChecked<UWHCharacterAttributeSet>(Goblin->GetDefaultSubobjectByName(TEXT("AttributeSet"))));
    const auto Move = UWHCharacterAttributeSet::GetMoveSpeedAttribute();
    const auto Attack = UWHCharacterAttributeSet::GetAttackSpeedAttribute();
    ASC->SetNumericAttributeBase(Move, 300.f);
    ASC->SetNumericAttributeBase(Attack, 1.f);
    Goblin->GetCharacterMovement()->MaxWalkSpeed = 300.f;
    TestNull(TEXT("Non-goblin cannot receive cloud buff"), UWHGoblinCloudBuffComponent::Apply(OtherMonster, 5.f));
    TestNull(TEXT("Invalid duration rejected"), UWHGoblinCloudBuffComponent::Apply(Goblin, -1.f));
    auto* Buff = UWHGoblinCloudBuffComponent::Apply(Goblin, 5.f);
    if (!TestNotNull(TEXT("Goblin buff created"), Buff)) return false;
    TestEqual(TEXT("Movement attribute doubled"), ASC->GetNumericAttribute(Move), 600.f);
    TestEqual(TEXT("Character movement follows attribute"), Goblin->GetCharacterMovement()->MaxWalkSpeed, 600.f);
    TestEqual(TEXT("Attack attribute multiplied by 1.5"), ASC->GetNumericAttribute(Attack), 1.5f);
    TestEqual(TEXT("Second cloud reuses same component"), UWHGoblinCloudBuffComponent::Apply(Goblin, 8.f), Buff);
    TestEqual(TEXT("Overlapping clouds do not multiply again"), ASC->GetNumericAttribute(Move), 600.f);
    ASC->SetNumericAttributeBase(Move, 400.f);
    TestEqual(TEXT("External base speed change survives buff"), Goblin->GetCharacterMovement()->MaxWalkSpeed, 800.f);
    Goblin->GetCharacterMovement()->Velocity = FVector(100.f,0.f,0.f);
    Buff->UpdateAnimation();
    TestEqual(TEXT("Locomotion animation doubled"), Goblin->GetMesh()->GlobalAnimRateScale, 2.f);
    Buff->UpdateAnimation();
    TestEqual(TEXT("Animation scaling does not accumulate"), Goblin->GetMesh()->GlobalAnimRateScale, 2.f);
    // 시간만 앞당겨 실제 만료 경로와 복원 콜백을 실행한다.
    Buff->ExpiresAt = -1.;
    Buff->TickComponent(.1f, LEVELTICK_All, nullptr);
    TestEqual(TEXT("Expiration preserves external base change"), Goblin->GetCharacterMovement()->MaxWalkSpeed, 400.f);
    TestEqual(TEXT("Attack speed restored"), ASC->GetNumericAttribute(Attack), 1.f);
    TestEqual(TEXT("Animation restored"), Goblin->GetMesh()->GlobalAnimRateScale, 1.f);

    auto* Player = World->SpawnActor<AWHCharacter>(Spawn);
    auto* PC = World->SpawnActor<APlayerController>(Spawn);
    PC->Possess(Player);
    Player->SetPlayerState(World->SpawnActor<APlayerState>(Spawn));
    auto* PlayerASC = Player->GetAbilitySystemComponent();
    PlayerASC->InitAbilityActorInfo(Player, Player);
    PlayerASC->AddAttributeSetSubobject(CastChecked<UWHCharacterAttributeSet>(Player->GetDefaultSubobjectByName(TEXT("AttributeSet"))));
    PlayerASC->SetNumericAttributeBase(UWHCharacterAttributeSet::GetMaxHealthAttribute(), 1000.f);
    PlayerASC->SetNumericAttributeBase(UWHCharacterAttributeSet::GetHealthAttribute(), 1000.f);
    Player->SetActorLocation(FVector(100.f,0.f,Player->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()));
    Goblin->SetActorLocation(FVector(-100.f,0.f,Goblin->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()));
    OtherMonster->SetActorLocation(FVector(1000.f,0.f,100.f));
    Spawn.Owner = Goblin;
    auto* Rain = World->SpawnActor<AWHShamanPoisonRain>(FVector::ZeroVector, FRotator::ZeroRotator, Spawn);
    TestTrue(TEXT("Player lies within landing area"), Rain->FindTargets().Contains(Player));
    TestFalse(TEXT("Outside actor excluded"), Rain->FindTargets().Contains(OtherMonster));
    Rain->ReleaseOrb();
    Rain->PhaseStartedAt = -2.;
    Rain->Tick(.1f);
    TestTrue(TEXT("Falling transitions to cloud"), Rain->Phase == EWHShamanRainPhaseType::Cloud);
    auto* Poison = World->GetSubsystem<UWHMonsterPoisonSubsystem>();
    TestEqual(TEXT("Landing adds three poison stacks"), Poison->GetPoisonStacks(Player, TEXT("GoblinShaman")), 3);
    Rain->Tick(.1f);
    Rain->ReleaseOrb();
    TestEqual(TEXT("Cloud tick and duplicate release do not add poison"), Poison->GetPoisonStacks(Player, TEXT("GoblinShaman")), 3);
    TestTrue(TEXT("Cloud refreshes nearby goblin buff"), Buff->bActive);
    TestNull(TEXT("Player never receives goblin buff"), Player->FindComponentByClass<UWHGoblinCloudBuffComponent>());
    const double BuffExpiryBeforeFade = Buff->ExpiresAt;
    Rain->PhaseStartedAt = -(Rain->Settings.CloudDuration + Rain->Settings.CloudFadeDuration * .5);
    Rain->Tick(.1f);
    TestFalse(TEXT("Cloud stays alive halfway through visual fade"), Rain->IsActorBeingDestroyed());
    TestEqual(TEXT("Halfway fade is half opacity"), Rain->GetCloudOpacity(), .5f);
    TestEqual(TEXT("Visual fade does not renew gameplay buff"), Buff->ExpiresAt, BuffExpiryBeforeFade);
    Rain->PhaseStartedAt = -20.;
    Rain->Tick(.1f);
    TestTrue(TEXT("Cloud actor expires"), Rain->IsActorBeingDestroyed());
    TestEqual(TEXT("Expired cloud is fully transparent"), Rain->GetCloudOpacity(), 0.f);

    auto* Montage = LoadObject<UAnimMontage>(nullptr, TEXT("/Game/WH/Monster/BP/Anima/Goblin/montage/AM_Goblin_Shaman_LongCast.AM_Goblin_Shaman_LongCast"));
    if (TestNotNull(TEXT("Long cast montage exists"), Montage))
    {
        TestTrue(TEXT("Hold section exists"), Montage->IsValidSectionName(TEXT("CastHold")));
        TestTrue(TEXT("Release section exists"), Montage->IsValidSectionName(TEXT("CastRelease")));
        TestEqual(TEXT("One dedicated notify"), Montage->Notifies.Num(), 1);
        if (Montage->Notifies.Num() == 1)
            TestEqual(TEXT("Notify targets skill two"), Montage->Notifies[0].Notify->GetNotifyName(), FString(TEXT("ShamanDropPoisonOrb")));
    }
    return true;
}
#endif
