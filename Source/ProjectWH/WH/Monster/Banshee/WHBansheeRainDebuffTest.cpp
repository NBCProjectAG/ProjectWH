#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "WHBansheeRainDebuff.h"
#include "WHBansheeCursedRain.h"
#include "WH/Characters/WHCharacter.h"
#include "WH/AbilitySystem/Attribute/WHCharacterAttributeSet.h"
#include "AbilitySystemComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Misc/ScopeExit.h"
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWHRainDebuffTest,"ProjectWH.Monster.Banshee.RainDebuff",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FWHRainDebuffTest::RunTest(const FString& Parameters)
{
 auto Slow=[](float T){return UWHBansheeCursedRainComponent::CalculateArmSlow(T,.8f,10,4,25.f,2.5f,40.f);};
 TestEqual(TEXT("Initial two arms use base slow"),Slow(0),25.f);
 TestEqual(TEXT("First three added arms"),Slow(.81f),32.5f);
 TestEqual(TEXT("Second group reaches cap"),Slow(1.61f),40.f);
 TestEqual(TEXT("Long exposure stays capped"),Slow(50),40.f);
 UWorld* W=UWorld::CreateWorld(EWorldType::Game,false); ON_SCOPE_EXIT { W->DestroyWorld(false); };
 FActorSpawnParameters S;S.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
 auto* T=W->SpawnActor<AWHCharacter>(S);W->SpawnActor<APlayerController>(S)->Possess(T);T->SetPlayerState(W->SpawnActor<APlayerState>(S));
 auto* A=T->GetAbilitySystemComponent();A->InitAbilityActorInfo(T,T);A->AddAttributeSetSubobject(CastChecked<UWHCharacterAttributeSet>(T->GetDefaultSubobjectByName(TEXT("AttributeSet"))));
 auto Speed=UWHCharacterAttributeSet::GetMoveSpeedAttribute();auto Taken=UWHCharacterAttributeSet::GetDamageTakenMultiplierAttribute();A->SetNumericAttributeBase(Speed,600);A->SetNumericAttributeBase(Taken,1);
 auto* R=W->SpawnActor<AActor>(S);auto* R2=W->SpawnActor<AActor>(S);
 auto Apply=[&](AActor* Source,float Slow,float Damage,float Linger){UWHBansheeRainDebuffComponent::Apply(T,Source,Slow,Damage,Linger);};
 auto Advance=[&](float Dt){W->TimeSeconds+=Dt;if(auto* C=T->FindComponentByClass<UWHBansheeRainDebuffComponent>())C->TickComponent(Dt,LEVELTICK_All,nullptr);};
 Apply(R,25,15,3);TestEqual(TEXT("Slow applies"),A->GetNumericAttribute(Speed),450.f);TestEqual(TEXT("Damage taken multiplier applies"),A->GetNumericAttribute(Taken),1.15f);
 UWHBansheeRainDebuffComponent::Leave(T,R);Advance(2.9f);TestEqual(TEXT("Persists before three seconds"),A->GetNumericAttribute(Speed),450.f);
 Apply(R,25,15,3);Advance(1);TestEqual(TEXT("Reentry cancels expiry"),A->GetNumericAttribute(Speed),450.f);
 Apply(R2,40,30,3);TestEqual(TEXT("Overlapping rain uses strongest slow"),A->GetNumericAttribute(Speed),360.f);
 TestEqual(TEXT("Overlapping rain uses strongest damage multiplier"),A->GetNumericAttribute(Taken),1.3f);
 UWHBansheeRainDebuffComponent::Leave(T,R2);Advance(3.1f);TestEqual(TEXT("Weaker active rain remains"),A->GetNumericAttribute(Speed),450.f);
 A->SetNumericAttributeBase(Speed,800);TestEqual(TEXT("Other speed changes remain scaled"),A->GetNumericAttribute(Speed),600.f);
 UWHBansheeRainDebuffComponent::Leave(T,R);Advance(3.1f);TestEqual(TEXT("Restores latest speed"),A->GetNumericAttribute(Speed),800.f);TestEqual(TEXT("Restores damage multiplier"),A->GetNumericAttribute(Taken),1.f);
 Apply(R,25,15,0);UWHBansheeRainDebuffComponent::Leave(T,R);TestEqual(TEXT("Zero linger removes immediately"),A->GetNumericAttribute(Speed),800.f);
 Apply(R,25,15,3);A->AddLooseGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Dead")));Advance(.1f);TestEqual(TEXT("Death clears debuff"),A->GetNumericAttribute(Speed),800.f);
 return true;
}
#endif
