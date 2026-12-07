#include "WHLichVesselSites.h"
#include "Components/StaticMeshComponent.h"
#include "GeometryCollection/GeometryCollectionActor.h"
#include "GeometryCollection/GeometryCollectionComponent.h"
#include "GeometryCollection/GeometryCollectionObject.h"
#include "Net/UnrealNetwork.h"

UWHLichVesselSites::UWHLichVesselSites()
{
    SetIsReplicatedByDefault(true);
}

void UWHLichVesselSites::GetSites(TArray<UStaticMeshComponent*>& Sites) const
{
    GetOwner()->GetComponents(Sites);
    Sites.RemoveAll([this](const auto* Mesh){ return !SiteMesh || Mesh->GetStaticMesh() != SiteMesh; });
    Sites.Sort([](const UStaticMeshComponent& A, const UStaticMeshComponent& B){ return A.GetFName().LexicalLess(B.GetFName()); });
}

void UWHLichVesselSites::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(UWHLichVesselSites, Broken);
}

void UWHLichVesselSites::BreakSite(int32 Index)
{
    if (!GetOwner()->HasAuthority() || Index < 0 || Index >= 4 || (Broken & (1 << Index))) return;
    const uint8 Previous = Broken;
    Broken |= 1 << Index;
    OnRep_Broken(Previous);
    GetOwner()->ForceNetUpdate();
}

void UWHLichVesselSites::OnRep_Broken(uint8 Previous)
{
    TArray<UStaticMeshComponent*> Sites;
    GetSites(Sites);
    for (int32 I = 0; I < FMath::Min(4, Sites.Num()); ++I)
    {
        if (!((Broken ^ Previous) & Broken & (1 << I))) continue;
        auto* Mesh = Sites[I];
        const FTransform Pose = Mesh->GetComponentTransform();
        Mesh->SetVisibility(false);
        Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        if (!Fracture || GetNetMode() == NM_DedicatedServer) continue;
        auto* Actor = GetWorld()->SpawnActorDeferred<AGeometryCollectionActor>(AGeometryCollectionActor::StaticClass(), Pose,
            nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
        if (!Actor) continue;
        Actor->SetReplicates(false);
        auto* Parts = Actor->GetGeometryCollectionComponent();
        Parts->SetRestCollection(Fracture, true);
        Parts->EnableClustering = false;
        Parts->SetCollisionEnabled(ECollisionEnabled::PhysicsOnly);
        Parts->SetCollisionResponseToAllChannels(ECR_Ignore);
        Parts->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
        Parts->SetCanEverAffectNavigation(false);
        Actor->FinishSpawning(Pose);
        Parts->SetSimulatePhysics(true);
        Parts->ResetState();
        Parts->AddRadialImpulse(Mesh->Bounds.Origin - FVector::UpVector * 40., Mesh->Bounds.SphereRadius + 150., 240., RIF_Constant, true);
        Actor->SetLifeSpan(2.2f);
    }
}
