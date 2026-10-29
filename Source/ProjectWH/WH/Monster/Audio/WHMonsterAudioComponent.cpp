#include "WHMonsterAudioComponent.h"
#include "WH/Monster/WHMonsterCharacterBase.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundAttenuation.h"

UWHMonsterAudioComponent::UWHMonsterAudioComponent()
{
    PrimaryComponentTick.bCanEverTick=false;
    SetIsReplicatedByDefault(true);
}
void UWHMonsterAudioComponent::Emit(AActor* Actor,FName Event,const FVector& Location)
{
    if (IsValid(Actor))
        if (auto* Audio=Actor->FindComponentByClass<UWHMonsterAudioComponent>()) Audio->PlayEvent(Event,Location);
}
void UWHMonsterAudioComponent::PlayEvent(FName Event,FVector Location)
{
    if (GetOwner() && GetOwner()->HasAuthority()) MulticastPlayEvent(Event,Location);
}
void UWHMonsterAudioComponent::MulticastPlayEvent_Implementation(FName Event,FVector Location)
{
    PlayLocal(Event,Location);
}
void UWHMonsterAudioComponent::PlayLocal(FName Event,const FVector& Location)
{
    if (!GetWorld() || GetNetMode()==NM_DedicatedServer) return;
    const auto* Setting=Sounds.Find(Event);
    if (!Setting || !Setting->Sound || Setting->Volume<=0.f) return;
    const double Now=GetWorld()->GetTimeSeconds();
    if (const double* Last=LastPlayed.Find(Event))
        if (Now-*Last<FMath::Max(0.f,Setting->MinimumInterval)) return;
    LastPlayed.Add(Event,Now);
    UGameplayStatics::PlaySoundAtLocation(this,Setting->Sound,Location,Setting->Volume,
        FMath::Max(.1f,Setting->Pitch),0.f,Setting->Attenuation);
}
void UWHMonsterSoundNotify::Notify(USkeletalMeshComponent* Mesh,UAnimSequenceBase* Animation,const FAnimNotifyEventReference& EventReference)
{
    if (!Mesh || !Mesh->GetOwner()) return;
    auto* Monster=Cast<AWHMonsterCharacterBase>(Mesh->GetOwner());
    // 에디터 프리뷰 액터와 죽은 몬스터에서는 걷기·공격 소리가 남지 않게 한다.
    if (!Monster || Monster->IsDead()) return;
    if (auto* Audio=Monster->FindComponentByClass<UWHMonsterAudioComponent>())
        Audio->PlayLocal(Event,Socket.IsNone()?Monster->GetActorLocation():Mesh->GetSocketLocation(Socket));
}
