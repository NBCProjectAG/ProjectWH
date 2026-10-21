#include "WHMazeRoom.h"
#include "WHMazeKitDataAsset.h"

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

AWHMazeRoom::AWHMazeRoom()
{
    PrimaryActorTick.bCanEverTick = false;
    RoomDimensions.Depth = 4500.f;
    RoomDimensions.Width = 4500.f;
    RoomDimensions.Height = 2000.f;
    bSpawnMonstersDuringGeneration = false;
    SetReplicateMovement(true);

    RoomGameplay = CreateDefaultSubobject<UWHRoomComponent>(TEXT("RoomGameplay"));
    MazeFloor = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("MazeFloor"));
    MazeFloor->SetupAttachment(MeshAnchor);
    MazeFloor->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    MazeCeiling = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("MazeCeiling"));
    MazeCeiling->SetupAttachment(MeshAnchor);
    MazeCeiling->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    MazeCeiling->SetCanEverAffectNavigation(false);
    MazeWallCollision = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("MazeWallCollision"));
    MazeWallCollision->SetupAttachment(MeshAnchor);
    MazeWallCollision->SetVisibility(false);
    MazeWallCollision->SetHiddenInGame(true);
    MazeWallCollision->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    MazeWallCollision->SetGenerateOverlapEvents(false);
    MazeWallVisuals = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("MazeWallVisuals"));
    MazeWallVisuals->SetupAttachment(MeshAnchor);
    MazeWallVisuals->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    MazeWallVisuals->SetCanEverAffectNavigation(false);

    EntranceMarker = CreateDefaultSubobject<UWHRoomSpotComponent>(TEXT("EntranceMarker"));
    EntranceMarker->SetupAttachment(MeshAnchor);
    EntranceMarker->SetHiddenInGame(true);
    EntranceMarker->SpotType = EWHRoomSpotType::PlayerSpot;
    for (int32 Index = 1; Index < 4; ++Index)
    {
        UWHRoomSpotComponent* Spot = CreateDefaultSubobject<UWHRoomSpotComponent>(
            FName(*FString::Printf(TEXT("MazePlayerSpot%d"), Index)));
        Spot->SetupAttachment(MeshAnchor);
        Spot->SpotType = EWHRoomSpotType::PlayerSpot;
        AdditionalPlayerSpots.Add(Spot);
    }
    GoalMarker = CreateDefaultSubobject<UArrowComponent>(TEXT("GoalMarker"));
    GoalMarker->SetupAttachment(MeshAnchor);
    GoalMarker->SetHiddenInGame(true);

    for (int32 Index = 0; Index < 4; ++Index)
    {
        UPointLightComponent* Light = CreateDefaultSubobject<UPointLightComponent>(
            FName(*FString::Printf(TEXT("MazeLight%d"), Index)));
        Light->SetupAttachment(MeshAnchor);
        Light->SetMobility(EComponentMobility::Movable);
        Light->SetCastShadows(true);
        Light->SetLightColor(FLinearColor(1.f, 0.78f, 0.55f));
        RoomLights.Add(Light);
    }

    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
    if (Cube.Succeeded())
    {
        MazeFloor->SetStaticMesh(Cube.Object);
        MazeCeiling->SetStaticMesh(Cube.Object);
        MazeWallCollision->SetStaticMesh(Cube.Object);
        MazeWallVisuals->SetStaticMesh(Cube.Object);
    }
}

void AWHMazeRoom::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AWHMazeRoom, MazeState);
}

FWHMazeRoomStateStruct AWHMazeRoom::MakeState(int32 LayoutSeed) const
{
    FWHMazeRoomStateStruct State;
    State.Seed = LayoutSeed;
    State.Depth = FMath::IsFinite(RoomDimensions.Depth) ? FMath::Max(600.f, RoomDimensions.Depth) : 4500.f;
    State.Width = FMath::IsFinite(RoomDimensions.Width) ? FMath::Max(600.f, RoomDimensions.Width) : 4500.f;
    int32 Columns = FMath::Clamp(GridColumns, 3, 31);
    int32 Rows = FMath::Clamp(GridRows, 3, 31);
    if (Columns % 2 == 0) --Columns;
    if (Rows % 2 == 0) --Rows;
    const float SmallestCell = FMath::Min(State.Depth / Columns, State.Width / Rows);
    State.WallThickness = FMath::Clamp(WallThickness, 10.f, SmallestCell * 0.3f);
    State.WallHeight = FMath::Clamp(InteriorHeight, 250.f, FMath::Max(250.f, RoomDimensions.Height - 50.f));
    State.DoorHeight = FMath::Clamp(DoorOpeningHeight, 200.f, State.WallHeight);
    if (MazeKit)
    {
        FString Reason;
        if (!MazeKit->ValidateKit(Reason)
            || !FMath::IsNearlyEqual(State.Depth, Columns * MazeKit->CellSize, 0.1f)
            || !FMath::IsNearlyEqual(State.Width, Rows * MazeKit->CellSize, 0.1f)
            || MazeKit->WallHeight + 50.f > RoomDimensions.Height)
        {
            UE_LOG(LogTemp, Error, TEXT("[미로 키트] %s: %s 방 크기와 칸 수, 천장 높이를 확인하세요."), *GetName(), *Reason);
            return State;
        }
        State.Kit = MazeKit;
        State.WallThickness = MazeKit->PostSize;
        State.WallHeight = MazeKit->WallHeight;
        State.DoorHeight = MazeKit->DoorHeight;
    }
    if (!MeshAnchor->GetRelativeTransform().Equals(FTransform::Identity))
    {
        UE_LOG(LogTemp, Error, TEXT("[미로 방] %s: 출입구 정렬을 위해 MeshAnchor 트랜스폼은 기본값이어야 합니다."), *GetName());
        return State;
    }
    State.bCeiling = bEnableCeiling;
    for (EDungeonRoomSideType Side : ExitSides) State.ExitMask |= uint8(1 << uint8(Side));
    State.bReady = WHMaze::Generate(State.Grid, Columns, Rows, LayoutSeed,
        FMath::Max(0, MinimumSolutionCells), GenerationAttempts, LoopChance);
    return State;
}

void AWHMazeRoom::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    if (GetWorld() && GetWorld()->IsGameWorld()) return;
    MazeState = MakeState(Seed >= 0 ? Seed : PreviewSeed);
    BuildGeometry();
}

void AWHMazeRoom::NewPreview()
{
#if WITH_EDITOR
    if (GetWorld() && GetWorld()->IsGameWorld()) return;
    Modify();
    // 고정 시드를 지정한 경우 새 미리보기 버튼도 해당 고정 값을 갱신한다.
    PreviewSeed = FMath::Rand();
    if (Seed >= 0) Seed = PreviewSeed;
    RerunConstructionScripts();
#endif
}

void AWHMazeRoom::BeginPlay()
{
    Super::BeginPlay();
    if (HasAuthority())
    {
        MazeState = MakeState(Seed < 0 ? FMath::Rand() : Seed);
        BuildGeometry();
        ForceNetUpdate();
        UE_LOG(LogTemp, Log, TEXT("[미로 방] %s: 시드=%d, %dx%d, 입구-맞은편 경로=%d칸"),
            *GetName(), MazeState.Seed, MazeState.Grid.Columns, MazeState.Grid.Rows, GetSolutionCellCount());
    }
    else if (MazeState.bReady)
    {
        BuildGeometry();
    }
    else
    {
        // 서버의 확정 배치가 도착하기 전에 다른 미로를 임의로 만들지 않는다.
        BuildGeometry();
    }
}

void AWHMazeRoom::OnRep_MazeState()
{
    BuildGeometry();
}

FVector AWHMazeRoom::GetCellWorldLocation(int32 Column, int32 Row) const
{
    if (!MazeState.Grid.IsValid()) return GetActorLocation();
    const float CellX = MazeState.Depth / MazeState.Grid.Columns;
    const float CellY = MazeState.Width / MazeState.Grid.Rows;
    const FVector Local((FMath::Clamp(Column, 0, MazeState.Grid.Columns - 1) + 0.5f) * CellX,
        -MazeState.Width * 0.5f + (FMath::Clamp(Row, 0, MazeState.Grid.Rows - 1) + 0.5f) * CellY, 0.f);
    return MeshAnchor->GetComponentTransform().TransformPosition(Local);
}

int32 AWHMazeRoom::GetSolutionCellCount() const
{
    const FWHMazeGridStruct& Grid = MazeState.Grid;
    if (!Grid.IsValid()) return 0;
    return WHMaze::FindPath(Grid, Grid.Index(0, Grid.Rows / 2), Grid.Index(Grid.Columns - 1, Grid.Rows / 2)).Num();
}

void AWHMazeRoom::BuildGeometry()
{
    MazeWallCollision->ClearInstances();
    MazeWallCollision->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    MazeFloor->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    MazeCeiling->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    MazeFloor->SetVisibility(false);
    MazeCeiling->SetVisibility(false);
    for (UPointLightComponent* Light : RoomLights) Light->SetVisibility(false);

    // 에디터 구성 스크립트를 다시 실행해도 같은 외형 컴포넌트를 찾아 재사용한다.
    const FName VisualTag(TEXT("WHMazeKitVisual"));
    KitVisualComponents.Reset();
    KitVisualComponents.Add(MazeWallVisuals);
    TArray<UInstancedStaticMeshComponent*> Existing;
    GetComponents(Existing);
    Existing.Sort([](const UInstancedStaticMeshComponent& A, const UInstancedStaticMeshComponent& B)
    {
        return A.GetName() < B.GetName();
    });
    for (UInstancedStaticMeshComponent* Component : Existing)
    {
        if (Component != MazeWallVisuals && Component->ComponentHasTag(VisualTag))
            KitVisualComponents.Add(Component);
    }
    for (UInstancedStaticMeshComponent* Component : KitVisualComponents) Component->ClearInstances();
    if (!MazeState.bReady || !MazeState.Grid.IsValid()) return;

    const bool bGameWorld = GetWorld() && GetWorld()->IsGameWorld();
    const bool bNavigation = !bGameWorld || HasAuthority();
    const UWHMazeKitDataAsset* Kit = MazeState.Kit;
    if (Kit)
    {
        FString Reason;
        if (!Kit->ValidateKit(Reason))
        {
            UE_LOG(LogTemp, Error, TEXT("[미로 키트] %s: %s"), *GetName(), *Reason);
            return;
        }
    }
    MazeFloor->EmptyOverrideMaterials();
    if (FloorMaterial) MazeFloor->SetMaterial(0, FloorMaterial);
    MazeCeiling->EmptyOverrideMaterials();
    if (CeilingMaterial) MazeCeiling->SetMaterial(0, CeilingMaterial);
    MazeFloor->SetRelativeLocation(FVector(MazeState.Depth * 0.5f, 0.f, -25.f));
    MazeFloor->SetRelativeScale3D(FVector(MazeState.Depth / 100.f, MazeState.Width / 100.f, 0.5f));
    MazeFloor->SetCollisionProfileName(TEXT("BlockAll"));
    MazeFloor->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
    MazeFloor->SetCanEverAffectNavigation(bNavigation);
    MazeFloor->SetVisibility(true);
    MazeCeiling->SetRelativeLocation(FVector(MazeState.Depth * 0.5f, 0.f, MazeState.WallHeight + 25.f));
    MazeCeiling->SetRelativeScale3D(FVector(MazeState.Depth / 100.f, MazeState.Width / 100.f, 0.5f));
    MazeCeiling->SetCollisionProfileName(TEXT("BlockAll"));
    MazeCeiling->SetCollisionEnabled(MazeState.bCeiling ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
    MazeCeiling->SetVisibility(MazeState.bCeiling && (bGameWorld || bShowCeilingInEditor));
    MazeCeiling->SetHiddenInGame(!MazeState.bCeiling);

    TArray<FTransform> CollisionTransforms;
    TArray<UStaticMesh*> BatchMeshes;
    TArray<TArray<FTransform>> VisualBatches;
    FRandomStream AppearanceRandom(HashCombineFast(uint32(MazeState.Seed), 0x4d415a45u));
    const auto AddPart = [&](FVector Center, FVector Size, float Yaw, const TArray<TObjectPtr<UStaticMesh>>* Variants)
    {
        const FQuat Rotation(FVector::UpVector, FMath::DegreesToRadians(Yaw));
        CollisionTransforms.Add(FTransform(Rotation, Center, Size / 100.0));
        UStaticMesh* Mesh = MazeWallCollision->GetStaticMesh();
        FVector VisualScale = Size / 100.0;
        if (Variants)
        {
            Mesh = (*Variants)[AppearanceRandom.RandRange(0, Variants->Num() - 1)];
            VisualScale = FVector::OneVector;
        }
        const int32 Found = BatchMeshes.Find(Mesh);
        const int32 Batch = Found == INDEX_NONE ? BatchMeshes.Add(Mesh) : Found;
        if (Found == INDEX_NONE) VisualBatches.AddDefaulted();
        // 기준점이 중앙이 아닌 메시도 바운드 중심으로만 정렬한다. 키트 메시의 크기는 바꾸지 않는다.
        const FVector Origin = Mesh->GetBounds().Origin * VisualScale;
        VisualBatches[Batch].Add(FTransform(Rotation, Center - Rotation.RotateVector(Origin), VisualScale));
    };

    const FWHMazeGridStruct& Grid = MazeState.Grid;
    const float CellX = MazeState.Depth / Grid.Columns;
    const float CellY = MazeState.Width / Grid.Rows;
    const float HalfWidth = MazeState.Width * 0.5f;
    const float Thickness = MazeState.WallThickness;
    const float HalfWall = Thickness * 0.5f;
    const auto Vertex = [&](int32 X, int32 Y)
    {
        // 외곽 기둥 전체가 방 안에 들어가도록 꼭짓점 중심만 반 두께만큼 넣는다.
        return FVector(FMath::Clamp(X * CellX, HalfWall, MazeState.Depth - HalfWall),
            FMath::Clamp(-HalfWidth + Y * CellY, -HalfWidth + HalfWall, HalfWidth - HalfWall), 0.f);
    };
    TSet<FIntPoint> Posts;
    const auto AddEdge = [&](FIntPoint A, FIntPoint B, bool bDoor)
    {
        Posts.Add(A);
        Posts.Add(B);
        const FVector Start = Vertex(A.X, A.Y);
        const FVector End = Vertex(B.X, B.Y);
        const float Length = FVector::Distance(Start, End) - Thickness;
        const float Yaw = A.Y == B.Y ? 0.f : 90.f;
        const float Bottom = bDoor ? MazeState.DoorHeight : 0.f;
        const float Height = MazeState.WallHeight - Bottom;
        if (Height <= KINDA_SMALL_NUMBER) return;
        const bool bShort = Length < (Yaw == 0.f ? CellX : CellY) - Thickness - 0.1f;
        const TArray<TObjectPtr<UStaticMesh>>* Variants = nullptr;
        if (Kit) Variants = bDoor ? &Kit->Lintels : (bShort ? &Kit->BoundarySegments : &Kit->Segments);
        AddPart((Start + End) * 0.5f + FVector(0, 0, Bottom + Height * 0.5f),
            FVector(Length, Thickness, Height), Yaw, Variants);
    };
    for (int32 Y = 0; Y < Grid.Rows; ++Y)
    {
        for (int32 X = 0; X < Grid.Columns; ++X)
        {
            const int32 Cell = Grid.Index(X, Y);
            if (X + 1 < Grid.Columns && !Grid.IsOpen(Cell, 0)) AddEdge({X + 1, Y}, {X + 1, Y + 1}, false);
            if (Y + 1 < Grid.Rows && !Grid.IsOpen(Cell, 1)) AddEdge({X, Y + 1}, {X + 1, Y + 1}, false);
        }
    }
    const auto IsDoor = [&](EDungeonRoomSideType Side, int32 Index, int32 Count)
    {
        return (MazeState.ExitMask & uint8(1 << uint8(Side))) != 0 && Index == Count / 2;
    };
    for (int32 Y = 0; Y < Grid.Rows; ++Y)
    {
        AddEdge({0, Y}, {0, Y + 1}, IsDoor(EDungeonRoomSideType::Back, Y, Grid.Rows));
        AddEdge({Grid.Columns, Y}, {Grid.Columns, Y + 1}, IsDoor(EDungeonRoomSideType::Front, Y, Grid.Rows));
    }
    for (int32 X = 0; X < Grid.Columns; ++X)
    {
        AddEdge({X, 0}, {X + 1, 0}, IsDoor(EDungeonRoomSideType::Left, X, Grid.Columns));
        AddEdge({X, Grid.Rows}, {X + 1, Grid.Rows}, IsDoor(EDungeonRoomSideType::Right, X, Grid.Columns));
    }
    // 집합 순서에 기대지 않아 같은 시드의 외형 변형도 서버와 클라이언트에서 일치한다.
    TArray<FIntPoint> SortedPosts = Posts.Array();
    SortedPosts.Sort([](const FIntPoint& A, const FIntPoint& B) { return A.X == B.X ? A.Y < B.Y : A.X < B.X; });
    for (const FIntPoint& Post : SortedPosts)
        AddPart(Vertex(Post.X, Post.Y) + FVector(0, 0, MazeState.WallHeight * 0.5f),
            FVector(Thickness, Thickness, MazeState.WallHeight), 0.f, Kit ? &Kit->Posts : nullptr);

    MazeWallCollision->SetCanEverAffectNavigation(false);
    MazeWallCollision->SetCollisionProfileName(TEXT("BlockAll"));
    MazeWallCollision->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
    MazeWallCollision->AddInstances(CollisionTransforms, false, false, false);
    MazeWallCollision->SetCanEverAffectNavigation(bNavigation);
    for (int32 Batch = 0; Batch < BatchMeshes.Num(); ++Batch)
    {
        if (!KitVisualComponents.IsValidIndex(Batch))
        {
            UInstancedStaticMeshComponent* Component = NewObject<UInstancedStaticMeshComponent>(this);
            Component->ComponentTags.Add(VisualTag);
            Component->SetupAttachment(MeshAnchor);
            Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Component->SetCanEverAffectNavigation(false);
            AddInstanceComponent(Component);
            Component->RegisterComponent();
            KitVisualComponents.Add(Component);
        }
        UInstancedStaticMeshComponent* Component = KitVisualComponents[Batch];
        Component->SetStaticMesh(BatchMeshes[Batch]);
        Component->EmptyOverrideMaterials();
        if (WallMaterial)
        {
            for (int32 Slot = 0; Slot < BatchMeshes[Batch]->GetStaticMaterials().Num(); ++Slot)
                Component->SetMaterial(Slot, WallMaterial);
        }
        Component->AddInstances(VisualBatches[Batch], false, false, false);
    }
    // 다른 키트로 바꾸면 쓰지 않는 외형 컴포넌트도 정리한다.
    while (KitVisualComponents.Num() > BatchMeshes.Num())
    {
        UInstancedStaticMeshComponent* Component = KitVisualComponents.Pop();
        RemoveInstanceComponent(Component);
        Component->DestroyComponent();
    }

    EntranceMarker->SetRelativeLocation(FVector(CellX * 0.5f, -CellY * 0.14f, 0.f));
    EntranceMarker->SetRelativeRotation(FRotator::ZeroRotator);
    for (int32 Index = 0; Index < AdditionalPlayerSpots.Num(); ++Index)
    {
        const int32 Slot = Index + 1;
        AdditionalPlayerSpots[Index]->SetRelativeLocation(FVector(CellX * ((Slot & 1) ? 0.7f : 0.5f),
            CellY * ((Slot & 2) ? 0.14f : -0.14f), 0.f));
        AdditionalPlayerSpots[Index]->SetRelativeRotation(FRotator::ZeroRotator);
    }
    GoalMarker->SetRelativeLocation(FVector(MazeState.Depth - CellX * 0.5f, 0.f, 15.f));
    GoalMarker->SetRelativeRotation(FRotator(0.f, 180.f, 0.f));
    const TArray<int32> Path = WHMaze::FindPath(Grid, Grid.Index(0, Grid.Rows / 2), Grid.Index(Grid.Columns - 1, Grid.Rows / 2));
    const int32 LightCount = FMath::Clamp(ActiveLightCount, 0, RoomLights.Num());
    const bool bOverview = !bGameWorld && bOverviewLightingInEditor;
    for (int32 Index = 0; Index < RoomLights.Num(); ++Index)
    {
        UPointLightComponent* Light = RoomLights[Index];
        if (Index >= LightCount) continue;
        const int32 PathIndex = FMath::Clamp((2 * Index + 1) * Path.Num() / (2 * FMath::Max(1, LightCount)), 0, Path.Num() - 1);
        const int32 Cell = Path[PathIndex];
        const FVector Position((Cell % Grid.Columns + 0.5f) * CellX,
            -HalfWidth + (Cell / Grid.Columns + 0.5f) * CellY, FMath::Min(350.f, MazeState.WallHeight * 0.6f));
        Light->SetRelativeLocation(bOverview ? FVector(MazeState.Depth * ((Index & 1) ? 0.75f : 0.25f),
            MazeState.Width * ((Index & 2) ? 0.25f : -0.25f), MazeState.WallHeight * 0.65f) : Position);
        Light->SetCastShadows(!bOverview);
        Light->SetAttenuationRadius(bOverview ? FMath::Max(MazeState.Depth, MazeState.Width) * 0.8f : FMath::Clamp(CorridorLightRadius, 100.f, 1500.f));
        Light->SetIntensity(FMath::Max(0.f, RoomLightIntensity));
        Light->SetVisibility(bEnableRoomLights && GetNetMode() != NM_DedicatedServer);
    }
}
