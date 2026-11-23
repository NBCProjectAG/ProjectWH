#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WHCandleActor.generated.h"

class UMaterialInterface;
class UPointLightComponent;
class UStaticMesh;
class UStaticMeshComponent;

/** A placeable candle with a lit mesh, an unlit mesh, and editable lighting. */
UCLASS(Blueprintable)
class PROJECTWH_API AWHCandleActor : public AActor
{
	GENERATED_BODY()

public:
	AWHCandleActor();
	virtual void OnConstruction(const FTransform& Transform) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Candle")
	TObjectPtr<UStaticMeshComponent> CandleMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Candle")
	TObjectPtr<UPointLightComponent> CandleLight;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Candle")
	bool bLit = true;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Candle|Assets")
	TObjectPtr<UStaticMesh> LitMesh;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Candle|Assets")
	TObjectPtr<UStaticMesh> UnlitMesh;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Candle|Assets")
	TObjectPtr<UMaterialInterface> CandleMaterial;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Candle|Appearance")
	FLinearColor WaxColor = FLinearColor::White;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Candle|Appearance")
	FLinearColor EmissiveColor = FLinearColor(1.0f, 0.42f, 0.08f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Candle|Appearance", meta = (ClampMin = "0.0"))
	float EmissiveIntensity = 2.0f;
};
