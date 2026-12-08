#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WHLichCocoon.generated.h"

UCLASS(NotBlueprintable, Transient)
class AWHLichCocoon : public AActor
{
    GENERATED_BODY()
public:
    AWHLichCocoon();
    void Start(AActor& Boss, float Height, float InitialAge);
    virtual void Tick(float DeltaSeconds) override;
    static constexpr float RevealTime = 1.30f;
    static constexpr float Duration = 2.35f;
private:
    void UpdateFlames();
    UPROPERTY() TObjectPtr<class UInstancedStaticMeshComponent> Flames;
    float Age = 0.f;
    float BodyHeight = 265.f;
};

