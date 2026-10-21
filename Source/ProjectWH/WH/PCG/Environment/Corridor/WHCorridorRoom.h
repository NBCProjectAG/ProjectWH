#pragma once

#include "CoreMinimal.h"
#include "Rooms/DungeonRoomBase.h"
#include "WHCorridorLayout.h"
#include "WHCorridorRoom.generated.h"

class UArrowComponent;
class UInstancedStaticMeshComponent;
class UMaterialInterface;
class UPointLightComponent;
class UStaticMesh;
class UStaticMeshComponent;
class UWHRoomComponent;
class UWHRoomSpotComponent;

USTRUCT(BlueprintType)
struct PROJECTWH_API FWHCorridorRockVariantStruct
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rock")
    TObjectPtr<UStaticMesh> Mesh;

    // 메시별 고정 외형 치수다. 곡선 길이에 맞춰 늘리거나 메시를 휘게 하지 않는다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rock")
    FVector Scale = FVector::OneVector;
};

// 미로와 독립된 동굴 복도방. 출구 쪽으로 전진하는 곡선 양옆에 암벽 덩어리를 만든다.
UCLASS(Blueprintable)
class PROJECTWH_API AWHCorridorRoom : public ADungeonRoomBase
{
    GENERATED_BODY()

public:
    AWHCorridorRoom();
    virtual void OnConstruction(const FTransform& Transform) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

    UFUNCTION(CallInEditor, Category = "WH|Corridor|Preview")
    void NewPreview();

    UFUNCTION(BlueprintPure, Category = "WH|Corridor")
    int32 GetLayoutSeed() const { return CorridorState.Seed; }

    UFUNCTION(BlueprintPure, Category = "WH|Corridor")
    float GetWalkingDistance() const;

    UFUNCTION(BlueprintPure, Category = "WH|Corridor")
    TArray<FVector> GetMainRouteWorldPoints() const;

    const FWHCorridorStateStruct& GetCorridorState() const { return CorridorState; }

protected:
    virtual void BeginPlay() override;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Corridor")
    TObjectPtr<UWHRoomComponent> RoomGameplay;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Corridor")
    TObjectPtr<UStaticMeshComponent> CorridorFloor;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Corridor")
    TObjectPtr<UStaticMeshComponent> CorridorCeiling;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Corridor")
    TObjectPtr<UInstancedStaticMeshComponent> WallCollision;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Corridor")
    TObjectPtr<UInstancedStaticMeshComponent> JointCollision;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Corridor")
    TObjectPtr<UInstancedStaticMeshComponent> WallCoreVisuals;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Corridor")
    TObjectPtr<UInstancedStaticMeshComponent> JointCoreVisuals;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Corridor")
    TObjectPtr<UInstancedStaticMeshComponent> RockVisuals;

    UPROPERTY(VisibleAnywhere, Category = "WH|Corridor")
    TArray<TObjectPtr<UWHRoomSpotComponent>> PlayerSpots;

    UPROPERTY(VisibleAnywhere, Category = "WH|Corridor")
    TObjectPtr<UArrowComponent> GoalMarker;

    UPROPERTY(VisibleAnywhere, Category = "WH|Corridor")
    TArray<TObjectPtr<UPointLightComponent>> FillLights;

    UPROPERTY(VisibleAnywhere, Category = "WH|Corridor")
    TArray<TObjectPtr<UPointLightComponent>> DetailLights;

    // -1이면 서버가 방을 생성할 때 새 배치를 만든다. 0 이상이면 같은 배치를 재현한다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Corridor|Layout", meta = (ClampMin = "-1"))
    int32 Seed = -1;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Corridor|Preview")
    int32 PreviewSeed = 1337;

    // 좌우로 굽는 횟수다. 왕복 레인이나 칸막이 개수가 아니다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Corridor|Layout", meta = (DisplayName = "Bend Count", ClampMin = "1", ClampMax = "16"))
    int32 BendCount = 2;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Corridor|Layout", meta = (ClampMin = "200"))
    float MinimumPassageWidth = 600.f;

    // 좌우 굽이의 도달 비율. 출구 방향 진행은 항상 유지한다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Corridor|Layout", meta = (ClampMin = "0.5", ClampMax = "1.0"))
    float TurnReach = 1.f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Corridor|Layout", meta = (ClampMin = "0", ClampMax = "1000"))
    float CurveBend = 900.f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Corridor|Layout", meta = (ClampMin = "0", ClampMax = "1000"))
    float DiagonalSlant = 220.f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Corridor|Layout", meta = (ClampMin = "1", ClampMax = "32"))
    int32 GenerationAttempts = 12;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Corridor|Geometry", meta = (ClampMin = "100"))
    float WallThickness = 700.f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Corridor|Geometry", meta = (ClampMin = "400"))
    float InteriorHeight = 850.f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Corridor|Geometry")
    bool bEnableCeiling = true;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Corridor|Preview")
    bool bShowCeilingInEditor = false;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Corridor|Appearance")
    TArray<FWHCorridorRockVariantStruct> RockVariants;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Corridor|Appearance", meta = (ClampMin = "60", ClampMax = "300"))
    float RockSpacing = 140.f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Corridor|Appearance")
    TObjectPtr<UMaterialInterface> WallMaterial;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Corridor|Appearance")
    TObjectPtr<UMaterialInterface> FloorMaterial;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Corridor|Appearance")
    TObjectPtr<UMaterialInterface> CeilingMaterial;

    // 칸델라(cd) 기준. 일반 방의 기본 가시성을 위한 보조광이며 굽이의 그림자 조명과 구분한다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Corridor|Lighting", meta = (ClampMin = "0"))
    float BaseLightIntensity = 2500.f;

    // 칸델라(cd) 기준. 굽이에서 그림자를 만드는 조명이다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Corridor|Lighting", meta = (ClampMin = "0"))
    float DetailLightIntensity = 3500.f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Corridor|Lighting", meta = (ClampMin = "0", ClampMax = "4"))
    int32 ShadowLightCount = 4;

private:
    UFUNCTION()
    void OnRep_CorridorState();

    UPROPERTY(Transient, ReplicatedUsing = OnRep_CorridorState)
    FWHCorridorStateStruct CorridorState;

    UPROPERTY(Transient)
    TArray<TObjectPtr<UInstancedStaticMeshComponent>> RockVisualComponents;

    FWHCorridorStateStruct MakeState(int32 LayoutSeed) const;
    bool ValidateAppearance(const FWHCorridorStateStruct& State, FString& OutReason) const;
    void BuildGeometry();
};
