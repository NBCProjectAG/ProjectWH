#pragma once
#include "Components/ActorComponent.h"
#include "WHLichVesselSites.generated.h"

UCLASS(ClassGroup=(Monster), meta=(BlueprintSpawnableComponent))
class PROJECTWH_API UWHLichVesselSites : public UActorComponent
{
    GENERATED_BODY()
public:
    UWHLichVesselSites();
    UPROPERTY(EditAnywhere, Category="Life vessels") TObjectPtr<UStaticMesh> SiteMesh;
    UPROPERTY(EditAnywhere, Category="Life vessels") TObjectPtr<class UGeometryCollection> Fracture;
    void GetSites(TArray<UStaticMeshComponent*>& Sites) const;
    void BreakSite(int32 Index);
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
private:
    UPROPERTY(ReplicatedUsing=OnRep_Broken) uint8 Broken = 0;
    UFUNCTION() void OnRep_Broken(uint8 Previous);
};
