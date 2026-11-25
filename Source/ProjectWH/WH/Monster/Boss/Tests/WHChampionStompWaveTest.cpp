#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "WH/Monster/Boss/Champion/Skills/WHChampionLandingShockwave.h"
#include "WH/Monster/Boss/Shared/WHChampionArena.h"
#include "WH/Monster/WHMonsterCharacterBase.h"
#include "WH/Characters/WHCharacter.h"
#include "WH/AbilitySystem/Attribute/WHCharacterAttributeSet.h"
#include "AbilitySystemComponent.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "GameplayEffect.h"
#include "Engine/World.h"
#include "Misc/ScopeExit.h"
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWHChampionStompWaveTest,"ProjectWH.Monster.Champion.StompWaveDamage",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FWHChampionStompWaveTest::RunTest(const FString& Parameters)
{
    UWorld* W=UWorld::CreateWorld(EWorldType::Game,false);
    ON_SCOPE_EXIT {W->DestroyWorld(false);};
    FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto* Boss=W->SpawnActor<AWHMonsterCharacterBase>(P);
    auto* Arena=W->SpawnActor<AWHChampionArena>(P);
    auto* Player=W->SpawnActor<AWHCharacter>(P);
    auto* PC=W->SpawnActor<APlayerController>(P);PC->Possess(Player);
    Player->SetPlayerState(W->SpawnActor<APlayerState>(P));
    auto* ASC=Player->GetAbilitySystemComponent();ASC->InitAbilityActorInfo(Player,Player);
    ASC->AddAttributeSetSubobject(CastChecked<UWHCharacterAttributeSet>(Player->GetDefaultSubobjectByName(TEXT("AttributeSet"))));
    auto* Basc=Boss->GetAbilitySystemComponent();Basc->InitAbilityActorInfo(Boss,Boss);
    Basc->AddAttributeSetSubobject(CastChecked<UWHCharacterAttributeSet>(Boss->GetDefaultSubobjectByName(TEXT("AttributeSet"))));
    Basc->SetNumericAttributeBase(UWHCharacterAttributeSet::GetMaxHealthAttribute(),100.f);
    Basc->SetNumericAttributeBase(UWHCharacterAttributeSet::GetHealthAttribute(),100.f);
    auto* Floor=W->SpawnActor<AActor>(P);auto* Box=NewObject<UBoxComponent>(Floor);Floor->SetRootComponent(Box);
    Box->SetBoxExtent(FVector(5000,5000,10));Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    Box->SetCollisionResponseToAllChannels(ECR_Block);Box->RegisterComponent();Floor->SetActorLocation(FVector(0,0,-10));
    FHitResult Ground;FCollisionQueryParams Q;Q.AddIgnoredActor(Boss);Q.AddIgnoredActor(Player);
    TestTrue(TEXT("점프 높이를 비교할 테스트 바닥"),W->LineTraceSingleByChannel(Ground,FVector(500,0,200),FVector(500,0,-200),ECC_Visibility,Q));
    auto* GE=NewObject<UGameplayEffect>();GE->DurationPolicy=EGameplayEffectDurationType::Instant;
    FGameplayModifierInfo Mod;Mod.Attribute=UWHCharacterAttributeSet::GetHealthAttribute();Mod.ModifierOp=EGameplayModOp::Additive;
    Mod.ModifierMagnitude=FScalableFloat(-10.f);GE->Modifiers.Add(Mod);
    const FGameplayEffectSpecHandle Spec(new FGameplayEffectSpec(GE,Basc->MakeEffectContext(),1.f));
    const float HH=Player->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    auto Reset=[&](float Height){ASC->SetNumericAttributeBase(UWHCharacterAttributeSet::GetMaxHealthAttribute(),100.f);ASC->SetNumericAttributeBase(UWHCharacterAttributeSet::GetHealthAttribute(),100.f);Player->SetActorLocation(FVector(500,0,HH+Height));W->TimeSeconds+=2.;};
    auto Wave=[&](bool Damage){P.Owner=Boss;auto* A=W->SpawnActor<AWHChampionLandingShockwave>(P);A->InitializeWave(1000,1.f,0.f);if(Damage)A->ConfigureDamage(Spec,Arena,40.f,1.f);W->TimeSeconds+=.6;A->Tick(.6f);return A;};
    Reset(0);auto* Standing=Wave(true);
    TestEqual(TEXT("지상에 남으면 피해"),ASC->GetNumericAttribute(UWHCharacterAttributeSet::GetHealthAttribute()),90.f);
    W->TimeSeconds+=.1;Standing->Tick(.1f);
    TestEqual(TEXT("한 파동에 중복 피해 없음"),ASC->GetNumericAttribute(UWHCharacterAttributeSet::GetHealthAttribute()),90.f);
    Reset(80);auto* Jumping=Wave(true);
    TestEqual(TEXT("바닥보다 높이 뜬 점프는 회피"),ASC->GetNumericAttribute(UWHCharacterAttributeSet::GetHealthAttribute()),100.f);
    Player->SetActorLocation(FVector(500,0,HH));W->TimeSeconds+=.1;Jumping->Tick(.1f);
    TestEqual(TEXT("통과 후 착지해도 재피격 안 함"),ASC->GetNumericAttribute(UWHCharacterAttributeSet::GetHealthAttribute()),100.f);
    Reset(0);const auto Inv=FGameplayTag::RequestGameplayTag(TEXT("State.Buff.Invulnerable"));ASC->AddLooseGameplayTag(Inv);auto* Dodging=Wave(true);
    TestEqual(TEXT("회피 무적은 피해 없음"),ASC->GetNumericAttribute(UWHCharacterAttributeSet::GetHealthAttribute()),100.f);
    ASC->RemoveLooseGameplayTag(Inv);W->TimeSeconds+=.1;Dodging->Tick(.1f);
    TestEqual(TEXT("회피 해제 뒤 같은 파동 재피격 없음"),ASC->GetNumericAttribute(UWHCharacterAttributeSet::GetHealthAttribute()),100.f);
    Reset(0);Wave(false);
    TestEqual(TEXT("기존 점프 착지 충격파는 피해 없음"),ASC->GetNumericAttribute(UWHCharacterAttributeSet::GetHealthAttribute()),100.f);
    return true;
}
#endif
