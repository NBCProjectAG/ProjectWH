#include "WHCaveCorridorComponent.h"

#include "Components/StaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Net/UnrealNetwork.h"
#include "Rooms/DungeonRoomBase.h"
#include "UObject/ConstructorHelpers.h"

namespace { const FName CaveCorridorGeneratedTag(TEXT("WHCaveCorridorGenerated")); }

UWHCaveCorridorComponent::UWHCaveCorridorComponent()
{
    PrimaryComponentTick.bCanEverTick = false;
    SetIsReplicatedByDefault(true);
}

void UWHCaveCorridorComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(UWHCaveCorridorComponent, State);
}

void UWHCaveCorridorComponent::OnRegister()
{
    Super::OnRegister();

    if (!IsTemplate() && GetOwner() && !GetOwner()->IsTemplate() && GetWorld() && !GetWorld()->IsGameWorld())
    {
        RebuildPreview();

#if WITH_EDITOR
        QueuePreviewRefresh();
#endif
    }
}

void UWHCaveCorridorComponent::BeginPlay()
{
    Super::BeginPlay();
    UpdateInheritedDecor();
    if (GetOwner()->HasAuthority())
    {
        GenerateState(Seed < 0 ? FMath::Rand() : Seed);
        GetOwner()->ForceNetUpdate();
    }
    Build();
}

void UWHCaveCorridorComponent::OnUnregister()
{
#if WITH_EDITOR
    FTSTicker::GetCoreTicker().RemoveTicker(PreviewRefreshHandle);
    PreviewRefreshHandle.Reset();
#endif

    RestoreInheritedDecor();
    Super::OnUnregister();
}

void UWHCaveCorridorComponent::EndPlay(const EEndPlayReason::Type Reason)
{
    RestoreInheritedDecor();
    Super::EndPlay(Reason);
}

#if WITH_EDITOR

void UWHCaveCorridorComponent::PostEditChangeProperty(FPropertyChangedEvent& Event)
{
    QueuePreviewRefresh();
    Super::PostEditChangeProperty(Event);
}

void UWHCaveCorridorComponent::PostEditUndo()
{
    Super::PostEditUndo();
    QueuePreviewRefresh();
}

void UWHCaveCorridorComponent::QueuePreviewRefresh()
{
    if (IsTemplate())
    {
        TArray<UObject*> Instances;
        GetArchetypeInstances(Instances);

        for (UObject* Instance : Instances)
        {
            auto* Preview = Cast<UWHCaveCorridorComponent>(Instance);

            if (Preview && !Preview->IsTemplate())
            {
                Preview->QueuePreviewRefresh();
            }
        }
        return;
    }

    if (!IsValid(GetOwner()) || !GetWorld() || GetWorld()->IsGameWorld() || PreviewRefreshHandle.IsValid())
    {
        return;
    }

    const TWeakObjectPtr<UWHCaveCorridorComponent>
        WeakComponent(this);

    PreviewRefreshHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([WeakComponent](float)
                {
                    if (auto* Component = WeakComponent.Get())
                    {
                        Component->PreviewRefreshHandle.Reset();

                        if (Component->IsRegistered())
                        {
                            Component->RebuildPreview();
                        }
                    }
                    return false;
                }));
}

#endif

void UWHCaveCorridorComponent::RebuildPreview()
{
    if (IsTemplate() || !GetOwner() || !GetWorld() || GetWorld()->IsGameWorld() || bBuilding) return;
    GenerateState(Seed < 0 ? PreviewSeed : Seed);
    Build();
}

void UWHCaveCorridorComponent::NewPreview()
{
    if (!GetWorld() || GetWorld()->IsGameWorld() || IsTemplate()) return;
    Modify(); PreviewSeed = FMath::Rand();
    if (Seed >= 0) Seed = PreviewSeed;
    RebuildPreview();
}

void UWHCaveCorridorComponent::GenerateState(int32 LayoutSeed)
{
    ADungeonRoomBase* Room = Cast<ADungeonRoomBase>(GetOwner());
    if (!Room) { UE_LOG(LogTemp, Error, TEXT("[열린 복도] DungeonRoomBase 계열 방에 붙여 주세요.")); return; }
    bool bFourSides = true;
    for (EDungeonRoomSideType Side : {EDungeonRoomSideType::Back, EDungeonRoomSideType::Front, EDungeonRoomSideType::Left, EDungeonRoomSideType::Right})
        bFourSides &= Room->ExitSides.Contains(Side);
    if (!bFourSides || !GetComponentTransform().Equals(Room->GetActorTransform(), 0.1f)
        || !FMath::IsFinite(FloorZ) || !FMath::IsFinite(CeilingZ)
        || CeilingZ - FloorZ < 800)
    {
        State = FWHCaveCorridorStateStruct();
        UE_LOG(LogTemp, Error, TEXT("[열린 복도] 4개 ExitSides, 컴포넌트 기본 트랜스폼, 바닥/천장/바위 높이를 확인하세요."));
        return;
    }
    FWHCaveCorridorSettingsStruct P;
    P.Depth = Room->RoomDimensions.Depth; P.Width = Room->RoomDimensions.Width;
    P.PassageWidth = PassageWidth; P.BendAmount = BendAmount; P.DoorClearance = DoorClearance;
    P.Openness = Openness; P.Style = LayoutStyle;
    P.MaxRockCount = MaxRockCount; P.MinimumRockDiameter = MinimumRockDiameter; P.MaximumRockDiameter = MaximumRockDiameter;
    P.FloorZ = FloorZ; P.CeilingZ = CeilingZ;
    P.MeshScaleOverrides = MeshScaleOverrides;
    P.bAllowAutomaticRockShrink = bAllowAutomaticRockShrink;
    for (UStaticMesh* Mesh : RockMeshes) P.Meshes.Add(Mesh);
    for (UStaticMesh* Mesh : WallMeshes) P.WallMeshes.Add(Mesh);
    FString Reason;
    WHCaveCorridor::Generate(State, P, LayoutSeed, Reason);

    if (!State.bReady) UE_LOG(LogTemp, Error, TEXT("[열린 복도] %s: %s"), *Room->GetName(), *Reason);
}

void UWHCaveCorridorComponent::RestoreInheritedDecor()
{
    for (const auto& Pair : InheritedStates)
        if (UPrimitiveComponent* Primitive = Pair.Key.Get())
        {
            Primitive->SetVisibility(Pair.Value.bVisible);
            Primitive->SetHiddenInGame(Pair.Value.bHiddenInGame);
            Primitive->SetCollisionEnabled(Pair.Value.Collision);
        }
    InheritedStates.Reset();
}

void UWHCaveCorridorComponent::UpdateInheritedDecor()
{
    RestoreInheritedDecor();
    TArray<UPrimitiveComponent*> Parts; GetOwner()->GetComponents(Parts);
    for (UPrimitiveComponent* Primitive : Parts)
        if (HideInheritedComponents.Contains(Primitive->GetFName()) && !Primitive->ComponentHasTag(CaveCorridorGeneratedTag))
        {
            InheritedStates.Add(Primitive, {Primitive->IsVisible(), bool(Primitive->bHiddenInGame), Primitive->GetCollisionEnabled()});
            Primitive->SetVisibility(false); Primitive->SetHiddenInGame(true); Primitive->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        }
}

void UWHCaveCorridorComponent::OnRep_State() { Build(); }

TArray<FVector> UWHCaveCorridorComponent::GetMainRouteWorldPoints() const
{
    TArray<FVector> Result;
    if (State.bReady && !State.Paths.IsEmpty())
        for (const FVector& V : State.Paths[0].Points) Result.Add(GetComponentTransform().TransformPosition(V + FVector(0, 0, State.FloorZ)));
    return Result;
}

void UWHCaveCorridorComponent::Build()
{
    if (bBuilding || !GetOwner() || IsTemplate()) return;
    TGuardValue<bool> Guard(bBuilding, true);
    UpdateInheritedDecor();
    AActor* Owner = GetOwner();
    TArray<UStaticMeshComponent*> OldMeshes;
    TArray<UPointLightComponent*> OldLights;
    TArray<UActorComponent*> AllParts; Owner->GetComponents(AllParts);
    for (UActorComponent* Part : AllParts)
        if (Part->ComponentHasTag(CaveCorridorGeneratedTag))
        {
            if (auto* Mesh = Cast<UStaticMeshComponent>(Part)) { Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision); OldMeshes.Add(Mesh); }
            if (auto* Light = Cast<UPointLightComponent>(Part)) { Light->SetVisibility(false); OldLights.Add(Light); }
        }
    int32 Used = 0;
    if (State.bReady)
        for (const FWHCaveCorridorRockStruct& Rock : State.Rocks)
        {
            UStaticMeshComponent* Part = nullptr;
            // 이전 ISM을 재사용하지 않는다. 기존 생성물은 아래에서 정리한다.
            while (Used < OldMeshes.Num() && OldMeshes[Used]->IsA(UInstancedStaticMeshComponent::StaticClass()))
            { UStaticMeshComponent* Old = OldMeshes[Used]; Owner->RemoveInstanceComponent(Old); Old->DestroyComponent(); OldMeshes.RemoveAt(Used); }
            if (OldMeshes.IsValidIndex(Used)) Part = OldMeshes[Used];
            else
            {
                Part = NewObject<UStaticMeshComponent>(Owner, NAME_None, RF_Transient);
                Part->ComponentTags.Add(CaveCorridorGeneratedTag); Owner->AddInstanceComponent(Part);
                Part->CreationMethod = EComponentCreationMethod::UserConstructionScript;
                Part->SetupAttachment(this); Part->RegisterComponent();
            }
            ++Used;
            Part->AttachToComponent(this, FAttachmentTransformRules::KeepRelativeTransform);
            Part->SetCanEverAffectNavigation(false);
            Part->SetStaticMesh(Rock.Mesh); Part->SetRelativeTransform(Rock.Transform);
            Part->SetVisibility(true); Part->SetHiddenInGame(false);
            Part->SetGenerateOverlapEvents(false); Part->SetCollisionProfileName(TEXT("BlockAll"));
            // 별도 투명 벽 없이 원래 바위 메시의 충돌을 그대로 쓴다.
            Part->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
            Part->SetCanEverAffectNavigation(!GetWorld()->IsGameWorld() || Owner->HasAuthority());
        }
    while (OldMeshes.Num() > Used)
    { UStaticMeshComponent* Part = OldMeshes.Pop(); Owner->RemoveInstanceComponent(Part); Part->DestroyComponent(); }
    for (int32 Index = 0; Index < 4; ++Index)
    {
        UPointLightComponent* Light;
        if (OldLights.IsValidIndex(Index)) Light = OldLights[Index];
        else
        {
            Light = NewObject<UPointLightComponent>(Owner, NAME_None, RF_Transient);
            Light->ComponentTags.Add(CaveCorridorGeneratedTag); Owner->AddInstanceComponent(Light);
            Light->CreationMethod = EComponentCreationMethod::UserConstructionScript;
            Light->SetupAttachment(this); Light->SetMobility(EComponentMobility::Movable); Light->RegisterComponent();
        }
        Light->AttachToComponent(this, FAttachmentTransformRules::KeepRelativeTransform);
        Light->SetRelativeLocation(FVector(State.Depth * (Index & 1 ? 0.72f : 0.28f), State.Width * (Index & 2 ? 0.22f : -0.22f), State.FloorZ + 700.f));
        Light->SetIntensityUnits(ELightUnits::Candelas); Light->SetIntensity(FMath::Max(0.f, FillLightIntensity));
        Light->SetAttenuationRadius(FMath::Max(State.Width, State.Depth)); Light->SetCastShadows(false);
        Light->SetLightColor(FLinearColor(1.f, 0.86f, 0.7f));
        Light->SetVisibility(State.bReady && FillLightIntensity > 0 && GetNetMode() != NM_DedicatedServer);
    }
}
