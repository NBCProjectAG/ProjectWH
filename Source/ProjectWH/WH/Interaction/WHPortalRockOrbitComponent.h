#pragma once

#include "Components/InstancedStaticMeshComponent.h"
#include "WHPortalRockOrbitComponent.generated.h"

/** Decorative stones around the local XY plane of a portal. */
UCLASS(ClassGroup = (WH), meta = (BlueprintSpawnableComponent))
class PROJECTWH_API UWHPortalRockOrbitComponent : public UInstancedStaticMeshComponent
{
	GENERATED_BODY()

public:
	UWHPortalRockOrbitComponent();

protected:
	virtual void OnRegister() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	UPROPERTY(EditAnywhere, Category = "Portal Orbit", meta = (ClampMin = "1"))
	FVector2D OrbitRadii = FVector2D(145.0, 115.0);

	UPROPERTY(EditAnywhere, Category = "Portal Orbit", meta = (ClampMin = "1", ClampMax = "32"))
	int32 RockCount = 12;

	UPROPERTY(EditAnywhere, Category = "Portal Orbit", meta = (ClampMin = "1", Units = "s"))
	float OrbitPeriod = 36.f;

	UPROPERTY(EditAnywhere, Category = "Portal Orbit", meta = (Units = "deg"))
	float OrbitPhaseDegrees = 0.f;

	UPROPERTY(EditAnywhere, Category = "Portal Orbit", meta = (ClampMin = "1", Units = "cm"))
	float RockDiameter = 22.f;

private:
	void UpdateRockTransforms();

	double ElapsedSeconds = 0.0;
	TArray<FTransform> RockTransforms;
};
