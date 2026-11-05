#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "WHMonsterEquipmentDissolveComponent.generated.h"

class ACharacter;
class UMaterialInstanceDynamic;

// 시체 제거 연출 동안에만 장비를 몸체 디졸브에 동기화한다.
UCLASS(ClassGroup=(Monster))
class PROJECTWH_API UWHMonsterEquipmentDissolveComponent : public UActorComponent
{

    GENERATED_BODY()

public:
    UWHMonsterEquipmentDissolveComponent();

    // 기존 루팅 완료 알림을 받는 각 화면에서 호출한다. 서버 전용 환경은 제외한다.
    UFUNCTION(BlueprintCallable, Category="Monster|Dissolve")
    static UWHMonsterEquipmentDissolveComponent* StartForMonster(ACharacter* Monster, float Duration);

    virtual void TickComponent(float DeltaTime, ELevelTick TickType,
        FActorComponentTickFunction* ThisTickFunction) override;

private:
    // 공유 머티리얼을 수정하지 않고 장비의 모든 슬롯에 개별 MID를 만든다.
    void InitializeEquipment(ACharacter* Monster);
    void SynchronizeAmount();

    UPROPERTY(Transient)
    TArray<TObjectPtr<UMaterialInstanceDynamic>> EquipmentMaterials;

    // 몸체 디졸브 이벤트가 없는 몬스터는 모든 슬롯을 이 컴포넌트에서 함께 진행한다.
    bool bDriveBodyDissolve = false;
    float Elapsed = 0.f;
    float DissolveDuration = 1.f;
};
