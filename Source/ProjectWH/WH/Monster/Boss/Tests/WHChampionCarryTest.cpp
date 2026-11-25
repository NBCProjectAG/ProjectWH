#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "WH/Monster/Boss/Champion/WHChampionCarryComponent.h"
#include "WH/Characters/WHCharacter.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Engine/World.h"
#include "Misc/ScopeExit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWHChampionCarryTest, "ProjectWH.Monster.Combat.ChampionCarry",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWHChampionCarryTest::RunTest(const FString& Parameters)
{
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    ON_SCOPE_EXIT { World->DestroyWorld(false); };
    FActorSpawnParameters Spawn;
    Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto* Boss = World->SpawnActor<ACharacter>(Spawn);
    auto* Player = World->SpawnActor<AWHCharacter>(Spawn);
    auto* PC = World->SpawnActor<APlayerController>(Spawn);
    PC->Possess(Player);
    Player->SetPlayerState(World->SpawnActor<APlayerState>(Spawn));
    auto* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Player);
    if (!TestNotNull(TEXT("플레이어 ASC"), ASC)) return false;
    ASC->InitAbilityActorInfo(Player, Player);
    auto* Carry = NewObject<UWHChampionCarryComponent>(Boss);
    Carry->RegisterComponent();
    auto* Move = Player->GetCharacterMovement();
    Move->SetMovementMode(MOVE_Walking);
    Boss->SetActorLocation(FVector(0, 0, 200));
    Player->SetActorLocation(FVector(200, 0, 200));
    const auto HitReact = FGameplayTag::RequestGameplayTag(TEXT("State.HitReact"));
    const auto Dead = FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Dead"));
    FGameplayTagContainer Attack(FGameplayTag::RequestGameplayTag(TEXT("Ability.Attack.Basic")));
    FGameplayTagContainer Dodge(FGameplayTag::RequestGameplayTag(TEXT("Ability.Movement.Dodge")));
    // 원래 있던 제한이 붙잡기 해제와 함께 사라지지 않는지 확인
    ASC->AddLooseGameplayTag(HitReact);
    ASC->BlockAbilitiesWithTags(Attack);
    TestTrue(TEXT("붙잡기 시작"), Carry->BeginCarry(Player));
    TestEqual(TEXT("이동 정지"), Move->MovementMode.GetValue(), MOVE_None);
    TestEqual(TEXT("기존 피격 태그 보존"), ASC->GetTagCount(HitReact), 2);
    TestTrue(TEXT("회피 차단"), ASC->AreAbilityTagsBlocked(Dodge));
    TestFalse(TEXT("같은 대상 중복 붙잡기 금지"), Carry->BeginCarry(Player));
    const FVector Before = Player->GetActorLocation();
    Boss->SetActorLocation(FVector(400, 0, 200));
    Carry->TickComponent(.016f, LEVELTICK_All, nullptr);
    TestTrue(TEXT("보스와 함께 전진"), Player->GetActorLocation().X > Before.X + 200.f);
    Carry->ReleaseCarry();
    TestEqual(TEXT("원래 걷기 복구"), Move->MovementMode.GetValue(), MOVE_Walking);
    TestEqual(TEXT("다른 피격 태그는 한 개 남음"), ASC->GetTagCount(HitReact), 1);
    TestFalse(TEXT("회피 제한 복구"), ASC->AreAbilityTagsBlocked(Dodge));
    TestTrue(TEXT("기존 공격 제한은 유지"), ASC->AreAbilityTagsBlocked(Attack));
    Carry->ReleaseCarry();
    TestEqual(TEXT("중복 해제로 다른 태그 제거하지 않음"), ASC->GetTagCount(HitReact), 1);
    ASC->RemoveLooseGameplayTag(HitReact);
    ASC->UnBlockAbilitiesWithTags(Attack);
    TestFalse(TEXT("원래 제한 해제 뒤 공격 가능"), ASC->AreAbilityTagsBlocked(Attack));

    // 벽은 보스보다 플레이어가 먼저 만나므로 플레이어의 이동 경로도 검사해야 함
    auto* Wall = World->SpawnActor<AActor>(Spawn);
    auto* Box = NewObject<UBoxComponent>(Wall);
    Wall->SetRootComponent(Box);
    Box->SetBoxExtent(FVector(20, 500, 500));
    Box->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
    Box->SetCollisionObjectType(ECC_WorldStatic);
    Box->SetCollisionResponseToAllChannels(ECR_Block);
    Box->RegisterComponent();
    Wall->SetActorLocation(FVector(800, 0, 200));
    TestTrue(TEXT("벽 검사 붙잡기"), Carry->BeginCarry(Player));
    Boss->SetActorLocation(FVector(750, 0, 200));
    Carry->TickComponent(.016f, LEVELTICK_All, nullptr);
    TestNull(TEXT("벽 충돌 시 해제"), Carry->GetCarriedCharacter());
    TestTrue(TEXT("벽 통과하지 않음"), Player->GetActorLocation().X < 800.f);
    TestEqual(TEXT("벽 충돌 뒤 이동 복구"), Move->MovementMode.GetValue(), MOVE_Walking);
    TestFalse(TEXT("벽 충돌 뒤 공격 복구"), ASC->AreAbilityTagsBlocked(Attack));

    TestTrue(TEXT("사망 검사 붙잡기"), Carry->BeginCarry(Player));
    ASC->AddLooseGameplayTag(Dead);
    Carry->ReleaseCarry();
    TestEqual(TEXT("죽은 대상의 이동은 다시 켜지 않음"), Move->MovementMode.GetValue(), MOVE_None);
    TestFalse(TEXT("사망해도 붙잡기 태그는 제거"), ASC->HasMatchingGameplayTag(HitReact));
    return true;
}
#endif
