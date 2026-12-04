#pragma once

#include "GameFramework/Actor.h"
#include "WHReaperFurrow.generated.h"

// Local ground contact for one blade. Its dust and cut outlive the projectile.
UCLASS(Transient, NotBlueprintable)
class AWHReaperFurrow : public AActor
{
    GENERATED_BODY()
public:
    AWHReaperFurrow();
    void AddContact(FVector Point, FVector Normal, FVector Travel);
    void BreakStrip() { bConnected = false; }
    virtual void Tick(float Delta) override;
private:
    UPROPERTY() TObjectPtr<class UProceduralMeshComponent> Cut;
    UPROPERTY() TObjectPtr<class UInstancedStaticMeshComponent> Dust;
    UPROPERTY() TObjectPtr<class UMaterialInstanceDynamic> Ink;
    struct FGrain { FVector Point, Velocity; float Born, Size; };
    TArray<FGrain> Grains;
    TArray<FVector> Vertices;
    TArray<int32> Faces;
    TArray<FLinearColor> Colors;
    FVector LastContact = FVector::ZeroVector;
    bool bConnected = false;
    float LastTime = 0.f;
    void AppendRow(FVector Point, FVector Normal, FVector Travel);
};
