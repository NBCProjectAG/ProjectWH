#include "WHSuicideZombieDeathComponent.h"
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

UWHSuicideZombieDeathComponent::UWHSuicideZombieDeathComponent()
{
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.TickInterval = 0.05f;
    SetIsReplicatedByDefault(true);
}
void UWHSuicideZombieDeathComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(UWHSuicideZombieDeathComponent, ExplosionLocation);
    DOREPLIFETIME(UWHSuicideZombieDeathComponent, bExploded);
}
void UWHSuicideZombieDeathComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction)
{
    Super::TickComponent(DeltaTime, TickType, TickFunction);
    auto* Monster = Cast<AWHMonsterCharacterBase>(GetOwner());
    if (!Monster || !Monster->HasAuthority() || bExploded) return;
    if (!Monster->IsDead()) return;
    if (!bDeathObserved)
    {
        bDeathObserved = true;
        DeathTime = GetWorld()->GetTimeSeconds();
    }
    if (GetWorld()->GetTimeSeconds() - DeathTime >= FMath::Max(0.1f, ExplosionDelay)) Explode();
}
void UWHSuicideZombieDeathComponent::Explode()
{
    auto* Monster = Cast<AWHMonsterCharacterBase>(GetOwner());
    if (!Monster || !Monster->HasAuthority() || !Monster->IsDead() || bExploded) return;
    // 먼저 완료 표시해서 여러 부위가 겹치거나 재진입해도 폭발은 한 번만 적용한다.
    bExploded = true;
    ExplosionLocation = Monster->GetActorLocation();
    if (auto* Mesh = Monster->GetMesh(); Mesh && Mesh->DoesSocketExist(ExplosionBone))
        ExplosionLocation = Mesh->GetSocketLocation(ExplosionBone);
    auto* SourceASC = Monster->GetAbilitySystemComponent();
    if (SourceASC && DamageEffect && DamageMultiplier > 0.f)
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
    StopCloud();
    Super::EndPlay(Reason);
}
