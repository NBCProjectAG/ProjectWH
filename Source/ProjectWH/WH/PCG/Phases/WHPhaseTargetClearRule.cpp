#include "WHPhaseTargetClearRule.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "TimerManager.h"
#include "WHRoomPhaseComponent.h"
#include "WH/AbilitySystem/Attribute/WHCharacterAttributeSet.h"
#include "WH/PCG/WHRoomComponent.h"

void UWHPhaseTargetClearRule::BeginRule_Implementation()
{
    bObservedTarget = false;
    ObservedTarget.Reset();
    UWHRoomComponent* Room = GetRoom();
    if (!Room || !Room->GetOwner() || !Room->GetOwner()->HasAuthority() || !GetWorld()) return;
    if (!Room->GetOwner()->FindComponentByClass<UWHRoomPhaseComponent>())
    {
        UE_LOG(LogTemp, Error, TEXT("[페이즈 클리어] %s: RoomPhase 컴포넌트가 필요합니다."), *GetNameSafe(Room->GetOwner()));
        return;
    }
    GetWorld()->GetTimerManager().SetTimer(CheckTimerHandle, this, &ThisClass::CheckTarget, 0.1f, true);
    CheckTarget();
}

void UWHPhaseTargetClearRule::EndRule_Implementation()
{
    if (GetWorld()) GetWorld()->GetTimerManager().ClearTimer(CheckTimerHandle);
}

void UWHPhaseTargetClearRule::CheckTarget()
{
    UWHRoomComponent* Room = GetRoom();
    if (!Room || !Room->GetOwner() || !Room->GetOwner()->HasAuthority()
        || Room->GetRoomState() != EWHRoomStateType::Active)
    {
        EndRule_Implementation();
        return;
    }
    const UWHRoomPhaseComponent* Phase = Room->GetOwner()->FindComponentByClass<UWHRoomPhaseComponent>();
    if (Phase && IsValid(Phase->GetHealthTarget()))
    {
        ObservedTarget = Phase->GetHealthTarget();
        bObservedTarget = true;
    }
    // 연결 누락, 생성 실패, 수동 페이즈 종료만으로는 성공 처리하지 않는다.
    if (!bObservedTarget) return;
    bool bDefeated = !ObservedTarget.IsValid();
    if (AActor* Target = ObservedTarget.Get())
    {
        UAbilitySystemComponent* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Target);
        if (ASC && ASC->HasAttributeSetForAttribute(UWHCharacterAttributeSet::GetHealthAttribute()))
        {
            const float Health = ASC->GetNumericAttribute(UWHCharacterAttributeSet::GetHealthAttribute());
            bDefeated = FMath::IsFinite(Health) && Health <= 0.f;
        }
    }
    if (bDefeated)
    {
        EndRule_Implementation();
        Room->ClearRoom();
    }
}
