#include "WHBTTask_ArcherShot.h"
#include "WHArcherArcComponent.h"
#include "AIController.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "BehaviorTree/BehaviorTree.h"
#include "BehaviorTree/BehaviorTreeComponent.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "UObject/UnrealType.h"
#include "UObject/UObjectHash.h"
#include "Serialization/ArchiveReplaceObjectRef.h"
#include "WH/Monster/WHMonsterCharacterBase.h"

UWHBTTask_ArcherShot::UWHBTTask_ArcherShot()
{
    NodeName=TEXT("Archer Direct / Arc Shot");bCreateNodeInstance=true;bNotifyTick=true;
}
EBTNodeResult::Type UWHBTTask_ArcherShot::ExecuteTask(UBehaviorTreeComponent& OwnerComp,uint8*)
{
    auto* AI=OwnerComp.GetAIOwner();auto* M=AI ? Cast<AWHMonsterCharacterBase>(AI->GetPawn()) : nullptr;
    auto* BB=OwnerComp.GetBlackboardComponent();auto* Target=BB ? Cast<AActor>(BB->GetValueAsObject(TEXT("TargetActor"))) : nullptr;
    if (!M || !M->HasAuthority() || M->IsDead() || !IsValid(Target)) return EBTNodeResult::Failed;
    auto* Arc=M->FindComponentByClass<UWHArcherArcComponent>();auto* Anim=M->GetMesh()->GetAnimInstance();
    if (!Arc || !Anim) return EBTNodeResult::Failed;
    bWaitingForArc=false;PlayingMontage.Reset();PathCheckElapsed=0.f;BlockedElapsed=0.f;
    const int32 Choice=Arc->ChooseShot(Target);
    if (Choice==0)
    {
        if (!Arc->CanKeepOccludedTarget(Target) || !Arc->HasArcPath(Target)) return EBTNodeResult::Failed;
        Monster=M;Elapsed=0.f;bUsingArc=true;bWaitingForArc=true;
        AI->StopMovement();M->GetCharacterMovement()->StopMovementImmediately();
        return EBTNodeResult::InProgress;
    }
    Monster=M;Elapsed=0.f;bUsingArc=Choice==2;AI->StopMovement();M->GetCharacterMovement()->StopMovementImmediately();
    if (bUsingArc)
    {
        if (!Arc->BeginArc(Target)) return EBTNodeResult::Failed;
    }
    else
    {
        // 기존 직사의 조준·착탄 편차·발사·복제 이벤트는 그대로 실행.
        if (auto* P=FindFProperty<FObjectProperty>(M->GetClass(),TEXT("AttackTarget"))) P->SetObjectPropertyValue_InContainer(M,Target);
        UFunction* Fire=M->FindFunction(TEXT("TestArcherAttack"));if (!Fire) return EBTNodeResult::Failed;
        M->ProcessEvent(Fire,nullptr);
    }
    PlayingMontage=Anim->GetCurrentActiveMontage();
    return PlayingMontage.IsValid() ? EBTNodeResult::InProgress : EBTNodeResult::Failed;
}
void UWHBTTask_ArcherShot::TickTask(UBehaviorTreeComponent& OwnerComp,uint8*,float DeltaSeconds)
{
    Elapsed+=DeltaSeconds;auto* M=Monster.Get();auto* A=M ? M->GetMesh()->GetAnimInstance() : nullptr;
    if (!M || M->IsDead() || !A || Elapsed>30.f)
    {
        AbortTask(OwnerComp,nullptr);FinishLatentTask(OwnerComp,EBTNodeResult::Failed);return;
    }
    if (bWaitingForArc)
    {
        auto* BB=OwnerComp.GetBlackboardComponent();
        auto* Target=BB ? Cast<AActor>(BB->GetValueAsObject(TEXT("TargetActor"))) : nullptr;
        auto* Arc=M->FindComponentByClass<UWHArcherArcComponent>();
        if (!Arc || !IsValid(Target) || !Arc->HasArcPath(Target))
        {
            bWaitingForArc=false;FinishLatentTask(OwnerComp,EBTNodeResult::Failed);return;
        }
        if (Arc->ChooseShot(Target)!=0)
        {
            const auto Result=ExecuteTask(OwnerComp,nullptr);
            if (Result!=EBTNodeResult::InProgress) FinishLatentTask(OwnerComp,Result);
        }
        return;
    }
    // 발사 알림 이후에는 전환하지 않는다. 기존 직사의 bIsAiming이 켜진 준비 구간에서만 검사.
    if (!bUsingArc && A->Montage_IsActive(PlayingMontage.Get()))
    {
        auto* Aim=FindFProperty<FBoolProperty>(M->GetClass(),TEXT("bIsAiming"));
        if (Aim && Aim->GetPropertyValue_InContainer(M))
        {
            PathCheckElapsed+=DeltaSeconds;
            if (PathCheckElapsed>=.1f)
            {
                const float CheckTime=PathCheckElapsed;PathCheckElapsed=0.f;
                auto* Arc=M->FindComponentByClass<UWHArcherArcComponent>();
                auto* BB=OwnerComp.GetBlackboardComponent();
                auto* Target=BB ? Cast<AActor>(BB->GetValueAsObject(TEXT("TargetActor"))) : nullptr;
                const int32 Choice=Arc ? Arc->ChooseShot(Target) : 0;
                BlockedElapsed=Choice==1 ? 0.f : BlockedElapsed+CheckTime;
                if (Arc && BlockedElapsed>=FMath::Max(.05f,Arc->ShotSwitchDelay))
                {
                    if (Choice==2 && Arc->SwitchDirectToArc(Target,PlayingMontage.Get()))
                    { bUsingArc=true;PlayingMontage=Arc->ArcMontage;BlockedElapsed=0.f; }
                    else
                    {
                        Arc->StopDirectAim(PlayingMontage.Get());
                        if (IsValid(Target) && Arc->CanKeepOccludedTarget(Target) && Arc->HasArcPath(Target))
                        { bWaitingForArc=true;bUsingArc=true;PlayingMontage.Reset(); }
                        else { FinishLatentTask(OwnerComp,EBTNodeResult::Failed); }
                    }
                    return;
                }
            }
        }
    }
    if (!A->Montage_IsActive(PlayingMontage.Get()))
    {
        auto* Arc=M->FindComponentByClass<UWHArcherArcComponent>();
        const bool Success=!bUsingArc || (Arc && Arc->DidReleaseArrow());
        if (Arc && bUsingArc) Arc->CancelArc();
        FinishLatentTask(OwnerComp,Success ? EBTNodeResult::Succeeded : EBTNodeResult::Failed);
    }
}
EBTNodeResult::Type UWHBTTask_ArcherShot::AbortTask(UBehaviorTreeComponent&,uint8*)
{
    if (auto* M=Monster.Get())
    {
        if (auto* Arc=M->FindComponentByClass<UWHArcherArcComponent>();Arc && bUsingArc) Arc->CancelArc();
        if (PlayingMontage.IsValid())
        {
            M->EndReplicatedDistanceAim(PlayingMontage.Get());
            if (auto* A=M->GetMesh()->GetAnimInstance()) A->Montage_Stop(.15f,PlayingMontage.Get());
        }
        if (auto* P=FindFProperty<FBoolProperty>(M->GetClass(),TEXT("bIsAiming"))) P->SetPropertyValue_InContainer(M,false);
    }
    bWaitingForArc=false;Monster.Reset();PlayingMontage.Reset();return EBTNodeResult::Aborted;
}
bool UWHBTTask_ArcherShot::InstallInTree(UBehaviorTree* Tree)
{
#if WITH_EDITOR
    if (!Tree) return false;
    TArray<UObject*> Objects;GetObjectsWithOuter(Tree,Objects,true);
    TMap<UObject*,UObject*> Replacements;
    const bool bInstalled=Objects.ContainsByPredicate([](const UObject* O){return O->IsA<UWHBTTask_ArcherShot>();});
    for (UObject* O:Objects)
        if (!bInstalled && O->GetClass()->GetName()==TEXT("BTT_ArcherRangedAttack_C"))
        {
            auto* Task=NewObject<UWHBTTask_ArcherShot>(Tree,NAME_None,RF_Transactional);
            Replacements.Add(O,Task);
        }
    Tree->Modify();
    FArchiveReplaceObjectRef<UObject> Replace(Tree,Replacements);
    // 그래프의 클래스 표시도 갱신. 다음에 트리를 열거나 복제할 때 예전 BP 태스크로 되돌아가지 않게 한다.
    for (UObject* O:Objects)
        if (auto* Instance=FindFProperty<FObjectProperty>(O->GetClass(),TEXT("NodeInstance")))
            if (const auto* Task=Cast<UWHBTTask_ArcherShot>(Instance->GetObjectPropertyValue_InContainer(O)))
                if (auto* Data=FindFProperty<FStructProperty>(O->GetClass(),TEXT("ClassData")))
                    Data->ImportText_Direct(TEXT("(AssetName=\"\",GeneratedClassPackage=\"\",ClassName=\"WHBTTask_ArcherShot\")"),Data->ContainerPtrToValuePtr<void>(O),O,PPF_None);
    Tree->MarkPackageDirty();return !Replacements.IsEmpty() || Objects.ContainsByPredicate([](const UObject* O){return O->IsA<UWHBTTask_ArcherShot>();});
#else
    return false;
#endif
}
