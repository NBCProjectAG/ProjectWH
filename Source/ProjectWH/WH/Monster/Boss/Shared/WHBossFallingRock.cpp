#include "WHBossFallingRock.h"
#include "WH/Monster/Audio/WHMonsterAudioComponent.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GeometryCollection/GeometryCollectionComponent.h"
#include "GeometryCollection/GeometryCollectionActor.h"
#include "GeometryCollection/GeometryCollectionObject.h"
#include "GeometryCollection/GeometryCollectionSimulationTypes.h"
#include "TimerManager.h"
#include "WH/PCG/Environment/Breakables/WHBreakableComponent.h"
#include "WH/Monster/Boss/Champion/WHChampionCombatComponent.h"

AWHBossFallingRock::AWHBossFallingRock()
{
    MonsterAudio=CreateDefaultSubobject<UWHMonsterAudioComponent>(TEXT("MonsterAudio"));
    // 보스방의 새 낙석만 일회성으로 사용한다. 기존 방의 재생성 낙석에는 영향이 없다.
    bReusableTerrain=false;
    BreakDebrisGroups.Empty();
    BreakDebrisLifetime=3.f;
}

void AWHBossFallingRock::BeginPlay()
{
    Super::BeginPlay();
    // 복제한 BP에 남아 있는 기존 가짜 파편 설정이 Chaos와 겹치지 않게 한다.
    BreakDebrisGroups.Empty();
}

void AWHBossFallingRock::StartBehavior()
{
    if (bBossBroken) return;
    bHasPreviousCenter=false;
    Super::StartBehavior();
}

bool AWHBossFallingRock::IsBossActor(AActor* Actor) const
{
    return IsValid(Actor) && ((AllowedBreakerClass && Actor->IsA(AllowedBreakerClass))
        || Actor->FindComponentByClass<UWHChampionCombatComponent>()
        || UWHBreakableComponent::GetAttackSource(Actor)==EWHBreakSourceType::BossAttack);
}

void AWHBossFallingRock::Tick(float DeltaSeconds)
{
    if (bBossBroken) return;
    if (HasAuthority() && GetRockState()==EWHRockfallStateType::Falling)
    {
        // 렌더링하지 않는 전용 서버도 같은 위치를 계산한다. 착지 피해보다 보스 접촉을 먼저 검사한다.
        UpdateRockVisual();
        const FBoxSphereBounds Bounds=RockMesh->CalcBounds(RockMesh->GetComponentTransform());
        const FVector Center=Bounds.Origin;
        const FVector From=bHasPreviousCenter ? PreviousCenter : Center;
        TArray<FHitResult> Hits;
        GetWorld()->SweepMultiByObjectType(Hits,From,Center,FQuat::Identity,
            FCollisionObjectQueryParams(ECC_Pawn),FCollisionShape::MakeBox(Bounds.BoxExtent.ComponentMax(FVector(1.f))),
            FCollisionQueryParams(SCENE_QUERY_STAT(BossFallingRock),false,this));
        for (const FHitResult& Hit:Hits)
        {
            if (IsBossActor(Hit.GetActor())) { BreakForBoss(FVector::UpVector); return; }
        }
        // 새 낙석의 이전 위치부터 현재 위치까지 검사한다. 프레임 사이로 지나쳐도 놓치지 않는다.
        // 같은 방에 먼저 착지한 바위만 부수며, 경고 중에는 기존 바위를 그대로 둔다.
        for (TActorIterator<AWHBossFallingRock> It(GetWorld()); It; ++It)
        {
            AWHBossFallingRock* Existing=*It;
            if (Existing==this || Existing->bBossBroken || Existing->GetOwner()!=GetOwner()) continue;
            if (Existing->GetRockState()!=EWHRockfallStateType::Solid
                && Existing->GetRockState()!=EWHRockfallStateType::Landed) continue;
            const FBox OldBox=Existing->RockMesh->CalcBounds(Existing->RockMesh->GetComponentTransform()).GetBox();
            // 메시 외곽 상자를 새 낙석 반크기만큼 넓힌 뒤 중심 이동선과의 접촉을 구한다.
            const FBox ContactBox=OldBox.ExpandBy(Bounds.BoxExtent);
            if (ContactBox.IsInsideOrOn(From) || ContactBox.IsInsideOrOn(Center)
                || FMath::LineBoxIntersection(ContactBox,From,Center,Center-From))
            {
                Existing->BreakForBoss(FVector::DownVector);
            }
        }
        PreviousCenter=Center;bHasPreviousCenter=true;
    }
    const auto PreviousState=GetRockState();
    Super::Tick(DeltaSeconds);
    // 바닥 착지로 상태가 바뀐 순간에만 한 번. 기존 바위 접촉 파쇄와 구분한다.
    if (HasAuthority() && PreviousState==EWHRockfallStateType::Falling
        && (GetRockState()==EWHRockfallStateType::Landed || GetRockState()==EWHRockfallStateType::Solid || GetRockState()==EWHRockfallStateType::Broken))
        UWHMonsterAudioComponent::Emit(this,TEXT("RockLanding"),GetActorLocation());
    if (HasAuthority() && GetRockState()==EWHRockfallStateType::Broken)
        BreakForBoss(FVector::UpVector);
}

bool AWHBossFallingRock::NotifyAttackHit(AActor* Attacker,const FVector& HitLocation,const FVector& AttackDirection)
{
    if (!HasAuthority() || !IsBossActor(Attacker)) return false;
    const auto State=GetRockState();
    if (State!=EWHRockfallStateType::Falling && State!=EWHRockfallStateType::Landed && State!=EWHRockfallStateType::Solid) return false;
    return BreakForBoss(AttackDirection);
}

void AWHBossFallingRock::BreakInWave(AActor* Boss,const FVector& Center,float InnerRadius,float OuterRadius)
{
    if (!IsValid(Boss) || !Boss->HasAuthority() || !Boss->GetWorld()) return;
    for (TActorIterator<AWHBossFallingRock> It(Boss->GetWorld());It;++It)
    {
        auto* Rock=*It;
        if (Rock->GetRockState()!=EWHRockfallStateType::Solid && Rock->GetRockState()!=EWHRockfallStateType::Landed) continue;
        const FVector P=Rock->GetActorLocation();
        const float R=Rock->GetRockHalfExtent().Size2D();
        const float D=FVector::Dist2D(Center,P);
        if (FMath::Abs(P.Z-Center.Z)>100.f || D-R>OuterRadius || D+R<InnerRadius) continue;
        Rock->NotifyAttackHit(Boss,P,(P-Center).GetSafeNormal());
    }
}

void AWHBossFallingRock::HideIntactRock()
{
    RockMesh->SetVisibility(false,true);
    WarningMesh->SetVisibility(false,true);
    GroundMarkMesh->SetVisibility(false,true);
    TerrainBounds->SetCanEverAffectNavigation(false);
    SetActorEnableCollision(false);
    SetActorTickEnabled(false);
}

bool AWHBossFallingRock::BreakForBoss(const FVector& Direction)
{
    if (!HasAuthority() || bBossBroken) return false;
    bBossBroken=true;
    UpdateRockVisual();
    UGeometryCollection* Collection=FracturedMeshes.FindRef(RockMesh->GetStaticMesh());
    const FTransform VisualTransform=RockMesh->GetComponentTransform();
    // 낙하 중 깨지면 남은 착지 피해와 지형 생성 예약도 함께 취소한다.
    StopTrap();
    GetWorldTimerManager().ClearAllTimersForObject(this);
    SetNetDormancy(DORM_Awake);
    HideIntactRock();
    MulticastFracture(Collection,VisualTransform,Direction.GetSafeNormal());
    // 파편은 별도 연출 액터에서 살아 있으므로 원래 낙석은 즉시 제거한다.
    Destroy();
    return true;
}

void AWHBossFallingRock::MulticastFracture_Implementation(UGeometryCollection* Collection,FTransform Transform,FVector Direction)
{
    HideIntactRock();
    if (!Collection || GetNetMode()==NM_DedicatedServer) return;
    FActorSpawnParameters Params;
    Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    // 파편용 기본 컴포넌트가 만들어진 뒤 물리를 시작하도록 Chaos 전용 액터를 사용한다.
    Params.bDeferConstruction=true;
    AGeometryCollectionActor* Debris=GetWorld()->SpawnActor<AGeometryCollectionActor>(AGeometryCollectionActor::StaticClass(),Transform,Params);
    if (!Debris) return;
    UGeometryCollectionComponent* Pieces=Debris->GetGeometryCollectionComponent();
    Pieces->SetRestCollection(Collection,true);
    // 이미 파괴된 뒤의 연출이므로 조각을 다시 한 덩어리로 묶지 않는다.
    Pieces->EnableClustering=false;
    Pieces->SetCollisionObjectType(ECC_PhysicsBody);
    Pieces->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
    Pieces->SetCollisionResponseToAllChannels(ECR_Ignore);
    Pieces->SetCollisionResponseToChannel(ECC_WorldStatic,ECR_Block);
    Pieces->SetCanEverAffectNavigation(false);
    Pieces->SetEnableDamageFromCollision(false);
    Pieces->InitialVelocityType=EInitialVelocityTypeEnum::Chaos_Initial_Velocity_User_Defined;
    Pieces->InitialLinearVelocity=(Direction+FVector::UpVector*.8f)*DebrisImpulse;
    Pieces->InitialAngularVelocity=FVector(1.5,2.,1.);
    Debris->FinishSpawning(Transform);
    Debris->SetReplicates(false);
    Pieces->SetSimulatePhysics(true);
    // SetRestCollection에서 물리가 먼저 만들어질 수 있다. 모든 파편 설정을 넣은 뒤 다시 초기화해야
    // 클러스터 해제와 초기 속도가 실제 물리 프록시에 반영된다.
    Pieces->ResetState();
    UE_LOG(LogTemp,Log,TEXT("[BossRockChaos] %s physics=%d proxy=%d clustering=%d"),
        *GetNameSafe(Collection),Pieces->IsSimulatingPhysics(),Pieces->GetPhysicsProxy()!=nullptr,Pieces->EnableClustering);
    Debris->SetLifeSpan(FMath::Max(.2f,DebrisLifetime));
}

#if WITH_EDITOR
#include "GeometryCollection/GeometryCollectionEngineConversion.h"
#include "GeometryCollection/GeometryCollection.h"
#include "GeometryCollection/GeometryCollectionConvexUtility.h"
#include "FractureEngineFracturing.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Misc/PackageName.h"
#endif

UGeometryCollection* AWHBossFallingRock::CreateFracturedMesh(UStaticMesh* Mesh,const FString& AssetPath,int32 Pieces,int32 Seed)
{
#if WITH_EDITOR
    if (!Mesh || !FPackageName::IsValidLongPackageName(AssetPath)) return nullptr;
    const FString Name=FPackageName::GetLongPackageAssetName(AssetPath);
    if (UGeometryCollection* Existing=LoadObject<UGeometryCollection>(nullptr,*(AssetPath+TEXT(".")+Name)))
    {
        // 이미 만든 에셋도 빠진 조각별 충돌 형상을 채운다. 메시와 재질은 그대로 유지한다.
        FGeometryCollectionConvexUtility::GetValidConvexHullData(Existing->GetGeometryCollection().Get());
        Existing->InvalidateCollection();
        Existing->CreateSimulationData();
        Existing->MarkPackageDirty();
        return Existing;
    }
    UPackage* Package=CreatePackage(*AssetPath);
    auto* Result=NewObject<UGeometryCollection>(Package,*Name,RF_Public|RF_Standalone);
    TArray<UMaterialInterface*> Materials;
    for (const FStaticMaterial& Material:Mesh->GetStaticMaterials()) Materials.Add(Material.MaterialInterface);
    if (!FGeometryCollectionEngineConversion::AppendStaticMesh(Mesh,Materials,FTransform::Identity,Result)) return nullptr;
    auto Collection=Result->GetGeometryCollection();
    FDataflowTransformSelection Selection;Selection.Initialize(Collection->NumElements(FGeometryCollection::TransformGroup),true);
    FUniformFractureSettings Settings{};
    Settings.Transform=FTransform::Identity;Settings.MinVoronoiSites=Settings.MaxVoronoiSites=FMath::Clamp(Pieces,6,24);
    Settings.InternalMaterialID=0;Settings.RandomSeed=Seed;Settings.ChanceToFracture=1.f;
    Settings.GroupFracture=true;Settings.SplitIslands=true;Settings.CollisionSampleSpacing=20.f;
    FFractureEngineFracturing::UniformFracture(*Collection,Selection,Settings);
    // 파쇄만 하면 조각의 겉모양만 생긴다. 각 조각에 볼록 충돌체를 만들어야 Chaos가 낙하와 충돌을 계산한다.
    FGeometryCollectionConvexUtility::GetValidConvexHullData(Collection.Get());
    // 파쇄로 달라진 본 계층을 저장 전에 갱신한다.
    Result->InvalidateCollection();
    Result->EnableClustering=false;
    Result->CreateSimulationData();
    Result->MarkPackageDirty();FAssetRegistryModule::AssetCreated(Result);
    return Result;
#else
    return nullptr;
#endif
}
