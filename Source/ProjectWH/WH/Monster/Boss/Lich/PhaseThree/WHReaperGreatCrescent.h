#pragma once
#include "GameFramework/Actor.h"
#include "WHReaperGreatCrescent.generated.h"

UCLASS()
class AWHReaperGreatCrescent : public AActor
{
    GENERATED_BODY()
public:
    AWHReaperGreatCrescent();
    void Tick(float DeltaSeconds) override;
    static constexpr float VisualScale = 1.3f;
    static constexpr float Radius = 350.f * VisualScale;
    // Travel is measured from the leading edge. The render mesh extends 277.674 cm behind its pivot.
    static FVector ReleaseLeadingEdge(const FVector& Hub,const FVector& Forward)
    {
        constexpr float CenterToFront=(350.f+277.674f)*.5f*VisualScale;
        return Hub+Forward*(24.f+CenterToFront);
    }
    float Damage = 65.f;
    float TravelDistance = 20000.f;
    float TargetHeight = 0.f;
private:
    void BeginPlay() override;
    FVector LeadingPoint(float Distance) const;
    float Elapsed = 0.f;
    float Travelled = 0.f;
    UPROPERTY(Replicated) FVector LaunchPoint;
    UPROPERTY(Replicated) double LaunchTime = 0.;
    UPROPERTY(Replicated) float HeightChange = 0.f;
    UPROPERTY() TObjectPtr<class UStaticMeshComponent> Blade;
    TSet<TWeakObjectPtr<APawn>> HitPlayers;
};
