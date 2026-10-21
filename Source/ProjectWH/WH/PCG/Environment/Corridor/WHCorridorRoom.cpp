#include "WHCorridorRoom.h"

#include "Components/ArrowComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"
#include "WH/PCG/WHRoomComponent.h"
#include "WH/PCG/WHRoomSpotComponent.h"

AWHCorridorRoom::AWHCorridorRoom()
{
    PrimaryActorTick.bCanEverTick = false;
    RoomDimensions.Depth = 4500.f;
    RoomDimensions.Width = 4500.f;
    RoomDimensions.Height = 2000.f;
    bSpawnMonstersDuringGeneration = false;
    SetReplicateMovement(true);
    RoomGameplay = CreateDefaultSubobject<UWHRoomComponent>(TEXT("RoomGameplay"));
    CorridorFloor = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CorridorFloor"));
    CorridorFloor->SetupAttachment(MeshAnchor);
    CorridorFloor->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    CorridorCeiling = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CorridorCeiling"));
    CorridorCeiling->SetupAttachment(MeshAnchor);
    CorridorCeiling->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    CorridorCeiling->SetCanEverAffectNavigation(false);

    WallCollision = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("WallCollision"));
    JointCollision = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("JointCollision"));
    WallCoreVisuals = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("WallCoreVisuals"));
    JointCoreVisuals = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("JointCoreVisuals"));
    RockVisuals = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("RockVisuals"));
    for (UInstancedStaticMeshComponent* Component : {WallCollision.Get(), JointCollision.Get(), WallCoreVisuals.Get(), JointCoreVisuals.Get(), RockVisuals.Get()})
    {
        Component->SetupAttachment(MeshAnchor);
        Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Component->SetGenerateOverlapEvents(false);
        Component->SetCanEverAffectNavigation(false);
    }
    for (UInstancedStaticMeshComponent* Component : {WallCollision.Get(), JointCollision.Get()})
    {
        Component->SetVisibility(false);
        Component->SetHiddenInGame(true);
    }
    for (int32 Index = 0; Index < 4; ++Index)
    {
        UWHRoomSpotComponent* Spot = CreateDefaultSubobject<UWHRoomSpotComponent>(FName(*FString::Printf(TEXT("CorridorPlayerSpot%d"), Index)));
        Spot->SetupAttachment(MeshAnchor);
        Spot->SpotType = EWHRoomSpotType::PlayerSpot;
        PlayerSpots.Add(Spot);
        UPointLightComponent* Fill = CreateDefaultSubobject<UPointLightComponent>(FName(*FString::Printf(TEXT("CorridorFillLight%d"), Index)));
        Fill->SetupAttachment(MeshAnchor);
        Fill->SetMobility(EComponentMobility::Movable);
        Fill->SetCastShadows(false);
        Fill->SetIntensityUnits(ELightUnits::Candelas);
        Fill->SetLightColor(FLinearColor(1.f, 0.87f, 0.72f));
        FillLights.Add(Fill);
        UPointLightComponent* Detail = CreateDefaultSubobject<UPointLightComponent>(FName(*FString::Printf(TEXT("CorridorDetailLight%d"), Index)));
        Detail->SetupAttachment(MeshAnchor);
        Detail->SetMobility(EComponentMobility::Movable);
        Detail->SetCastShadows(true);
        Detail->SetIntensityUnits(ELightUnits::Candelas);
        Detail->SetLightColor(FLinearColor(1.f, 0.76f, 0.48f));
        DetailLights.Add(Detail);
    }
    GoalMarker = CreateDefaultSubobject<UArrowComponent>(TEXT("GoalMarker"));
    GoalMarker->SetupAttachment(MeshAnchor);
    GoalMarker->SetHiddenInGame(true);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    if (Cube.Succeeded())
    {
        CorridorFloor->SetStaticMesh(Cube.Object);
        CorridorCeiling->SetStaticMesh(Cube.Object);
        WallCollision->SetStaticMesh(Cube.Object);
        WallCoreVisuals->SetStaticMesh(Cube.Object);
    }
    if (Cylinder.Succeeded())
    {
        JointCollision->SetStaticMesh(Cylinder.Object);
        JointCoreVisuals->SetStaticMesh(Cylinder.Object);
    }
}

void AWHCorridorRoom::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AWHCorridorRoom, CorridorState);
}

bool AWHCorridorRoom::ValidateAppearance(const FWHCorridorStateStruct& State, FString& OutReason) const
{
    for (const FWHCorridorRockVariantStruct& Variant : RockVariants)
    {
        if (!Variant.Mesh || Variant.Scale.ContainsNaN() || Variant.Scale.GetMin() <= 0.f)
        {
            OutReason = TEXT("Rock Variants의 메시와 양수 Scale을 확인하세요.");
            return false;
        }
        const FVector Size = Variant.Mesh->GetBounds().BoxExtent * 2.0 * Variant.Scale;
        const double Radius = FVector2D(Size.X, Size.Y).Size() * 0.5 * 1.03;
        if (Radius > State.WallThickness * 0.5f || Size.Z * 0.97 - 40.f < State.WallHeight)
        {
            OutReason = FString::Printf(TEXT("%s: 외형이 충돌 두께 밖으로 나오거나 천장까지 닿지 않습니다. 메시별 Scale 또는 벽 치수를 조정하세요."), *Variant.Mesh->GetName());
            return false;
        }
    }
    return true;
}

FWHCorridorStateStruct AWHCorridorRoom::MakeState(int32 LayoutSeed) const
{
    FWHCorridorStateStruct Result;
    if (!MeshAnchor->GetRelativeTransform().Equals(FTransform::Identity)
        || !FMath::IsFinite(RoomDimensions.Height) || !FMath::IsFinite(InteriorHeight) || InteriorHeight + 50.f > RoomDimensions.Height)
    {
        UE_LOG(LogTemp, Error, TEXT("[복도 방] %s: MeshAnchor 기본 트랜스폼과 방/내부 천장 높이를 확인하세요."), *GetName());
        return Result;
    }
    FWHCorridorSettingsStruct Settings;
    Settings.Depth = RoomDimensions.Depth;
    Settings.Width = RoomDimensions.Width;
    Settings.WallHeight = InteriorHeight;
    Settings.WallThickness = WallThickness;
    Settings.PassageWidth = MinimumPassageWidth;
    Settings.TurnReach = TurnReach;
    Settings.CurveBend = CurveBend;
    Settings.DiagonalSlant = DiagonalSlant;
    Settings.DividerCount = BendCount;
    Settings.Attempts = GenerationAttempts;
    Settings.bCeiling = bEnableCeiling;
    Settings.ExitMask = 0;
    for (EDungeonRoomSideType Side : ExitSides) Settings.ExitMask |= uint8(1 << uint8(Side));
    FString Reason;
    if (!WHCorridor::Generate(Result, Settings, LayoutSeed, Reason) || !ValidateAppearance(Result, Reason))
    {
        Result.bReady = false;
        UE_LOG(LogTemp, Error, TEXT("[복도 방] %s: %s"), *GetName(), *Reason);
    }
    return Result;
}

void AWHCorridorRoom::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    if (GetWorld() && GetWorld()->IsGameWorld()) return;
    CorridorState = MakeState(Seed < 0 ? PreviewSeed : Seed);
    BuildGeometry();
}

void AWHCorridorRoom::NewPreview()
{
#if WITH_EDITOR
    if (GetWorld() && GetWorld()->IsGameWorld()) return;
    Modify();
    PreviewSeed = FMath::Rand();
    if (Seed >= 0) Seed = PreviewSeed;
    RerunConstructionScripts();
#endif
}

void AWHCorridorRoom::BeginPlay()
{
    Super::BeginPlay();
    if (HasAuthority())
    {
        CorridorState = MakeState(Seed < 0 ? FMath::Rand() : Seed);
        ForceNetUpdate();
    }
    BuildGeometry();
    if (HasAuthority() && CorridorState.bReady)
        UE_LOG(LogTemp, Log, TEXT("[복도 방] %s: 시드=%d, 굽이=%d, 주 동선=%.1fm"), *GetName(), CorridorState.Seed,
            BendCount, GetWalkingDistance() / 100.f);
}

void AWHCorridorRoom::OnRep_CorridorState()
{
    BuildGeometry();
}

float AWHCorridorRoom::GetWalkingDistance() const
{
    if (!CorridorState.bReady || CorridorState.Paths.IsEmpty()) return 0.f;
    float Distance = 0.f;
    const TArray<FVector>& Points = CorridorState.Paths[0].Points;
    for (int32 Index = 1; Index < Points.Num(); ++Index) Distance += FVector::Distance(Points[Index - 1], Points[Index]);
    return Distance;
}

TArray<FVector> AWHCorridorRoom::GetMainRouteWorldPoints() const
{
    TArray<FVector> Points;
    if (CorridorState.bReady && !CorridorState.Paths.IsEmpty())
        for (const FVector& Point : CorridorState.Paths[0].Points) Points.Add(MeshAnchor->GetComponentTransform().TransformPosition(Point));
    return Points;
}

void AWHCorridorRoom::BuildGeometry()
{
    for (UInstancedStaticMeshComponent* Component : {WallCollision.Get(), JointCollision.Get(), WallCoreVisuals.Get(), JointCoreVisuals.Get()})
    {
        Component->ClearInstances();
        Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    }
    CorridorFloor->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    CorridorCeiling->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    CorridorFloor->SetVisibility(false);
    CorridorCeiling->SetVisibility(false);
    for (UPointLightComponent* Light : FillLights) Light->SetVisibility(false);
    for (UPointLightComponent* Light : DetailLights) Light->SetVisibility(false);
    const FName RockTag(TEXT("WHCorridorRockVisual"));
    RockVisualComponents.Reset();
    RockVisualComponents.Add(RockVisuals);
    TArray<UInstancedStaticMeshComponent*> Existing;
    GetComponents(Existing);
    Existing.Sort([](const UInstancedStaticMeshComponent& A, const UInstancedStaticMeshComponent& B) { return A.GetName() < B.GetName(); });
    for (UInstancedStaticMeshComponent* Component : Existing)
        if (Component != RockVisuals && Component->ComponentHasTag(RockTag)) RockVisualComponents.Add(Component);
    for (UInstancedStaticMeshComponent* Component : RockVisualComponents) Component->ClearInstances();
    if (!CorridorState.bReady) return;
    FString Reason;
    if (!ValidateAppearance(CorridorState, Reason))
    {
        UE_LOG(LogTemp, Error, TEXT("[복도 방] %s: %s"), *GetName(), *Reason);
        return;
    }
    const FWHCorridorStateStruct& State = CorridorState;
    const bool bGame = GetWorld() && GetWorld()->IsGameWorld();
    const bool bNavigation = !bGame || HasAuthority();
    CorridorFloor->SetRelativeLocation(FVector(State.Depth * 0.5f, 0, -25));
    CorridorFloor->SetRelativeScale3D(FVector(State.Depth / 100.f, State.Width / 100.f, 0.5f));
    CorridorFloor->SetCollisionProfileName(TEXT("BlockAll"));
    CorridorFloor->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
    CorridorFloor->SetVisibility(true);
    CorridorFloor->SetCanEverAffectNavigation(bNavigation);
    CorridorCeiling->SetRelativeLocation(FVector(State.Depth * 0.5f, 0, State.WallHeight + 25));
    CorridorCeiling->SetRelativeScale3D(FVector(State.Depth / 100.f, State.Width / 100.f, 0.5f));
    CorridorCeiling->SetCollisionProfileName(TEXT("BlockAll"));
    CorridorCeiling->SetCollisionEnabled(State.bCeiling ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
    CorridorCeiling->SetVisibility(State.bCeiling && (bGame || bShowCeilingInEditor));
    CorridorCeiling->SetHiddenInGame(!State.bCeiling);
    CorridorFloor->EmptyOverrideMaterials();
    CorridorCeiling->EmptyOverrideMaterials();
    if (FloorMaterial) CorridorFloor->SetMaterial(0, FloorMaterial);
    if (CeilingMaterial) CorridorCeiling->SetMaterial(0, CeilingMaterial);
    for (UInstancedStaticMeshComponent* Component : {WallCoreVisuals.Get(), JointCoreVisuals.Get()})
    {
        Component->EmptyOverrideMaterials();
        if (WallMaterial) Component->SetMaterial(0, WallMaterial);
    }

    TArray<FTransform> WallTransforms, JointTransforms, CoreTransforms, CoreJointTransforms;
    WHCorridor::MakeFrameTransforms(State, WallTransforms);
    CoreTransforms = WallTransforms;
    const auto Joint = [&](const FVector& Point, float Thickness)
    {
        return FTransform(FQuat::Identity, Point + FVector(0, 0, State.WallHeight * 0.5f),
            FVector(Thickness, Thickness, State.WallHeight) / 100.f);
    };
    for (const FWHCorridorWallStruct& Wall : State.Walls)
    {
        for (int32 Index = 0; Index < Wall.Points.Num(); ++Index)
        {
            const float Diameter = WHCorridor::WallRadius(State, Wall, Index) * 2.f;
            JointTransforms.Add(Joint(Wall.Points[Index], Diameter));
            CoreJointTransforms.Add(Joint(Wall.Points[Index], Diameter * 0.75f));
        }
        for (int32 Index = 1; Index < Wall.Points.Num(); ++Index)
        {
            const FVector A = Wall.Points[Index - 1], B = Wall.Points[Index];
            const FQuat Rotation = (B - A).Rotation().Quaternion();
            const FVector Center = (A + B) * 0.5f + FVector(0, 0, State.WallHeight * 0.5f);
            const float Length = FVector::Distance(A, B);
            const float Diameter = FMath::Max(WHCorridor::WallRadius(State, Wall, Index - 1), WHCorridor::WallRadius(State, Wall, Index)) * 2.f;
            WallTransforms.Add(FTransform(Rotation, Center, FVector(Length, Diameter, State.WallHeight) / 100.f));
            CoreTransforms.Add(FTransform(Rotation, Center, FVector(Length, Diameter * 0.75f, State.WallHeight) / 100.f));
        }
    }
    for (UInstancedStaticMeshComponent* Component : {WallCollision.Get(), JointCollision.Get()})
    {
        Component->SetCanEverAffectNavigation(false);
        Component->SetCollisionProfileName(TEXT("BlockAll"));
        Component->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
    }
    WallCollision->AddInstances(WallTransforms, false, false, false);
    JointCollision->AddInstances(JointTransforms, false, false, false);
    WallCollision->SetCanEverAffectNavigation(bNavigation);
    JointCollision->SetCanEverAffectNavigation(bNavigation);
    WallCoreVisuals->AddInstances(CoreTransforms, false, false, false);
    JointCoreVisuals->AddInstances(CoreJointTransforms, false, false, false);

    TArray<UStaticMesh*> BatchMeshes;
    TArray<TArray<FTransform>> Batches;
    FRandomStream AppearanceRandom(int32(HashCombine(GetTypeHash(State.Seed), 0x524f434bu)));
    if (!RockVariants.IsEmpty())
    {
        for (const FWHCorridorWallStruct& Wall : State.Walls)
        {
            float Travel = 0.f;
            for (int32 Index = 1; Index < Wall.Points.Num(); ++Index)
            {
                const FVector A = Wall.Points[Index - 1], B = Wall.Points[Index];
                const float Length = FVector::Distance(A, B);
                const FVector Direction = (B - A).GetSafeNormal();
                while (Travel <= Length)
                {
                    const float Alpha = Travel / FMath::Max(1.f, Length);
                    const float Radius = FMath::Lerp(WHCorridor::WallRadius(State, Wall, Index - 1),
                        WHCorridor::WallRadius(State, Wall, Index), Alpha);
                    // 여러 줄의 바위를 채워 얇은 판자가 아닌 두꺼운 암벽 덩어리로 보이게 한다.
                    const int32 Rows = FMath::Max(1, FMath::CeilToInt(Radius * 2.f / 170.f));
                    for (int32 Row = 0; Row < Rows; ++Row)
                    {
                        const FWHCorridorRockVariantStruct& Variant = RockVariants[AppearanceRandom.RandRange(0, RockVariants.Num() - 1)];
                        UStaticMesh* Mesh = Variant.Mesh;
                        const int32 Found = BatchMeshes.Find(Mesh);
                        const int32 Batch = Found == INDEX_NONE ? BatchMeshes.Add(Mesh) : Found;
                        if (Found == INDEX_NONE) Batches.AddDefaulted();
                        const float Variation = AppearanceRandom.FRandRange(0.97f, 1.03f);
                        const FVector Scale = Variant.Scale * Variation;
                        const FQuat Rotation(FVector::UpVector, FMath::DegreesToRadians(Direction.Rotation().Yaw + AppearanceRandom.FRandRange(-18.f, 18.f)));
                        const FBoxSphereBounds Bounds = Mesh->GetBounds();
                        FVector Center = A + Direction * Travel;
                        const double MeshRadius = FVector2D(Bounds.BoxExtent.X * Scale.X, Bounds.BoxExtent.Y * Scale.Y).Size();
                        if (MeshRadius > Radius) continue;
                        const float Across = Rows > 1 ? FMath::Lerp(-float(Radius - MeshRadius), float(Radius - MeshRadius), float(Row) / (Rows - 1)) : 0.f;
                        Center += FVector(-Direction.Y, Direction.X, 0) * Across;
                        Center.Z = Bounds.BoxExtent.Z * Scale.Z - 40.f;
                        Batches[Batch].Add(FTransform(Rotation, Center - Rotation.RotateVector(Bounds.Origin * Scale), Scale));
                    }
                    Travel += FMath::Clamp(RockSpacing, 60.f, 300.f);
                }
                Travel -= Length;
            }
        }
    }
    for (int32 Batch = 0; Batch < BatchMeshes.Num(); ++Batch)
    {
        if (!RockVisualComponents.IsValidIndex(Batch))
        {
            UInstancedStaticMeshComponent* Component = NewObject<UInstancedStaticMeshComponent>(this);
            Component->ComponentTags.Add(RockTag);
            Component->SetupAttachment(MeshAnchor);
            Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Component->SetCanEverAffectNavigation(false);
            AddInstanceComponent(Component);
            Component->RegisterComponent();
            RockVisualComponents.Add(Component);
        }
        RockVisualComponents[Batch]->SetStaticMesh(BatchMeshes[Batch]);
        RockVisualComponents[Batch]->AddInstances(Batches[Batch], false, false, false);
    }
    const int32 Needed = FMath::Max(1, BatchMeshes.Num());
    while (RockVisualComponents.Num() > Needed)
    {
        UInstancedStaticMeshComponent* Component = RockVisualComponents.Pop();
        RemoveInstanceComponent(Component);
        Component->DestroyComponent();
    }
    for (int32 Index = 0; Index < PlayerSpots.Num(); ++Index)
    {
        PlayerSpots[Index]->SetRelativeLocation(FVector(Index & 1 ? 360.f : 260.f, Index & 2 ? 70.f : -70.f, 0));
        PlayerSpots[Index]->SetRelativeRotation(FRotator::ZeroRotator);
    }
    const TArray<FVector>& Path = State.Paths[0].Points;
    GoalMarker->SetRelativeLocation(Path.Last(1) + FVector(0, 0, 15));
    GoalMarker->SetRelativeRotation((Path.Last() - Path.Last(1)).Rotation());
    const bool bVisible = GetNetMode() != NM_DedicatedServer;
    for (int32 Index = 0; Index < FillLights.Num(); ++Index)
    {
        UPointLightComponent* Light = FillLights[Index];
        Light->SetIntensityUnits(ELightUnits::Candelas);
        Light->SetRelativeLocation(FVector(State.Depth * (Index & 1 ? 0.75f : 0.25f), State.Width * (Index & 2 ? 0.25f : -0.25f), State.WallHeight * 0.7f));
        Light->SetIntensity(FMath::Max(0.f, BaseLightIntensity));
        Light->SetAttenuationRadius(FMath::Max(State.Depth, State.Width) * 1.2f);
        Light->SetVisibility(bVisible && BaseLightIntensity > 0.f);
    }
    for (int32 Index = 0; Index < DetailLights.Num(); ++Index)
    {
        UPointLightComponent* Light = DetailLights[Index];
        Light->SetIntensityUnits(ELightUnits::Candelas);
        const float Fraction = (Index + 0.5f) / FMath::Max(1, ShadowLightCount);
        const float TargetDistance = GetWalkingDistance() * Fraction;
        float Traveled = 0.f;
        FVector Position = Path[0];
        for (int32 Segment = 1; Segment < Path.Num(); ++Segment)
        {
            const float Length = FVector::Distance(Path[Segment - 1], Path[Segment]);
            if (Traveled + Length >= TargetDistance)
            {
                Position = FMath::Lerp(Path[Segment - 1], Path[Segment], (TargetDistance - Traveled) / FMath::Max(1.f, Length));
                break;
            }
            Traveled += Length;
        }
        Light->SetRelativeLocation(Position + FVector(0, 0, FMath::Min(550.f, State.WallHeight * 0.65f)));
        Light->SetIntensity(FMath::Max(0.f, DetailLightIntensity));
        Light->SetAttenuationRadius(1500.f);
        Light->SetVisibility(bVisible && Index < FMath::Clamp(ShadowLightCount, 0, 4) && DetailLightIntensity > 0.f);
    }
}
