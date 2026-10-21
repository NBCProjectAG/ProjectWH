#include "WHRockMazeComponent.h"

#include "Components/BoxComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Net/UnrealNetwork.h"
#include "Rooms/DungeonRoomBase.h"
#if WITH_EDITOR
#include "Containers/Ticker.h"
#endif

namespace
{
    const FName RockTag(TEXT("WHCaveMazeRock"));
    const FName SolidTag(TEXT("WHCaveMazeSolid"));
    const FName LightTag(TEXT("WHCaveMazeLight"));
    constexpr int32 RockLimit = 96;

    bool IsValidVisual(FVector Scale, FRotator Rotation, FVector Offset)
    {
        return !Scale.ContainsNaN() && Scale.GetMin() > 0.0
            && !Rotation.ContainsNaN() && !Offset.ContainsNaN();
    }
}

UWHRockMazeComponent::UWHRockMazeComponent()
{
    PrimaryComponentTick.bCanEverTick = false;
    SetIsReplicatedByDefault(true);
    CeilingComponentNames = {TEXT("SMC_WhiteWall6"), TEXT("SMC_Rock40"), TEXT("SMC_Rock50")};
}

void UWHRockMazeComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(UWHRockMazeComponent, State);
}

void UWHRockMazeComponent::OnRegister()
{
    Super::OnRegister();
    if (!IsTemplate() && GetOwner() && GetWorld() && !GetWorld()->IsGameWorld())
    {
        RebuildPreview();
#if WITH_EDITOR
        // BP 미리보기의 Construction/속성 복원이 모두 끝난 후 최종 값으로 다시 생성한다.
        QueuePreviewRefresh();
#endif
    }
}

void UWHRockMazeComponent::OnUnregister()
{
#if WITH_EDITOR
    FTSTicker::GetCoreTicker().RemoveTicker(PreviewRefreshHandle);
    PreviewRefreshHandle.Reset();
#endif
    RestoreCeiling();
    Super::OnUnregister();
}

void UWHRockMazeComponent::BeginPlay()
{
    Super::BeginPlay();
    if (GetOwner()->HasAuthority())
    {
        GenerateState(Seed < 0 ? FMath::Rand() : Seed);
        GetOwner()->ForceNetUpdate();
    }
    Build();
}

#if WITH_EDITOR
void UWHRockMazeComponent::PostEditChangeProperty(FPropertyChangedEvent& Event)
{
    // Super가 BP 컴포넌트를 교체할 수 있다. 교체본은 OnRegister에서 다시 예약한다.
    QueuePreviewRefresh();
    Super::PostEditChangeProperty(Event);
}

void UWHRockMazeComponent::PostEditUndo()
{
    Super::PostEditUndo();
    QueuePreviewRefresh();
}

void UWHRockMazeComponent::QueuePreviewRefresh()
{
    if (IsTemplate())
    {
        // BP Details는 인스턴스가 아니라 SCS 템플릿을 편집한다.
        TArray<UObject*> Instances;
        GetArchetypeInstances(Instances);
        for (UObject* Instance : Instances)
            if (auto* Preview = Cast<UWHRockMazeComponent>(Instance); Preview && !Preview->IsTemplate())
                Preview->QueuePreviewRefresh();
        return;
    }
    if (!IsValid(GetOwner()) || !GetWorld() || GetWorld()->IsGameWorld() || PreviewRefreshHandle.IsValid()) return;
    const TWeakObjectPtr<UWHRockMazeComponent> WeakComponent(this);
    PreviewRefreshHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([WeakComponent](float)
    {
        if (auto* Component = WeakComponent.Get())
        {
            Component->PreviewRefreshHandle.Reset();
            if (Component->IsRegistered()) Component->RebuildPreview();
        }
        return false;
    }));
}
#endif

void UWHRockMazeComponent::RebuildPreview()
{
    if (IsTemplate() || bBuilding || !GetOwner() || !GetWorld() || GetWorld()->IsGameWorld()) return;
    GenerateState(Seed < 0 ? PreviewSeed : Seed);
    Build();
}

void UWHRockMazeComponent::NewPreview()
{
    if (IsTemplate() || !GetWorld() || GetWorld()->IsGameWorld()) return;
    Modify(); PreviewSeed = FMath::Rand();
    if (Seed >= 0) Seed = PreviewSeed;
    RebuildPreview();
}

void UWHRockMazeComponent::GenerateState(int32 LayoutSeed)
{
    State = FWHCaveMazeStateStruct();
    const ADungeonRoomBase* Room = Cast<ADungeonRoomBase>(GetOwner());
    const auto Fail = [&](const TCHAR* Message)
    {
        State.bReady = false;
        UE_LOG(LogTemp, Error, TEXT("[바위 미로] %s: %s"), *GetNameSafe(GetOwner()), Message);
    };
    if (!Room || !GetComponentTransform().Equals(Room->GetActorTransform(), 0.1f))
    { Fail(TEXT("방에 붙이고 컴포넌트 트랜스폼은 기본값으로 두세요.")); return; }
    const float Values[] = {Room->RoomDimensions.Depth, Room->RoomDimensions.Width, FloorZ, WallHeight,
        WallThickness, MinimumPassageWidth, NodeJitter, LoopChance, CeilingHeight,
        CellLightIntensity, CellLightHeight, CellLightRadius, RockGroundEmbed};
    for (float Value : Values) if (!FMath::IsFinite(Value)) { Fail(TEXT("설정에 유효하지 않은 숫자가 있습니다.")); return; }
    State.Depth = Room->RoomDimensions.Depth; State.Width = Room->RoomDimensions.Width;
    State.FloorZ = FloorZ; State.Seed = LayoutSeed;
    State.bOverrideCeiling = bOverrideCeilingHeight; State.CeilingHeight = CeilingHeight;
    State.LightIntensity = FMath::Max(0.f, CellLightIntensity);
    State.LightRadius = FMath::Clamp(CellLightRadius, 300.f, 1800.f); State.LightHeight = FMath::Max(100.f, CellLightHeight);
    if (GridColumns < 3 || GridColumns > 7 || GridRows < 3 || GridRows > 7 || !(GridColumns % 2) || !(GridRows % 2)
        || State.Depth < 3000 || State.Width < 3000 || WallHeight < 500 || WallThickness < 100
        || MinimumPassageWidth < 300 || NodeJitter < 0 || RockGroundEmbed < 0 || (bOverrideCeilingHeight && CeilingHeight < 700))
    { Fail(TEXT("격자는 3/5/7칸을 사용하고 방 크기와 벽 치수를 확인하세요.")); return; }
    const float CellX = State.Depth / GridColumns, CellY = State.Width / GridRows;
    if (FMath::Min(CellX, CellY) < MinimumPassageWidth + WallThickness * 1.2f + NodeJitter * 2.f + 20.f)
    { Fail(TEXT("격자에 비해 벽이 두껍거나 굽이가 큽니다. 칸 수·벽 두께·Node Jitter를 줄이세요.")); return; }
    if (WallRockMeshes.IsEmpty() || JointRockMeshes.IsEmpty())
    { Fail(TEXT("Wall Rock Meshes와 Joint Rock Meshes를 지정하세요.")); return; }
    for (const auto* Pool : {&WallRockMeshes, &JointRockMeshes})
        for (UStaticMesh* Mesh : *Pool)
            if (!Mesh || Mesh->GetBounds().BoxExtent.GetMin() < 1.f)
            { Fail(TEXT("메시 목록에 비어 있거나 크기가 없는 항목이 있습니다.")); return; }
    for (const auto* Visual : {&WallVisualSettings, &JointVisualSettings})
        if (!IsValidVisual(Visual->ScaleMultiplier, Visual->RotationOffset, Visual->Offset)
            || uint8(Visual->Sizing) > uint8(EWHMazeRockSizingType::OriginalMeshSize))
        { Fail(TEXT("외형 배율은 양수여야 하며 회전과 위치는 유효한 숫자여야 합니다.")); return; }
    TSet<UStaticMesh*> OverriddenMeshes;
    for (const auto& Override : MeshVisualOverrides)
    {
        // Details에서 배열 항목을 추가하는 중인 빈 항목은 무시한다.
        if (!Override.Mesh) continue;
        if (OverriddenMeshes.Contains(Override.Mesh)
            || !IsValidVisual(Override.ScaleMultiplier, Override.RotationOffset, Override.Offset))
        { Fail(TEXT("Mesh Visual Overrides의 중복 메시 또는 배율·회전·위치를 확인하세요.")); return; }
        OverriddenMeshes.Add(Override.Mesh);
    }
    if (!WHMaze::Generate(State.Grid, GridColumns, GridRows, LayoutSeed, MinimumSolutionCells, 32, LoopChance))
    { Fail(TEXT("미로 연결을 생성하지 못했습니다.")); return; }

    FRandomStream Random(int32(HashCombineFast(uint32(LayoutSeed), 0x43415645u)));
    TArray<FVector> Vertices;
    const auto VertexIndex = [&](int32 X, int32 Y) { return X + Y * (GridColumns + 1); };
    for (int32 Y = 0; Y <= GridRows; ++Y)
        for (int32 X = 0; X <= GridColumns; ++X)
        {
            FVector Point(X * CellX, -State.Width * 0.5f + Y * CellY, 0);
            if (X > 0 && X < GridColumns && Y > 0 && Y < GridRows)
            { Point.X += Random.FRandRange(-NodeJitter, NodeJitter); Point.Y += Random.FRandRange(-NodeJitter, NodeJitter); }
            Vertices.Add(Point);
        }
    for (int32 Y = 0; Y < GridRows; ++Y)
        for (int32 X = 0; X < GridColumns; ++X)
            State.CellCenters.Add((Vertices[VertexIndex(X, Y)] + Vertices[VertexIndex(X + 1, Y)]
                + Vertices[VertexIndex(X, Y + 1)] + Vertices[VertexIndex(X + 1, Y + 1)]) * 0.25f);

    const auto AddRock = [&](UStaticMesh* Mesh, FVector Center, FVector LocalSize, FRotator Rotation,
        const FWHMazeRockVisualSettingsStruct& Visual)
    {
        const auto Bounds = Mesh->GetBounds();
        FVector Scale = LocalSize / (Bounds.BoxExtent * 2.0);
        if (Visual.Sizing == EWHMazeRockSizingType::KeepProportions) Scale = FVector(Scale.GetMin());
        else if (Visual.Sizing == EWHMazeRockSizingType::OriginalMeshSize) Scale = FVector::OneVector;
        Scale *= Visual.ScaleMultiplier;
        FVector Offset = Visual.Offset;
        FQuat AdditionalRotation = Visual.RotationOffset.Quaternion();
        if (const auto* Override = MeshVisualOverrides.FindByPredicate([&](const auto& Item) { return Item.Mesh == Mesh; }))
        {
            Scale *= Override->ScaleMultiplier;
            Offset += Override->Offset;
            AdditionalRotation = AdditionalRotation * Override->RotationOffset.Quaternion();
        }
        const FQuat WallRotation = Rotation.Quaternion();
        const FQuat MeshRotation = (WallRotation * AdditionalRotation).GetNormalized();
        // 외형을 줄이거나 돌려도 메시의 바닥 기준점은 유지한다.
        const FVector RotatedExtent = FBox(-Bounds.BoxExtent * Scale, Bounds.BoxExtent * Scale)
            .TransformBy(FTransform(AdditionalRotation)).GetExtent();
        Center.Z += RotatedExtent.Z - LocalSize.Z * 0.5;
        Center += WallRotation.RotateVector(Offset);
        FWHCaveMazeRockStruct Rock;
        Rock.Mesh = Mesh;
        Rock.Transform = FTransform(MeshRotation, Center - MeshRotation.RotateVector(Bounds.Origin * Scale), Scale);
        State.Rocks.Add(Rock);
    };
    TSet<int32> Joints;
    const auto AddWall = [&](int32 A, int32 B)
    {
        Joints.Add(A); Joints.Add(B);
        const FVector Start = Vertices[A], End = Vertices[B], Center = (Start + End) * 0.5f;
        const float Length = FVector::Distance(Start, End), Yaw = (End - Start).Rotation().Yaw;
        const FRotator Along(0, Yaw, 0);
        State.Solids.Add(FTransform(Along, Center + FVector(0, 0, FloorZ + WallHeight * 0.5f - 30.f),
            FVector(Length, WallThickness * 0.85f, WallHeight)));
        UStaticMesh* Mesh = WallRockMeshes[Random.RandRange(0, WallRockMeshes.Num() - 1)];
        const float Height = WallHeight * Random.FRandRange(1.f, 1.05f);
        AddRock(Mesh, Center + FVector(0, 0, FloorZ + (Height - RockGroundEmbed) * 0.5f),
            FVector(Length + WallThickness * 0.6f, WallThickness, Height + RockGroundEmbed), Along, WallVisualSettings);
    };
    for (int32 Y = 0; Y < GridRows; ++Y)
        for (int32 X = 0; X < GridColumns; ++X)
        {
            const int32 Cell = State.Grid.Index(X, Y);
            if (X + 1 < GridColumns && !State.Grid.IsOpen(Cell, 0)) AddWall(VertexIndex(X + 1, Y), VertexIndex(X + 1, Y + 1));
            if (Y + 1 < GridRows && !State.Grid.IsOpen(Cell, 1)) AddWall(VertexIndex(X, Y + 1), VertexIndex(X + 1, Y + 1));
        }
    TArray<int32> Ordered = Joints.Array(); Ordered.Sort();
    for (int32 At : Ordered)
    {
        UStaticMesh* Mesh = JointRockMeshes[Random.RandRange(0, JointRockMeshes.Num() - 1)];
        const FVector Center = Vertices[At] + FVector(0, 0, FloorZ + (WallHeight * 1.04f - RockGroundEmbed) * 0.5f);
        const float Diameter = WallThickness * 1.15f;
        AddRock(Mesh, Center, FVector(Diameter, Diameter, WallHeight * 1.04f + RockGroundEmbed), FRotator(0, Random.FRandRange(-25.f, 25.f), 0), JointVisualSettings);
        State.Solids.Add(FTransform(FQuat::Identity, Vertices[At] + FVector(0, 0, FloorZ + WallHeight * 0.5f - 30.f), FVector(WallThickness, WallThickness, WallHeight)));
    }
    if (State.Rocks.Num() > RockLimit)
    { Fail(TEXT("내부 바위 상한 96개를 넘습니다. 격자 칸 수를 줄이세요.")); return; }
    State.bReady = WHMaze::IsConnected(State.Grid);
}

TArray<FVector> UWHRockMazeComponent::GetMainRouteWorldPoints() const
{
    TArray<FVector> Result;
    if (!State.bReady) return Result;
    const auto& Grid = State.Grid;
    const auto Path = WHMaze::FindPath(Grid, Grid.Index(0, Grid.Rows / 2), Grid.Index(Grid.Columns - 1, Grid.Rows / 2));
    Result.Add(GetComponentTransform().TransformPosition(FVector(0, 0, State.FloorZ)));
    for (int32 Cell : Path) Result.Add(GetComponentTransform().TransformPosition(State.CellCenters[Cell] + FVector(0, 0, State.FloorZ)));
    Result.Add(GetComponentTransform().TransformPosition(FVector(State.Depth, 0, State.FloorZ)));
    return Result;
}

void UWHRockMazeComponent::RestoreCeiling()
{
    for (const auto& Pair : OriginalCeilings)
        if (UStaticMeshComponent* Part = Pair.Key.Get())
        { Part->SetRelativeTransform(Pair.Value.Transform); Part->SetVisibility(Pair.Value.bVisible); Part->SetHiddenInGame(Pair.Value.bHidden); }
    OriginalCeilings.Reset();
}

void UWHRockMazeComponent::UpdateCeiling()
{
    TArray<UStaticMeshComponent*> Parts; GetOwner()->GetComponents(Parts);
    for (UStaticMeshComponent* Part : Parts)
        if (CeilingComponentNames.Contains(Part->GetFName()) && !OriginalCeilings.Contains(Part))
            OriginalCeilings.Add(Part, {Part->GetRelativeTransform(), Part->IsVisible(), bool(Part->bHiddenInGame)});
    float ReferenceZ = 0.f; bool bReference = false;
    for (const auto& Pair : OriginalCeilings)
        if (UStaticMeshComponent* Part = Pair.Key.Get())
            if (!CeilingComponentNames.IsEmpty() && Part->GetFName() == CeilingComponentNames[0] && Part->GetStaticMesh())
            {
                const FTransform ParentWorld = Part->GetAttachParent() ? Part->GetAttachParent()->GetComponentTransform() : FTransform::Identity;
                const auto ToRoom = (Pair.Value.Transform * ParentWorld).GetRelativeTransform(GetOwner()->GetActorTransform());
                ReferenceZ = Part->GetStaticMesh()->GetBoundingBox().TransformBy(ToRoom.ToMatrixWithScale()).Min.Z;
                bReference = true;
            }
    const float Delta = State.bReady && State.bOverrideCeiling && bReference ? State.FloorZ + State.CeilingHeight - ReferenceZ : 0.f;
    const FVector WorldDelta = GetOwner()->GetActorTransform().TransformVector(FVector(0, 0, Delta));
    for (const auto& Pair : OriginalCeilings)
        if (UStaticMeshComponent* Part = Pair.Key.Get())
        {
            auto Transform = Pair.Value.Transform;
            const FVector LocalDelta = Part->GetAttachParent() ? Part->GetAttachParent()->GetComponentTransform().InverseTransformVector(WorldDelta) : WorldDelta;
            Transform.AddToTranslation(LocalDelta); Part->SetRelativeTransform(Transform);
            Part->SetVisibility(Pair.Value.bVisible && (GetWorld()->IsGameWorld() || bShowCeilingInEditor));
            Part->SetHiddenInGame(Pair.Value.bHidden);
        }
}

void UWHRockMazeComponent::OnRep_State() { Build(); }

void UWHRockMazeComponent::Build()
{
    if (bBuilding || IsTemplate() || !GetOwner()) return;
    TGuardValue<bool> Guard(bBuilding, true);
    AActor* Owner = GetOwner();
    UpdateCeiling();
    TArray<UStaticMeshComponent*> Rocks;
    TArray<UBoxComponent*> Solids;
    TArray<UPointLightComponent*> Lights;
    TArray<UActorComponent*> Parts; Owner->GetComponents(Parts);
    for (UActorComponent* Part : Parts)
    {
        if (Part->ComponentHasTag(RockTag)) if (auto* Mesh = Cast<UStaticMeshComponent>(Part)) Rocks.Add(Mesh);
        if (Part->ComponentHasTag(SolidTag)) if (auto* Box = Cast<UBoxComponent>(Part)) { Box->SetCollisionEnabled(ECollisionEnabled::NoCollision); Solids.Add(Box); }
        if (Part->ComponentHasTag(LightTag)) if (auto* Light = Cast<UPointLightComponent>(Part)) { Light->SetVisibility(false); Lights.Add(Light); }
    }
    const auto Register = [&](USceneComponent* Part, FName Tag)
    {
        Part->ComponentTags.Add(Tag); Part->CreationMethod = EComponentCreationMethod::UserConstructionScript;
        Owner->AddInstanceComponent(Part); Part->SetupAttachment(this); Part->RegisterComponent();
    };
    const auto Remove = [&](UActorComponent* Part) { Owner->RemoveInstanceComponent(Part); Part->DestroyComponent(); };
    const int32 RockCount = State.bReady ? State.Rocks.Num() : 0;
    for (int32 I = 0; I < RockCount; ++I)
    {
        if (!Rocks.IsValidIndex(I)) { auto* Part = NewObject<UStaticMeshComponent>(Owner, NAME_None, RF_Transient); Register(Part, RockTag); Rocks.Add(Part); }
        auto* Part = Rocks[I]; Part->SetCanEverAffectNavigation(false); Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Part->SetStaticMesh(State.Rocks[I].Mesh); Part->SetRelativeTransform(State.Rocks[I].Transform);
        Part->SetVisibility(true); Part->SetHiddenInGame(false);
    }
    while (Rocks.Num() > RockCount) Remove(Rocks.Pop());
    const int32 SolidCount = State.bReady ? State.Solids.Num() : 0;
    for (int32 I = 0; I < SolidCount; ++I)
    {
        if (!Solids.IsValidIndex(I)) { auto* Part = NewObject<UBoxComponent>(Owner, NAME_None, RF_Transient); Register(Part, SolidTag); Solids.Add(Part); }
        auto* Part = Solids[I]; const auto& Transform = State.Solids[I];
        Part->SetCanEverAffectNavigation(false);
        Part->SetRelativeLocationAndRotation(Transform.GetLocation(), Transform.GetRotation());
        Part->SetRelativeScale3D(FVector::OneVector); Part->SetBoxExtent(Transform.GetScale3D() * 0.5f);
        Part->SetCollisionProfileName(TEXT("BlockAll")); Part->SetGenerateOverlapEvents(false);
        Part->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics); Part->SetVisibility(false); Part->SetHiddenInGame(true);
        Part->SetCanEverAffectNavigation(!GetWorld()->IsGameWorld() || Owner->HasAuthority());
    }
    while (Solids.Num() > SolidCount) Remove(Solids.Pop());
    const int32 LightCount = State.bReady && GetNetMode() != NM_DedicatedServer && State.LightIntensity > 0 ? State.CellCenters.Num() : 0;
    for (int32 I = 0; I < LightCount; ++I)
    {
        if (!Lights.IsValidIndex(I)) { auto* Part = NewObject<UPointLightComponent>(Owner, NAME_None, RF_Transient); Register(Part, LightTag); Lights.Add(Part); }
        auto* Light = Lights[I];
        Light->SetRelativeLocation(State.CellCenters[I] + FVector(0, 0, State.FloorZ + State.LightHeight));
        Light->SetIntensityUnits(ELightUnits::Candelas); Light->SetIntensity(State.LightIntensity);
        Light->SetAttenuationRadius(State.LightRadius); Light->SetCastShadows(false);
        Light->SetLightColor(FLinearColor(1.f, 0.9f, 0.78f)); Light->SetVisibility(true);
    }
    while (Lights.Num() > LightCount) Remove(Lights.Pop());
}
