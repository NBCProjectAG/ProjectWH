#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "WHBansheeCursedRain.h"
#include "WH/Monster/WHMonsterCharacterBase.h"
#include "AbilitySystemComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "Misc/ScopeExit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWHBansheeRainTest,"ProjectWH.Monster.Banshee.CursedRain",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FWHBansheeRainTest::RunTest(const FString& Parameters)
{
    UWorld* W=UWorld::CreateWorld(EWorldType::Game,false);
    ON_SCOPE_EXIT { W->DestroyWorld(false); };
    FActorSpawnParameters S; S.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto* Caster=W->SpawnActor<AWHMonsterCharacterBase>(S);
    auto* Victim=W->SpawnActor<AWHMonsterCharacterBase>(S);
    Caster->SetActorLocation(FVector(-2000,0,100));
    auto* ASC=Victim->GetAbilitySystemComponent(); ASC->InitAbilityActorInfo(Victim,Victim);
    auto* Config=NewObject<UWHBansheeCursedRainComponent>(Caster);
    auto* Rain=W->SpawnActor<AWHBansheeCursedRain>(S); Rain->SetOwner(Caster); Rain->Initialize(Config);
    const float H=Victim->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    Victim->SetActorLocation(FVector(399,0,H));
    TestTrue(TEXT("기본 반경 4m 내부"),Rain->IsTargetInRange(Victim));
    Victim->SetActorLocation(FVector(401,0,H));
    TestFalse(TEXT("기본 반경 밖"),Rain->IsTargetInRange(Victim));
    Config->Radius=600; Config->Duration=3; Rain->Initialize(Config);
    TestTrue(TEXT("BP 반경 변경이 판정에도 반영"),Rain->IsTargetInRange(Victim));
    TestEqual(TEXT("지속시간 적용"),Rain->Duration,3.f);
    Rain->Tick(.01f);
    TestEqual(TEXT("연출 수평 배율도 반경과 일치"),Rain->GetActorScale3D().X,1.5);
    TestEqual(TEXT("비 높이는 유지"),Rain->GetActorScale3D().Z,1.0);
    Victim->SetActorLocation(FVector(100,0,H+121));
    TestFalse(TEXT("다른 층 제외"),Rain->IsTargetInRange(Victim));
    Victim->SetActorLocation(FVector(100,0,H));
    const auto Dead=FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Dead"));
    ASC->AddLooseGameplayTag(Dead);
    TestFalse(TEXT("죽은 대상 제외"),Rain->IsTargetInRange(Victim));
    ASC->RemoveLooseGameplayTag(Dead);
    TestFalse(TEXT("시전자 자신 제외"),Rain->IsTargetInRange(Caster));
    return true;
}
#endif
