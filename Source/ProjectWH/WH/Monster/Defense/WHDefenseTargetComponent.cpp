#include "WHDefenseTargetComponent.h"
#include "GameFramework/Actor.h"
#include "Engine/World.h"
#include "Net/UnrealNetwork.h"

const FName UWHDefenseTargetComponent::TargetTag(TEXT("WH.DefenseTarget"));
UWHDefenseTargetComponent::UWHDefenseTargetComponent()
{
    SetIsReplicatedByDefault(true);
}
void UWHDefenseTargetComponent::BeginPlay()
{
    Super::BeginPlay();
    UpdateTargetTag();
    if (GetOwner()->HasAuthority())
    {
        RegisteredRegistry=GetWorld()->GetSubsystem<UWHDefenseTargetRegistry>();
        if (auto* Registry=RegisteredRegistry.Get()) Registry->Targets.AddUnique(this);
    }
}
void UWHDefenseTargetComponent::EndPlay(const EEndPlayReason::Type Reason)
{
    // 월드 종료 중에는 GetWorld()가 없을 수 있어 등록 당시 목록만 정리한다.
    if (auto* Registry=RegisteredRegistry.Get()) Registry->Targets.Remove(this);
    RegisteredRegistry.Reset();
    if (auto* Owner=GetOwner()) Owner->Tags.Remove(TargetTag);
    Super::EndPlay(Reason);
}
void UWHDefenseTargetComponent::UpdateTargetTag()
{
    if (auto* Owner=GetOwner())
    {
        if (bTargetEnabled) Owner->Tags.AddUnique(TargetTag);
        else Owner->Tags.Remove(TargetTag);
    }
}
void UWHDefenseTargetComponent::OnRep_TargetEnabled() { UpdateTargetTag(); }
void UWHDefenseTargetComponent::SetTargetEnabled(bool bEnabled)
{
    auto* Owner=GetOwner();
    if (!Owner || !Owner->HasAuthority()) return;
    bTargetEnabled=bEnabled;
    UpdateTargetTag();
    Owner->ForceNetUpdate();
}
bool UWHDefenseTargetComponent::IsAvailable() const
{
    const auto* Owner=GetOwner();
    return bTargetEnabled && IsValid(Owner) && !Owner->IsActorBeingDestroyed() && Owner->ActorHasTag(TargetTag);
}
UWHDefenseTargetComponent* UWHDefenseTargetComponent::Find(const AActor* Actor)
{
    return IsValid(Actor)?Actor->FindComponentByClass<UWHDefenseTargetComponent>():nullptr;
}
AActor* UWHDefenseTargetComponent::SelectTarget(const AActor* Monster,AActor* Current)
{
    if (!IsValid(Monster) || !Monster->HasAuthority() || !Monster->GetWorld()) return nullptr;
    const auto* Registry=Monster->GetWorld()->GetSubsystem<UWHDefenseTargetRegistry>();
    if (!Registry) return nullptr;
    AActor* Best=nullptr;
    double BestDistance=DBL_MAX;
    for (const auto& Weak:Registry->Targets)
    {
        const auto* Target=Weak.Get();
        if (!Target || !Target->IsAvailable() || Target->GetOwner()==Monster) continue;
        const double Distance=FVector::DistSquared(Monster->GetActorLocation(),Target->GetOwner()->GetActorLocation());
        if (Target->AggroRadius>0.f && Distance>FMath::Square(Target->AggroRadius)) continue;
        if (Target->GetOwner()==Current) return Current;
        if (Distance<BestDistance) { BestDistance=Distance; Best=Target->GetOwner(); }
    }
    return Best;
}
void UWHDefenseTargetComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(UWHDefenseTargetComponent,bTargetEnabled);
}
