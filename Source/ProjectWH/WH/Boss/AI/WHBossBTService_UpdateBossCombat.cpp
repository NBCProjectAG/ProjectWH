#include "WHBossBTService_UpdateBossCombat.h"

#include "WH/Boss/WHBossBaseController.h"
#include "BehaviorTree/BehaviorTreeComponent.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "Components/CapsuleComponent.h"
#include "DrawDebugHelpers.h"
#include "GameFramework/Character.h"

UWHBossBTService_UpdateBossCombat::UWHBossBTService_UpdateBossCombat()
{
    NodeName = TEXT("Update Boss Combat");

    bNotifyTick = true;
    Interval = 0.15f;
    RandomDeviation = 0.02f;

    TargetActorKey.AddObjectFilter(
        this,
        GET_MEMBER_NAME_CHECKED(
            UWHBossBTService_UpdateBossCombat, TargetActorKey), AActor::StaticClass());

    bCanAttackKey.AddBoolFilter(
        this,
        GET_MEMBER_NAME_CHECKED(UWHBossBTService_UpdateBossCombat, bCanAttackKey));
}

void UWHBossBTService_UpdateBossCombat::TickNode(
    UBehaviorTreeComponent& OwnerComp,
    uint8* NodeMemory,
    float DeltaSeconds)
{
    Super::TickNode(OwnerComp, NodeMemory, DeltaSeconds);

    AWHBossBaseController* AIC = Cast<AWHBossBaseController>(OwnerComp.GetAIOwner());

    // BT의 타깃 선택과 공격 가능 판정은 서버에서 수행
    if (IsValid(AIC) == false
        || AIC->HasAuthority() == false)
    {
        return;
    }

    ACharacter* Boss = Cast<ACharacter>(AIC->GetPawn());
    UBlackboardComponent* BB = OwnerComp.GetBlackboardComponent();

    if (IsValid(Boss) == false
        || IsValid(BB) == false)
    {
        return;
    }

    // 죽었거나 영역을 벗어난 타깃이면 먼저 다시 선택
    AIC->RefreshTarget();

    AActor* Target = Cast<AActor>(BB->GetValueAsObject(TargetActorKey.SelectedKeyName));

    bool bCanAttack = false;
    
    if (IsValid(Target) == true)
    {
        const double Distance = FVector::Dist2D(
        Target->GetActorLocation(),
        Boss->GetActorLocation());

        bCanAttack = Distance <= AttackRange;
    }

    BB->SetValueAsBool(bCanAttackKey.SelectedKeyName, bCanAttack);

    if (bDrawAttackRange == true)
    {
        DrawDebugCircle(
            Boss->GetWorld(),
            Boss->GetActorLocation(),
            AttackRange,
            48,
            bCanAttack ? FColor::Green : FColor::Red,
            false,
            0.25f,
            0,
            2.f,
            FVector::ForwardVector,
            FVector::RightVector,
            false);
    }
}