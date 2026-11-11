#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "WHBansheeBlackOrb.h"
#include "WH/Monster/WHMonsterCharacterBase.h"
#include "AbilitySystemComponent.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Engine/World.h"
#include "Misc/ScopeExit.h"
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWHBansheeOrbTest,"ProjectWH.Monster.Banshee.BlackOrb",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FWHBansheeOrbTest::RunTest(const FString& Parameters)
{
    UWorld* W=UWorld::CreateWorld(EWorldType::Game,false);
    ON_SCOPE_EXIT { W->DestroyWorld(false); };
    FActorSpawnParameters S;S.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto* Caster=W->SpawnActor<AWHMonsterCharacterBase>(S);
    auto* Victim=W->SpawnActor<AWHMonsterCharacterBase>(S);
    auto* PC=W->SpawnActor<APlayerController>(S);PC->Possess(Victim);Victim->SetPlayerState(W->SpawnActor<APlayerState>(S));
    auto* ASC=Victim->GetAbilitySystemComponent();ASC->InitAbilityActorInfo(Victim,Victim);
    auto* Orb=W->SpawnActor<AWHBansheeBlackOrb>(S);Orb->SetOwner(Caster);
    const float H=Victim->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    Victim->SetActorLocation(FVector(299,0,H));
    TestTrue(TEXT("공중 구체 높이와 무관하게 지상 3m 안쪽 판정"),Orb->CanAffect(Victim,300));
    Victim->SetActorLocation(FVector(301,0,H));
    TestFalse(TEXT("3m 밖에서 흡입 중단"),Orb->CanAffect(Victim,300));
    Victim->SetActorLocation(FVector(100,0,H+300));
    TestFalse(TEXT("다른 층은 판정 제외"),Orb->CanAffect(Victim,300));
    Victim->SetActorLocation(FVector(100,0,H));
    const auto Dead=FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Dead"));ASC->AddLooseGameplayTag(Dead);
    TestFalse(TEXT("죽은 대상 제외"),Orb->CanAffect(Victim,300));ASC->RemoveLooseGameplayTag(Dead);
    auto* CasterASC=Caster->GetAbilitySystemComponent();CasterASC->InitAbilityActorInfo(Caster,Caster);
    Orb->Settings.PullSpeed=270.f;
    Orb->StartedAt=W->GetTimeSeconds();
    TestEqual(TEXT("흡입량은 이동 시간에 비례"),Orb->CalculatePullOffset(Victim,.1f).X,-27.0);
    const auto Dodge=FGameplayTag::RequestGameplayTag(TEXT("State.Buff.Invulnerable"));
    ASC->AddLooseGameplayTag(Dodge);
    TestTrue(TEXT("회피 시작 즉시 흡입 제외"),Orb->CalculatePullOffset(Victim,.1f).IsZero());
    ASC->RemoveLooseGameplayTag(Dodge);
    TestTrue(TEXT("회피 종료 후 범위 안이면 흡입 재개"),Orb->CalculatePullOffset(Victim,.1f).X<0.f);
    const auto Dodging=FGameplayTag::RequestGameplayTag(TEXT("State.Dodging"));
    ASC->AddLooseGameplayTag(Dodging);
    TestTrue(TEXT("일반 무적 태그 없이 회피만 해도 흡입 제외"),Orb->CalculatePullOffset(Victim,.1f).IsZero());
    ASC->RemoveLooseGameplayTag(Dodging);
    TestTrue(TEXT("회피 종료 후 정상 흡입 복귀"),Orb->CalculatePullOffset(Victim,.1f).X<0.f);
    Victim->SetActorLocation(FVector(12,0,H));
    TestEqual(TEXT("긴 프레임에도 중심을 지나치지 않음"),Orb->CalculatePullOffset(Victim,.5f).X,-2.0);
    Victim->SetActorLocation(FVector(100,0,H));
    Orb->StartedAt=W->GetTimeSeconds()-2.;
    TestTrue(TEXT("복제 종료 알림이 늦어도 폭발 시간에는 흡입 중단"),Orb->CalculatePullOffset(Victim,.1f).IsZero());
    Orb->StartedAt=W->GetTimeSeconds();
    const float OriginalSpeed=Victim->GetCharacterMovement()->MaxWalkSpeed;
    Orb->UpdatePull();TestEqual(TEXT("흡입은 대상당 한 번 등록"),Orb->PullSources.Num(),1);
    Orb->ClearPulls();TestTrue(TEXT("중단 시 흡입 소스 해제"),Orb->PullSources.IsEmpty());
    TestEqual(TEXT("흡입 후 기존 이동속도 보존"),Victim->GetCharacterMovement()->MaxWalkSpeed,OriginalSpeed);
    Orb->Explode();Orb->Explode();TestTrue(TEXT("폭발 중복 처리 차단"),Orb->bExploded);
    auto* Source=Caster->GetAbilitySystemComponent();Source->InitAbilityActorInfo(Caster,Caster);
    auto Ability=Source->GiveAbility(FGameplayAbilitySpec(UWHBansheeBlackOrbAbility::StaticClass(),1));Source->TryActivateAbility(Ability);
    TestFalse(TEXT("캐스팅 설정 누락 시 공격 태그 회수"),Source->HasMatchingGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("State.Attacking"))));
    return true;
}
#endif


