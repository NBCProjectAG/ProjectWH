#include "WHSuicideZombieDeathComponent.h"
#include "WH/Monster/Audio/WHMonsterAudioComponent.h"
#include "WH/Monster/WHMonsterCharacterBase.h"
#include "WH/Combat/WHCombatStatics.h"
#include "WH/Combat/WHDamageTypes.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "GameplayEffect.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "Engine/OverlapResult.h"
#include "Net/UnrealNetwork.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "TimerManager.h"
#include "WHZombieDiveImpact.h"
#include "Components/DecalComponent.h"
#include "Materials/MaterialInterface.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "GameFramework/GameStateBase.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
    constexpr float WarningSeconds = .75f;
    double ServerTime(UWorld* World)
    {
        const auto* State = World->GetGameState();
        return State ? State->GetServerWorldTimeSeconds() : World->GetTimeSeconds();
    }
}
#include "GameFramework/CharacterMovementComponent.h"
#include "WH/AbilitySystem/Attribute/WHCharacterAttributeSet.h"
#include "WH/Monster/Poison/WHMonsterPoisonComponent.h"

UWHSuicideZombieDeathComponent::UWHSuicideZombieDeathComponent()
{
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.TickInterval = 0.05f;
    SetIsReplicatedByDefault(true);
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> CircleMat(TEXT("/Game/WH/Monster/VFX/Champion/M_ChampionStompWarning.M_ChampionStompWarning"));
    WarningMaterial = CircleMat.Object;
    DecayPoison.PoisonId = TEXT("ZombieDecay");
    DecayPoison.Duration = 5.f;
    DecayPoison.Interval = 1.f;
    // 매초 그 시점의 현재 체력 5%. 최초 체력이나 최대 체력으로 고정하지 않는다.
    DecayPoison.DamageBasis = EWHMonsterPoisonDamageBasis::CurrentHealthPerTick;
    DecayPoison.TickFraction = .05f;
    DecayPoison.MaxStacks = 1;
    DecayPoison.SlowFraction = .15f;
    DecayPoison.AttackSlowFraction = .3f;
}
void UWHSuicideZombieDeathComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(UWHSuicideZombieDeathComponent, Warning);
    DOREPLIFETIME(UWHSuicideZombieDeathComponent, ExplosionLocation);
    DOREPLIFETIME(UWHSuicideZombieDeathComponent, bExploded);
}
void UWHSuicideZombieDeathComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction)
{
    Super::TickComponent(DeltaTime, TickType, TickFunction);
    auto* Monster = Cast<AWHMonsterCharacterBase>(GetOwner());
    if (!Monster || bExploded) return;
    if (Monster->HasAuthority())
    {
        float Remaining = BIG_NUMBER;
        FVector Center = GetBlastCenter();
        if (Monster->IsDead())
        {
            if (!bDeathObserved)
            {
                bDeathObserved = true;
                DeathTime = GetWorld()->GetTimeSeconds();
            }
            Remaining = FMath::Max(.1f, ExplosionDelay) - (GetWorld()->GetTimeSeconds() - DeathTime);
            if (Remaining <= 0.f) { Explode(); return; }
        }
        else if (const auto* Anim = Monster->GetMesh()->GetAnimInstance())
        {
            // 몽타주의 실제 재생속도와 착지 노티파이를 읽어 경고 시각을 맞춘다.
            if (const auto* Montage = Anim->GetCurrentActiveMontage())
            {
                for (const auto& Event : Montage->Notifies)
                {
                    if (!Event.Notify || !Event.Notify->IsA<UWHZombieDiveImpact>()) continue;
                    const float Rate = Anim->Montage_GetPlayRate(Montage) * Montage->RateScale;
                    if (Rate <= SMALL_NUMBER) break;
                    Remaining = FMath::Max(0.f, (Event.GetTriggerTime() - Anim->Montage_GetPosition(Montage)) / Rate);
                    FVector Travel = Monster->GetVelocity() * Remaining;
                    Travel.Z = 0;
                    const auto* Capsule = Monster->GetCapsuleComponent();
                    FHitResult Hit;
                    FCollisionQueryParams Params(SCENE_QUERY_STAT(ZombieDivePrediction),false,Monster);
                    const FVector Start = Monster->GetActorLocation();
                    if (!Travel.IsNearlyZero() && GetWorld()->SweepSingleByChannel(Hit,Start,Start+Travel,FQuat::Identity,
                        Capsule->GetCollisionObjectType(),FCollisionShape::MakeCapsule(Capsule->GetScaledCapsuleRadius(),Capsule->GetScaledCapsuleHalfHeight() - 2.f),Params, FCollisionResponseParams(Capsule->GetCollisionResponseToChannels())))
                        Travel *= Hit.Time;
                    Center += Travel;
                    break;
                }
            }
        }
        UpdateWarning(Remaining, Center);
    }
    OnRep_Warning();
}
FVector UWHSuicideZombieDeathComponent::GetBlastCenter() const
{
    const auto* Monster = CastChecked<AWHMonsterCharacterBase>(GetOwner());
    const auto* Mesh = Monster->GetMesh();
    return Mesh && Mesh->DoesSocketExist(ExplosionBone) ? Mesh->GetSocketLocation(ExplosionBone) : Monster->GetActorLocation();
}
void UWHSuicideZombieDeathComponent::UpdateWarning(float Remaining, const FVector& Center)
{
    const bool bDeathWarning = bDeathObserved;
    if (!bDeathWarning && Remaining > WarningSeconds)
    {
        if (Warning.ImpactTime >= 0.) { Warning.ImpactTime = -1.; GetOwner()->ForceNetUpdate(); }
        return;
    }
    const bool bStarting = Warning.ImpactTime < 0. || Warning.bDeathWarning != bDeathWarning;
    Warning.bDeathWarning = bDeathWarning;
    Warning.Center = Center;
    Warning.Radius = FMath::Max(1.f, ExplosionRadius);
    Warning.ImpactTime = ServerTime(GetWorld()) + Remaining;
    if (bStarting) GetOwner()->ForceNetUpdate();
}
void UWHSuicideZombieDeathComponent::OnRep_Warning()
{
    if (bExploded || GetNetMode() == NM_DedicatedServer) return;
    if (Warning.ImpactTime < 0.)
    {
        if (WarningCircle) WarningCircle->SetVisibility(false);
        return;
    }
    DrawWarning(Warning.bDeathWarning ? 1.f : FMath::Clamp(1. - (Warning.ImpactTime - ServerTime(GetWorld())) / WarningSeconds, 0., 1.));
}
void UWHSuicideZombieDeathComponent::DrawWarning(float Progress)
{
    if (!WarningMaterial) return;
    // 바닥에 수직 투영한다. 시체가 밀리거나 뛰어들다 막히면 중심도 따라간다.
    TArray<FHitResult> Hits;
    const FVector Start = Warning.Center + FVector(0,0,30);
    FCollisionObjectQueryParams Ground(ECC_WorldStatic);
    // 움직이는 바닥도 경고 원을 받을 수 있게 같이 검사한다.
    Ground.AddObjectTypesToQuery(ECC_WorldDynamic);
    FCollisionQueryParams Params(SCENE_QUERY_STAT(ZombieWarningGround),false,GetOwner());
    GetWorld()->LineTraceMultiByObjectType(Hits,Start,Start-FVector(0,0,2500),Ground,Params);
    const FHitResult* Floor = Hits.FindByPredicate([](const FHitResult& Hit)
    {
        return Hit.GetComponent() && !Cast<APawn>(Hit.GetActor()) && Hit.ImpactNormal.Z > 0.f &&
            Hit.GetComponent()->GetCollisionResponseToChannel(ECC_Pawn) == ECR_Block;
    });
    if (!Floor)
    {
        if (WarningCircle) WarningCircle->SetVisibility(false);
        return;
    }
    if (!WarningCircle)
    {
        WarningCircle = NewObject<UDecalComponent>(GetOwner(),TEXT("ZombieExplosionCircle"));
        WarningCircle->SetDecalMaterial(WarningMaterial);
        WarningCircle->FadeScreenSize = 0.f;
        WarningCircle->RegisterComponent();
    }
    const float Size = FMath::Max(.1f, Warning.Radius * Progress);
    WarningCircle->DecalSize = FVector(25.f,Size,Size);
    WarningCircle->SetWorldLocationAndRotation(Floor->ImpactPoint,FRotator(-90,0,0));
    WarningCircle->SetVisibility(true);
    WarningCircle->MarkRenderStateDirty();
}
void UWHSuicideZombieDeathComponent::OnDiveImpact()
{
    auto* Zombie = Cast<AWHMonsterCharacterBase>(GetOwner());
    if (!Zombie || !Zombie->HasAuthority() || Zombie->IsDead()) return;
    // 단차 때문에 몸이 아직 공중이면 실제 바닥 충돌까지 기다린다.
    if (Zombie->GetCharacterMovement()->IsFalling())
    {
        Zombie->LandedDelegate.AddUniqueDynamic(this, &ThisClass::OnDiveLanded);
        return;
    }
    OnDiveLanded(FHitResult());
}
void UWHSuicideZombieDeathComponent::OnDiveLanded(const FHitResult& Hit)
{
    auto* Zombie = Cast<AWHMonsterCharacterBase>(GetOwner());
    if (!Zombie) return;
    Zombie->LandedDelegate.RemoveDynamic(this, &ThisClass::OnDiveLanded);
    if (!Zombie->HasAuthority() || Zombie->IsDead()) return;
    if (auto* ASC = Zombie->GetAbilitySystemComponent())
    {
        // 사망 처리에서 공격을 끊고 현재 자세를 래그돌로 넘긴다.
        ASC->SetNumericAttributeBase(UWHCharacterAttributeSet::GetHealthAttribute(), 0.f);
        if (Zombie->IsDead()) Explode();
    }
}
void UWHSuicideZombieDeathComponent::Explode()
{
    auto* Monster = Cast<AWHMonsterCharacterBase>(GetOwner());
    if (!Monster || !Monster->HasAuthority() || !Monster->IsDead() || bExploded) return;
    // 먼저 완료 표시해서 여러 부위가 겹치거나 재진입해도 폭발은 한 번만 적용한다.
    bExploded = true;
    ExplosionLocation = GetBlastCenter();
    UpdateWarning(0.f, ExplosionLocation);
    auto* SourceASC = Monster->GetAbilitySystemComponent();
    if (SourceASC && ((DamageEffect && DamageMultiplier > 0.f) || bApplyDecayPoison))
    {
        TArray<FOverlapResult> Hits;
        FCollisionQueryParams Params(SCENE_QUERY_STAT(ZombieDeathExplosion), false, Monster);
        GetWorld()->OverlapMultiByObjectType(Hits, ExplosionLocation, FQuat::Identity,
            FCollisionObjectQueryParams(ECC_Pawn), FCollisionShape::MakeSphere(FMath::Max(1.f, ExplosionRadius)), Params);
        TSet<AActor*> Damaged;
        for (const auto& Hit : Hits)
        {
            auto* Victim = Cast<APawn>(Hit.GetActor());
            if (!Victim || !Victim->IsPlayerControlled() || Damaged.Contains(Victim)) continue;
            Damaged.Add(Victim);
            auto* TargetASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Victim);
            if (!TargetASC || FWHCombatStatics::IsInvulnerable(TargetASC)
                || TargetASC->HasMatchingGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Dead")))) continue;
            FCollisionQueryParams WallParams = Params;
            WallParams.AddIgnoredActor(Victim);
            if (GetWorld()->LineTraceTestByChannel(ExplosionLocation, Victim->GetActorLocation(), ECC_Visibility, WallParams)) continue;
            // 독은 시체가 사라져도 서버의 독 관리자가 만료까지 유지한다.
            if (bApplyDecayPoison)
                if (auto* Poison = GetWorld()->GetSubsystem<UWHMonsterPoisonSubsystem>())
                    Poison->ApplyPoison(Monster, Victim, DecayPoison);
            if (!DamageEffect || DamageMultiplier <= 0.f) continue;
            auto Context = SourceASC->MakeEffectContext();
            Context.AddSourceObject(Monster);
            Context.AddHitResult(FHitResult(Victim, Victim->GetRootComponent() ? Cast<UPrimitiveComponent>(Victim->GetRootComponent()) : nullptr, Victim->GetActorLocation(), FVector::UpVector), true);
            auto Spec = SourceASC->MakeOutgoingSpec(DamageEffect, 1.f, Context);
            if (!Spec.IsValid()) continue;
            Spec.Data->SetSetByCallerMagnitude(WHDamageTags::SetByCaller_Coefficient, DamageMultiplier);
            SourceASC->ApplyGameplayEffectSpecToTarget(*Spec.Data.Get(), TargetASC);
        }
    }
    Monster->ForceNetUpdate();
    OnRep_Exploded();
    SetComponentTickEnabled(false);
}
void UWHSuicideZombieDeathComponent::OnRep_Exploded()
{
    if (!bExploded || bVisualPlayed || GetNetMode() == NM_DedicatedServer) return;
    bVisualPlayed = true;
    if (auto* Audio = GetOwner()->FindComponentByClass<UWHMonsterAudioComponent>())
    {
        Audio->PlayLocal(TEXT("DeathExplosion"), ExplosionLocation);
    }
    Warning.Center = ExplosionLocation;
    if (Warning.Radius > 0.f) DrawWarning(1.f);
    if (WarningCircle)
    {
        // 폭발 프레임에 전체 반경을 보여주고 즉시 정리한다.
        FTimerHandle RemoveCircleTimer;
        GetWorld()->GetTimerManager().SetTimer(RemoveCircleTimer, FTimerDelegate::CreateWeakLambda(this,[this]()
        {
            if (WarningCircle) { WarningCircle->DestroyComponent(); WarningCircle = nullptr; }
        }), .06f, false);
    }
    const FVector Scale(FMath::Max(0.1f, EffectScale));
    if (SplashEffect) UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, SplashEffect, ExplosionLocation, FRotator::ZeroRotator, Scale);
    if (CloudEffect)
    {
        ActiveCloud = UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, CloudEffect, ExplosionLocation, FRotator::ZeroRotator, Scale);
        GetWorld()->GetTimerManager().SetTimer(CloudStopTimer, this, &ThisClass::StopCloud, FMath::Max(0.1f, CloudDuration), false);
    }
}
void UWHSuicideZombieDeathComponent::StopCloud()
{
    if (ActiveCloud) ActiveCloud->Deactivate();
    ActiveCloud = nullptr;
}
void UWHSuicideZombieDeathComponent::EndPlay(const EEndPlayReason::Type Reason)
{
    if (GetWorld()) GetWorld()->GetTimerManager().ClearTimer(CloudStopTimer);
    if (WarningCircle) { WarningCircle->DestroyComponent(); WarningCircle = nullptr; }
    StopCloud();
    Super::EndPlay(Reason);
}
