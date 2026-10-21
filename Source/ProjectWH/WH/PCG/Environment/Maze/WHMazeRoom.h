#pragma once

#include "CoreMinimal.h"
#include "Rooms/DungeonRoomBase.h"
#include "WHMazeGrid.h"
#include "WHMazeRoom.generated.h"

class UArrowComponent;
class UInstancedStaticMeshComponent;
class UMaterialInterface;
class UPointLightComponent;
class UStaticMesh;
class UStaticMeshComponent;
class UWHRoomComponent;
class UWHRoomSpotComponent;
class UWHMazeKitDataAsset;

// 확정한 통로와 충돌 치수를 한 번에 복제한다. 클라이언트는 미로를 다시 추첨하지 않는다.
USTRUCT()
struct PROJECTWH_API FWHMazeRoomStateStruct
{
    GENERATED_BODY()

    UPROPERTY()
    bool bReady = false;

    UPROPERTY()
    int32 Seed = 0;

    UPROPERTY()
    TObjectPtr<UWHMazeKitDataAsset> Kit;

    UPROPERTY()
    FWHMazeGridStruct Grid;

    UPROPERTY()
    float Depth = 4500.f;

    UPROPERTY()
    float Width = 4500.f;

    UPROPERTY()
    float WallThickness = 100.f;

    UPROPERTY()
    float WallHeight = 800.f;

    UPROPERTY()
    float DoorHeight = 400.f;

    UPROPERTY()
    bool bCeiling = true;

    UPROPERTY()
    uint8 ExitMask = 0;
};

// 기존 방 배치기를 그대로 사용하는 독립된 미로 방이다. 함정과 콘텐츠는 생성하지 않는다.
UCLASS(Blueprintable)
class PROJECTWH_API AWHMazeRoom : public ADungeonRoomBase
{
    GENERATED_BODY()

public:
    AWHMazeRoom();
    virtual void OnConstruction(const FTransform& Transform) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

    UFUNCTION(CallInEditor, Category = "WH|Maze|Preview")
    void NewPreview();

    UFUNCTION(BlueprintPure, Category = "WH|Maze")
    int32 GetLayoutSeed() const { return MazeState.bReady ? MazeState.Seed : PreviewSeed; }

    UFUNCTION(BlueprintPure, Category = "WH|Maze")
    FVector GetCellWorldLocation(int32 Column, int32 Row) const;

    UFUNCTION(BlueprintPure, Category = "WH|Maze")
    int32 GetSolutionCellCount() const;

    const FWHMazeGridStruct& GetMazeGrid() const { return MazeState.Grid; }

protected:
    virtual void BeginPlay() override;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Maze")
    TObjectPtr<UWHRoomComponent> RoomGameplay;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Maze")
    TObjectPtr<UStaticMeshComponent> MazeFloor;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Maze")
    TObjectPtr<UStaticMeshComponent> MazeCeiling;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Maze")
    TObjectPtr<UInstancedStaticMeshComponent> MazeWallCollision;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Maze")
    TObjectPtr<UInstancedStaticMeshComponent> MazeWallVisuals;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Maze")
    TObjectPtr<UWHRoomSpotComponent> EntranceMarker;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Maze")
    TArray<TObjectPtr<UWHRoomSpotComponent>> AdditionalPlayerSpots;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Maze")
    TObjectPtr<UArrowComponent> GoalMarker;

    UPROPERTY(VisibleAnywhere, Category = "WH|Maze")
    TArray<TObjectPtr<UPointLightComponent>> RoomLights;

    // 홀수로 보정하여 방 중앙의 출입구와 가운데 셀을 맞춘다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Maze|Layout", meta = (ClampMin = "3", ClampMax = "31"))
    int32 GridColumns = 9;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Maze|Layout", meta = (ClampMin = "3", ClampMax = "31"))
    int32 GridRows = 9;

    // -1이면 서버가 생성할 때 새 값을 선택한다. 고정하면 같은 배치를 재현한다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Maze|Layout", meta = (ClampMin = "-1"))
    int32 Seed = -1;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Maze|Preview")
    int32 PreviewSeed = 1337;

    // 시도 횟수 안에서 이 길이를 목표로 고른다. 실패해도 연결된 최장 후보를 사용한다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Maze|Layout", meta = (ClampMin = "0", ClampMax = "961"))
    int32 MinimumSolutionCells = 25;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Maze|Layout", meta = (ClampMin = "1", ClampMax = "128"))
    int32 GenerationAttempts = 32;

    // 0이면 순환 없는 미로. 높이면 막힌 벽 일부를 열어 순환로와 지름길을 추가한다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Maze|Layout", meta = (ClampMin = "0.0", ClampMax = "1.0"))
    float LoopChance = 0.02f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Maze|Geometry", meta = (ClampMin = "10.0", EditCondition = "MazeKit == nullptr"))
    float WallThickness = 100.f;

    // 방 전체의 RoomDimensions.Height는 유지하고 내부 천장 높이만 정한다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Maze|Geometry", meta = (ClampMin = "250.0", EditCondition = "MazeKit == nullptr"))
    float InteriorHeight = 800.f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Maze|Geometry", meta = (ClampMin = "200.0", EditCondition = "MazeKit == nullptr"))
    float DoorOpeningHeight = 400.f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Maze|Geometry")
    bool bEnableCeiling = true;

    // 에디터에서 위에서 미로를 볼 수 있도록 기본값은 숨김이다. 게임에서는 표시한다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Maze|Preview")
    bool bShowCeilingInEditor = false;

    // 지정하면 치수는 키트가 결정한다. 방 크기는 칸 크기 × 홀수 칸 수와 일치해야 한다.
    // 비우면 구조 확인용 기본 상자를 사용한다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Maze|Appearance")
    TObjectPtr<UWHMazeKitDataAsset> MazeKit;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Maze|Appearance")
    TObjectPtr<UMaterialInterface> WallMaterial;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Maze|Appearance")
    TObjectPtr<UMaterialInterface> FloorMaterial;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Maze|Appearance")
    TObjectPtr<UMaterialInterface> CeilingMaterial;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Maze|Lighting")
    bool bEnableRoomLights = true;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Maze|Lighting", meta = (ClampMin = "0.0"))
    float RoomLightIntensity = 2500.f;

    // 게임 조명은 통로 안에 배치하고 그림자를 켠다. 반경만 줄여서는 벽 투과를 막을 수 없다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Maze|Lighting", meta = (ClampMin = "100", ClampMax = "1500"))
    float CorridorLightRadius = 600.f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Maze|Lighting", meta = (ClampMin = "0", ClampMax = "4"))
    int32 ActiveLightCount = 4;

    // 에디터 구조 확인용 넓은 조명이다. 실제 플레이에는 적용하지 않는다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Maze|Preview")
    bool bOverviewLightingInEditor = true;

private:
    UFUNCTION()
    void OnRep_MazeState();

    UPROPERTY(ReplicatedUsing = OnRep_MazeState)
    FWHMazeRoomStateStruct MazeState;

    FWHMazeRoomStateStruct MakeState(int32 LayoutSeed) const;
    void BuildGeometry();

    // 다시 구성할 때 재사용한다. 컴포넌트 태그로도 찾아 에디터 재생성 때 중복을 막는다.
    UPROPERTY(Transient)
    TArray<TObjectPtr<UInstancedStaticMeshComponent>> KitVisualComponents;
};
