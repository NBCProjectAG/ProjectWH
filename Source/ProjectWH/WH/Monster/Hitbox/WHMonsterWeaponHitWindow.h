#pragma once
#include "CoreMinimal.h"
#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "WHMonsterWeaponHitWindow.generated.h"

// 몽타주의 실제 타격 구간에 배치하는 공용 노티파이
// 연격은 각 타격마다 하나씩 배치. 준비/회수 동작에는 넣지 않음
// 공격 시작 시 히트박스 BeginAttack, 종료/취소 시 EndAttack을 호출해야 작동
UCLASS(meta=(DisplayName="Monster Weapon Hit Window"))
class PROJECTWH_API UWHMonsterWeaponHitWindow : public UAnimNotifyState
{
    GENERATED_BODY()
public:
    // 활성화할 히트박스의 HitboxId. None이면 공격 세션이 열린 모든 상자에 적용
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Monster|Hitbox")
    FName HitboxId = TEXT("Weapon");

    virtual void NotifyBegin(USkeletalMeshComponent* Mesh, UAnimSequenceBase* Animation, float Duration, const FAnimNotifyEventReference& EventReference) override;
    virtual void NotifyEnd(USkeletalMeshComponent* Mesh, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference) override;
};
