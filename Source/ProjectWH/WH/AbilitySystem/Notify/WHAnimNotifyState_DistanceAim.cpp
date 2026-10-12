#include "WHAnimNotifyState_DistanceAim.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Components/SkeletalMeshComponent.h"
#include "AIController.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "GameFramework/Pawn.h"
#include "WH/Monster/WHMonsterCharacterBase.h"

UWHAnimNotifyState_DistanceAim::UWHAnimNotifyState_DistanceAim()
{
    bIsNativeBranchingPoint = true;
#if WITH_EDITORONLY_DATA
    bShouldFireInEditor = false;
#endif
}

UWHAnimNotifyState_DistanceAim* UWHAnimNotifyState_DistanceAim::InstallOnMontage(UAnimMontage* Montage)
{
#if WITH_EDITOR
    if (!Montage) return nullptr;
    const int32 Section = Montage->GetSectionIndex(TEXT("Aim"));
    if (Section == INDEX_NONE) return nullptr;
    float Start = 0.f, End = 0.f;
    Montage->GetSectionStartAndEndTime(Section, Start, End);
    if (End <= Start) return nullptr;
    Montage->Modify();
    Montage->Notifies.RemoveAll([](const FAnimNotifyEvent& Event) {
        return Cast<UWHAnimNotifyState_DistanceAim>(Event.NotifyStateClass) != nullptr;
    });
    auto* State = NewObject<UWHAnimNotifyState_DistanceAim>(Montage, NAME_None, RF_Transactional);
    if (Montage->AnimNotifyTracks.IsEmpty()) Montage->AnimNotifyTracks.Emplace(TEXT("1"), FLinearColor::White);
    FAnimNotifyEvent& Event = Montage->Notifies.AddDefaulted_GetRef();
    Event.NotifyStateClass = State;
    Event.NotifyName = TEXT("WH Distance Aim");
    Event.Guid = FGuid::NewGuid();
    Event.TrackIndex = 0;
    Event.MontageTickType = EMontageNotifyTickType::BranchingPoint;
    Event.Link(Montage, Start);
    Event.SetDuration(End - Start);
    Event.EndLink.Link(Montage, End);
    Montage->RefreshCacheData();
    Montage->MarkPackageDirty();
    return State;
#else
    return nullptr;
#endif
}

void UWHAnimNotifyState_DistanceAim::NotifyBegin(USkeletalMeshComponent* Mesh, UAnimSequenceBase* Animation,
    float Duration, const FAnimNotifyEventReference& Ref)
{
    APawn* Pawn = Mesh ? Cast<APawn>(Mesh->GetOwner()) : nullptr;
    UAnimInstance* Anim = Mesh ? Mesh->GetAnimInstance() : nullptr;
    UAnimMontage* Montage = Cast<UAnimMontage>(Animation);
    if (!Pawn || !Anim || !Montage || Duration <= 0.f) return;
    AWHMonsterCharacterBase* Monster = Cast<AWHMonsterCharacterBase>(Pawn);
    if (!Pawn->HasAuthority())
    {
        // AI controllers/blackboards do not exist on remote clients.
        if (Monster) Monster->ApplyReplicatedDistanceAim(Montage);
        return;
    }
    AAIController* AI = Cast<AAIController>(Pawn->GetController());
    UBlackboardComponent* BB = AI ? AI->GetBlackboardComponent() : nullptr;
    AActor* Target = BB ? Cast<AActor>(BB->GetValueAsObject(TEXT("TargetActor"))) : nullptr;
    float PlayRate = 1.f;
    if (IsValid(Target))
    {
        const float Alpha = FMath::Clamp((Pawn->GetDistanceTo(Target)-NearDistance)/FMath::Max(1.f,FarDistance-NearDistance),0.f,1.f);
        const float AimSeconds = FMath::Lerp(FMath::Clamp(NearAimSeconds,0.1f,Duration),Duration,Alpha);
        PlayRate = Duration/AimSeconds;
    }
    Anim->Montage_SetPlayRate(Montage, PlayRate);
    const int32 Section = Montage->GetSectionIndex(TEXT("Aim"));
    if (Monster && Section != INDEX_NONE)
    {
        float Start = 0.f, End = 0.f;
        Montage->GetSectionStartAndEndTime(Section, Start, End);
        Monster->BeginReplicatedDistanceAim(Montage, Start, End, PlayRate);
    }
}

void UWHAnimNotifyState_DistanceAim::NotifyEnd(USkeletalMeshComponent* Mesh, UAnimSequenceBase* Animation,
    const FAnimNotifyEventReference& Ref)
{
    UAnimInstance* Anim = Mesh ? Mesh->GetAnimInstance() : nullptr;
    UAnimMontage* Montage = Cast<UAnimMontage>(Animation);
    if (AWHMonsterCharacterBase* Monster = Mesh ? Cast<AWHMonsterCharacterBase>(Mesh->GetOwner()) : nullptr)
    {
        Monster->EndReplicatedDistanceAim(Montage);
    }
    // The existing archer montage starts at 1x. Restore Fire, including interruption cleanup.
    if (Anim && Montage && Anim->Montage_IsActive(Montage)) Anim->Montage_SetPlayRate(Montage,1.f);
}
