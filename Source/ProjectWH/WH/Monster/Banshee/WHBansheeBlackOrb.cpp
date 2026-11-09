#include "WHBansheeBlackOrb.h"
#include "WH/Monster/WHMonsterCharacterBase.h"
#include "WH/Combat/WHCombatStatics.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "AIController.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Animation/AnimMontage.h"
#include "Engine/World.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/RootMotionSource.h"
#include "GameplayEffect.h"
#include "Kismet/GameplayStatics.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
    // 흡입이 끝날 때 가산 속도를 관성으로 남기지 않고, 플레이어가 원래 내던 속도로 돌아간다.
    void RemovePull(UCharacterMovementComponent* Move, uint16 ID)
    {
        if(auto Source=Move->GetRootMotionSourceByID(ID))
        {
            Source->FinishVelocityParams.Mode=ERootMotionFinishVelocityMode::SetVelocity;
            Source->FinishVelocityParams.SetVelocity=Move->CurrentRootMotion.bIsAdditiveVelocityApplied
                ? Move->CurrentRootMotion.LastPreAdditiveVelocity : Move->Velocity;
        }
        Move->RemoveRootMotionSourceByID(ID);
    }
    double OrbTime(const UWorld* W) { return W->GetGameState() ? W->GetGameState()->GetServerWorldTimeSeconds() : W->GetTimeSeconds(); }
    bool Alive(AActor* A)
    {
        auto* ASC=UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(A);
        return IsValid(A) && ASC && !ASC->HasMatchingGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Dead")));
    }
}
AWHBansheeBlackOrb::AWHBansheeBlackOrb()
{
    bReplicates=true; PrimaryActorTick.bCanEverTick=true; SetReplicateMovement(false);
    RootComponent=CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere"));
    auto MakeMesh=[&](FName Name)
    {
        auto* C=CreateDefaultSubobject<UStaticMeshComponent>(Name);C->SetupAttachment(RootComponent);
        C->SetStaticMesh(Sphere.Object);C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        C->SetGenerateOverlapEvents(false);C->SetCastShadow(false);return C;
    };
    Core=MakeMesh(TEXT("Core"));Wave=MakeMesh(TEXT("Wave"));
    for(int32 I=0;I<16;++I) Wisps.Add(MakeMesh(*FString::Printf(TEXT("Wisp%d"),I)));
}
void AWHBansheeBlackOrb::BeginPlay()
{
    Super::BeginPlay();
    if(HasAuthority()) { StartedAt=OrbTime(GetWorld());SetLifeSpan(FMath::Max(.1f,Settings.CompressionDuration)+.65f); }
    if(OrbMaterial) { Core->SetMaterial(0,OrbMaterial);for(auto W:Wisps) W->SetMaterial(0,OrbMaterial); }
    if(WaveMaterial) Wave->SetMaterial(0,WaveMaterial);
    Wave->SetVisibility(false);
}
void AWHBansheeBlackOrb::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AWHBansheeBlackOrb,Settings);DOREPLIFETIME(AWHBansheeBlackOrb,StartedAt);
    DOREPLIFETIME(AWHBansheeBlackOrb,OrbMaterial);DOREPLIFETIME(AWHBansheeBlackOrb,WaveMaterial);
}
bool AWHBansheeBlackOrb::CanAffect(ACharacter* P,float Radius) const
{
    if(!P || !P->IsPlayerControlled() || !Alive(P)) return false;
    const FVector L=P->GetActorLocation();
    if(FVector::DistSquared2D(L,GetActorLocation())>FMath::Square(FMath::Max(0.f,Radius))) return false;
    const float Foot=L.Z-P->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    if(FMath::Abs(Foot-GetActorLocation().Z)>Settings.MaxGroundHeightDifference) return false;
    auto* ASC=UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(P);
    if(FWHCombatStatics::IsInvulnerable(ASC)) return false;
    FCollisionQueryParams Q(SCENE_QUERY_STAT(BansheeOrbWall),false,this);Q.AddIgnoredActor(GetOwner());Q.AddIgnoredActor(P);
    return !GetWorld()->LineTraceTestByChannel(GetActorLocation()+FVector(0,0,50),L,ECC_Visibility,Q);
}
void AWHBansheeBlackOrb::ClearPulls()
{
    for(const auto& Entry:PullSources) if(auto* P=Entry.Key.Get()) RemovePull(P->GetCharacterMovement(),Entry.Value);
    PullSources.Reset();
}
void AWHBansheeBlackOrb::UpdatePull()
{
    // 같은 루트모션의 방향만 갱신한다. 매번 제거·추가하면 흡입 속도가 관성으로 누적된다.
    for(auto It=PullSources.CreateIterator();It;++It)
    {
        auto* P=It.Key().Get();
        if(!P || Settings.PullSpeed<=0.f || !CanAffect(P,Settings.PullRadius))
        {
            if(P) RemovePull(P->GetCharacterMovement(),It.Value());
            It.RemoveCurrent();
        }
    }
    if(Settings.PullSpeed<=0.f) return;
    for(TActorIterator<ACharacter> It(GetWorld());It;++It)
    {
        ACharacter* P=*It;if(!CanAffect(P,Settings.PullRadius)) continue;
        auto* Move=P->GetCharacterMovement();if(!Move || Move->MovementMode==MOVE_None) continue;
        FVector Direction=GetActorLocation()-P->GetActorLocation();Direction.Z=0;
        const float Distance=Direction.Size();
        const FVector Pull=Direction.GetSafeNormal()*FMath::Min(Settings.PullSpeed,FMath::Max(0.f,Distance-10.f)/.12f);
        if(auto* ID=PullSources.Find(P))
        {
            auto Existing=Move->GetRootMotionSourceByID(*ID);
            if(Existing.IsValid())
            {
                StaticCastSharedPtr<FRootMotionSource_ConstantForce>(Existing)->Force=Pull;
                continue;
            }
            PullSources.Remove(P);
        }
        if(Distance<10.f) continue;
        auto Force=MakeShared<FRootMotionSource_ConstantForce>();
        Force->InstanceName=*FString::Printf(TEXT("BansheePull_%s"),*GetName());
        Force->Priority=100;Force->AccumulateMode=ERootMotionAccumulateMode::Additive;
        Force->Force=Pull;
        Force->Duration=-1.f;
        const uint16 ID=Move->ApplyRootMotionSource(Force);PullSources.Add(P,ID);
    }
}
void AWHBansheeBlackOrb::Explode()
{
    if(bExploded) return;bExploded=true;ClearPulls();
    auto* Source=UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(GetOwner());
    if(!Source || !DamageEffect || Settings.DamageMultiplier<=0.f) return;
    for(TActorIterator<ACharacter> It(GetWorld());It;++It)
    {
        auto* P=*It;if(!CanAffect(P,Settings.ExplosionRadius)) continue;
        auto* ASC=UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(P);
        auto Context=Source->MakeEffectContext();Context.AddSourceObject(this);
        Context.AddHitResult(FHitResult(P,P->GetCapsuleComponent(),P->GetActorLocation(),FVector::UpVector),true);
        auto Spec=Source->MakeOutgoingSpec(DamageEffect,1.f,Context);if(!Spec.IsValid()) continue;
        Spec.Data->SetSetByCallerMagnitude(FGameplayTag::RequestGameplayTag(TEXT("Data.Damage.Coefficient")),Settings.DamageMultiplier);
        Spec.Data->SetSetByCallerMagnitude(FGameplayTag::RequestGameplayTag(TEXT("Data.Damage.Flat")),0.f);
        ASC->ApplyGameplayEffectSpecToSelf(*Spec.Data.Get());
    }
}
void AWHBansheeBlackOrb::Tick(float Dt)
{
    Super::Tick(Dt);
    const float Age=FMath::Max(0.,OrbTime(GetWorld())-StartedAt);
    const float Duration=FMath::Max(.1f,Settings.CompressionDuration);
    if(HasAuthority())
    {
        if(!Alive(GetOwner())) { Destroy();return; }
        if(Age>=Duration) Explode();
        else if(OrbTime(GetWorld())>=NextPullUpdate) { UpdatePull();NextPullUpdate=OrbTime(GetWorld())+.05; }
    }
    if(GetNetMode()==NM_DedicatedServer) return;
    const bool Burst=Age>=Duration;const float Alpha=FMath::Clamp(Age/Duration,0.f,1.f);
    const float Diameter=FMath::Lerp(Settings.InitialDiameter,Settings.CompressedDiameter,Alpha);
    Core->SetVisibility(!Burst);Core->SetRelativeLocation(FVector(0,0,Settings.OrbHeight));
    Core->SetRelativeScale3D(FVector(Diameter/100.f*(1.f+.04f*FMath::Sin(Age*24.f))));
    for(int32 I=0;I<Wisps.Num();++I)
    {
        auto* W=Wisps[I].Get();W->SetVisibility(!Burst);
        // 절반은 구체 표면에서 부풀고, 나머지는 바깥에서 중심으로 말려 들어온다.
        const float Cycle=FMath::Frac(Age*1.7f+I*.173f), Angle=I*2.39996f+Age*2.f;
        const float R=I<8 ? Diameter*.46f : FMath::Lerp(Settings.PullRadius,Diameter*.25f,Cycle);
        W->SetRelativeLocation(FVector(FMath::Cos(Angle)*R,FMath::Sin(Angle)*R,Settings.OrbHeight+FMath::Sin(I*1.7f+Age*5.f)*Diameter*.25f));
        W->SetRelativeScale3D(FVector(I<8 ? Diameter/100.f*(.17f+.06f*FMath::Sin(Age*19.f+I)) : .09f*(1-Cycle)));
    }
    Wave->SetVisibility(Burst);
    if(Burst)
    {
        const float T=FMath::Clamp((Age-Duration)/.55f,0.f,1.f);
        // 지상에서 보이는 수평 폭은 실제 피해 반경에 맞추고, 중심은 공중 구체 위치 유지.
        Wave->SetRelativeLocation(FVector(0,0,Settings.OrbHeight));
        Wave->SetRelativeScale3D(FVector(Settings.ExplosionRadius/50.f*FMath::Sqrt(T),Settings.ExplosionRadius/50.f*FMath::Sqrt(T),Settings.ExplosionRadius/50.f*FMath::Sqrt(T)*.6f));
        Wave->SetScalarParameterValueOnMaterials(TEXT("Opacity"),(1-T)*.65f);
    }
}
void AWHBansheeBlackOrb::EndPlay(const EEndPlayReason::Type R) { ClearPulls();Super::EndPlay(R); }

bool UWHBansheeBlackOrbAbility::CanStartMeleeAttack(const AWHMonsterCharacterBase* M,const AActor* T) const
{
    auto* S=M ? M->FindComponentByClass<UWHBansheeBlackOrbComponent>() : nullptr;
    if(!S || !S->CastMontage || !Alive(const_cast<AActor*>(T)) || M->IsDead()) return false;
    if(M->GetWorld()->GetTimeSeconds()<S->NextCastTime || FVector::Dist2D(M->GetActorLocation(),T->GetActorLocation())>S->CastRange) return false;
    FCollisionQueryParams Q(SCENE_QUERY_STAT(BansheeCastWall),false,M);Q.AddIgnoredActor(T);
    return !M->GetWorld()->LineTraceTestByChannel(M->GetActorLocation(),T->GetActorLocation(),ECC_Visibility,Q);
}
void UWHBansheeBlackOrbAbility::ActivateAbility(const FGameplayAbilitySpecHandle H,const FGameplayAbilityActorInfo* Info,const FGameplayAbilityActivationInfo A,const FGameplayEventData* E)
{
    UGameplayAbility::ActivateAbility(H,Info,A,E);
    auto* M=Cast<AWHMonsterCharacterBase>(GetAvatarActorFromActorInfo());
    auto* S=M ? M->FindComponentByClass<UWHBansheeBlackOrbComponent>() : nullptr;
    auto* AI=M ? Cast<AAIController>(M->GetController()) : nullptr;
    Target=AI && AI->GetBlackboardComponent() ? Cast<AActor>(AI->GetBlackboardComponent()->GetValueAsObject(TEXT("TargetActor"))) : nullptr;
    SpawnedOrb.Reset();
    if(!M || !M->HasAuthority() || !S || !CanStartMeleeAttack(M,Target.Get()) || !CommitAbility(H,Info,A)) { CastCancelled();return; }
    AI->StopMovement();M->GetCharacterMovement()->StopMovementImmediately();AI->SetFocus(Target.Get());
    S->NextCastTime=GetWorld()->GetTimeSeconds()+FMath::Max(.1f,S->Cooldown);
    const float Rate=FMath::Max(.1f,S->CastPlayRate);
    auto* Task=UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(this,NAME_None,S->CastMontage,Rate);
    Task->OnCompleted.AddDynamic(this,&ThisClass::CastFinished);Task->OnInterrupted.AddDynamic(this,&ThisClass::CastCancelled);Task->OnCancelled.AddDynamic(this,&ThisClass::CastCancelled);
    Task->ReadyForActivation();
    if(IsActive()) GetWorld()->GetTimerManager().SetTimer(ReleaseTimer,this,&ThisClass::ReleaseOrb,FMath::Max(.01f,S->ReleaseTime/Rate),false);
}
void UWHBansheeBlackOrbAbility::ReleaseOrb()
{
    auto* M=Cast<AWHMonsterCharacterBase>(GetAvatarActorFromActorInfo());auto* S=M ? M->FindComponentByClass<UWHBansheeBlackOrbComponent>() : nullptr;
    auto* P=Cast<ACharacter>(Target.Get());if(!IsActive() || !S || !Alive(P) || M->IsDead()) return;
    FCollisionQueryParams Q(SCENE_QUERY_STAT(BansheeOrbFloor),false,M);Q.AddIgnoredActor(P);
    FHitResult Floor;const FVector L=P->GetActorLocation();
    if(!GetWorld()->LineTraceSingleByChannel(Floor,L,L-FVector(0,0,2500),ECC_Visibility,Q)) return;
    const FTransform Transform(FRotator::ZeroRotator,Floor.ImpactPoint);
    auto* Orb=GetWorld()->SpawnActorDeferred<AWHBansheeBlackOrb>(AWHBansheeBlackOrb::StaticClass(),Transform,M,M,ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
    if(!Orb) return;
    Orb->Settings=S->Orb;Orb->DamageEffect=S->DamageEffect;Orb->OrbMaterial=S->OrbMaterial;Orb->WaveMaterial=S->WaveMaterial;
    UGameplayStatics::FinishSpawningActor(Orb,Transform);SpawnedOrb=Orb;
}
void UWHBansheeBlackOrbAbility::CastFinished() { EndAbility(CurrentSpecHandle,CurrentActorInfo,CurrentActivationInfo,true,false); }
void UWHBansheeBlackOrbAbility::CastCancelled() { EndAbility(CurrentSpecHandle,CurrentActorInfo,CurrentActivationInfo,true,true); }
void UWHBansheeBlackOrbAbility::EndAbility(const FGameplayAbilitySpecHandle H,const FGameplayAbilityActorInfo* I,const FGameplayAbilityActivationInfo A,bool R,bool Cancel)
{
    if(GetWorld()) GetWorld()->GetTimerManager().ClearTimer(ReleaseTimer);
    if(Cancel && SpawnedOrb.IsValid()) SpawnedOrb->Destroy();
    SpawnedOrb.Reset();Target.Reset();
    UGameplayAbility::EndAbility(H,I,A,R,Cancel);
}


