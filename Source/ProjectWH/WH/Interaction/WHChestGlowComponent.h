#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "WHChestGlowComponent.generated.h"

class UMaterialInterface;
class UMaterialInstanceDynamic;
class UPointLightComponent;
class UStaticMesh;
class UStaticMeshComponent;

/**
 * 상자 발광 연출. 순수 로컬 연출이라 데디케이티드 서버에서는 아무것도 만들지 않는다.
 * - 평소 발광: 상자 메시에 테두리 빛 오버레이 + 약한 조명. 열리면 끈다.
 * - 개봉 빛줄기: 상자 입구에서 솟는 빛줄기 카드 + 순간 조명(AWHTreasureChest의 개봉 연출과 같은 모양).
 * 상자 액터가 열림 상태가 바뀔 때 SetIdleGlow / PlayOpenBurst를 호출한다.
 */
UCLASS(ClassGroup=(WH), meta=(BlueprintSpawnableComponent))
class PROJECTWH_API UWHChestGlowComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UWHChestGlowComponent();
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** 평소 발광을 켜거나 끈다. Lid는 없으면 nullptr. 메시가 바뀐 뒤 다시 불러도 된다. */
	void SetIdleGlow(UStaticMeshComponent* Body, UStaticMeshComponent* Lid, bool bOn);

	/** 개봉 빛줄기를 한 번 재생한다. 재생 중이면 무시. */
	void PlayOpenBurst(UStaticMeshComponent* Body);

	/** 상자 표면에 씌우는 발광 오버레이. 비우면 오버레이 없음. */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Chest Glow")
	TObjectPtr<UMaterialInterface> IdleGlowMaterial;

	/** 평소 발광 조명 세기(cd). 0이면 조명 없음. */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Chest Glow", meta = (ClampMin = "0.0", Units = "cd"))
	float IdleGlowLightIntensity = 12.f;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Chest Glow", meta = (ClampMin = "0.0"))
	float IdleGlowLightRadius = 220.f;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Chest Glow")
	TObjectPtr<UMaterialInterface> OpenGlowMaterial;

private:
	bool IsDedicatedServer() const;
	void ClearOpenBurst();

	UPROPERTY() TObjectPtr<UStaticMesh> OpenGlowPlane;
	UPROPERTY(Transient) TObjectPtr<UPointLightComponent> IdleGlowLight;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> OpenGlowInstance;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> OpenGlowCards;
	UPROPERTY(Transient) TObjectPtr<UPointLightComponent> OpenGlowLight;
	float OpenGlowAge = 0.f;
};
