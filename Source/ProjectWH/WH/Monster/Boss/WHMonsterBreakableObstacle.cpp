#include "WHMonsterBreakableObstacle.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Engine/OverlapResult.h"
#include "GameFramework/Pawn.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"
#include "WH/PCG/Environment/Breakables/WHBreakableComponent.h"

AWHMonsterBreakableObstacle::AWHMonsterBreakableObstacle()
{
    bReplicates = true;
    PrimaryActorTick.bCanEverTick = false;
    ObstacleBounds = CreateDefaultSubobject<UBoxComponent>(TEXT("ObstacleBounds"));
    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
    ObstacleBounds->SetupAttachment(RootComponent);
    ObstacleBounds->SetCollisionProfileName(TEXT("BlockAll"));
    ObstacleMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ObstacleMesh"));
    ObstacleMesh->SetupAttachment(ObstacleBounds);
    ObstacleMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    ObstacleMesh->SetCanEverAffectNavigation(false);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
    if (Cube.Succeeded()) ObstacleMesh->SetStaticMesh(Cube.Object);
    Breakable = CreateDefaultSubobject<UWHBreakableComponent>(TEXT("Breakable"));
}

void AWHMonsterBreakableObstacle::RefreshGeometry()
{
    const FVector E = HalfExtent.GetAbs().ComponentMax(FVector(5.f));
    // 바닥 중앙을 원점으로 유지해서 다른 크기의 장애물도 바닥에 바로 배치
    ObstacleBounds->SetBoxExtent(E);
    ObstacleBounds->SetRelativeLocation(FVector(0.f,0.f,E.Z));
    if (UStaticMesh* Mesh = ObstacleMesh->GetStaticMesh())
    {
        const FBoxSphereBounds Bounds = Mesh->GetBounds();
        const FVector Scale = E / Bounds.BoxExtent.ComponentMax(FVector(1.f));
        ObstacleMesh->SetRelativeScale3D(Scale);
        ObstacleMesh->SetRelativeLocation(-Bounds.Origin * Scale);
    }

}

void AWHMonsterBreakableObstacle::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    RefreshGeometry();
    ApplyBrokenState();
}
void AWHMonsterBreakableObstacle::BeginPlay()
{
    Super::BeginPlay();
    RefreshGeometry();
    ApplyBrokenState();
}
void AWHMonsterBreakableObstacle::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AWHMonsterBreakableObstacle,bBroken);
}
void AWHMonsterBreakableObstacle::ApplyBrokenState()
{
    ObstacleMesh->SetVisibility(!bBroken,true);
    ObstacleBounds->SetCollisionEnabled(bBroken ? ECollisionEnabled::NoCollision : ECollisionEnabled::QueryAndPhysics);
    ObstacleBounds->SetCanEverAffectNavigation(!bBroken);
}
bool AWHMonsterBreakableObstacle::NotifyAttackHit(AActor* Attacker,const FVector& HitLocation,const FVector& AttackDirection)
{
    FWHBreakRequestStruct Request;
    Request.Source = UWHBreakableComponent::GetAttackSource(Attacker);
    Request.InstigatorActor = Attacker;
    Request.HitLocation = HitLocation;
    Request.Direction = AttackDirection;
    return TryBreakByRequest(Request);
}
bool AWHMonsterBreakableObstacle::TryBreakByRequest(const FWHBreakRequestStruct& Request)
{
    if (!HasAuthority() || bBroken || !Breakable->CanAcceptBreakRequest(Request)) return false;
    if (UWHBreakableComponent::IsAttackSource(Request.Source) && AllowedBreakerClass
        && !Request.InstigatorActor->IsA(AllowedBreakerClass)) return false;
    bBroken = true;
    ApplyBrokenState();
    ForceNetUpdate();
    MulticastBreakVisual(Request.HitLocation,Request.Direction);
    return true;
}
void AWHMonsterBreakableObstacle::MulticastBreakVisual_Implementation(FVector HitLocation,FVector Direction)
{
    if (GetNetMode()!=NM_DedicatedServer) ReceiveObstacleBroken(HitLocation,Direction);
}
bool AWHMonsterBreakableObstacle::ResetObstacle()
{
    if (!HasAuthority() || !bBroken) return false;
    // 캐릭터가 지나가는 중이면 복구하지 않음
    TArray<FOverlapResult> Hits;
    FCollisionObjectQueryParams Objects(ECC_Pawn);
    FCollisionQueryParams Params(SCENE_QUERY_STAT(ResetObstacle),false,this);
    GetWorld()->OverlapMultiByObjectType(Hits,ObstacleBounds->GetComponentLocation(),GetActorQuat(),Objects,
        FCollisionShape::MakeBox(ObstacleBounds->GetScaledBoxExtent()),Params);
    for (const FOverlapResult& Hit : Hits) if (Cast<APawn>(Hit.GetActor())) return false;
    bBroken = false;
    ApplyBrokenState();
    ForceNetUpdate();
    return true;
}

