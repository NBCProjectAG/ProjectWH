#pragma once
#include "GameFramework/Actor.h"
#include "WHReaperBladeWave.generated.h"

UCLASS()
class AWHReaperBladeWave : public AActor
{
    GENERATED_BODY()
public:
    AWHReaperBladeWave();
    void Tick(float DeltaSeconds) override;
    float Damage = 36.f;
private:
    UPROPERTY() TObjectPtr<class UBoxComponent> Hull;
    UPROPERTY() TObjectPtr<class UProceduralMeshComponent> Crescent;
    void BeginPlay() override;
};
