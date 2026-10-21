#pragma once
#include "CoreMinimal.h"
#include "WHCaveCorridorLayout.generated.h"
class UStaticMesh;

USTRUCT(BlueprintType)
struct PROJECTWH_API FWHCaveCorridorMeshScaleStruct
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Visual")
    TObjectPtr<UStaticMesh> Mesh = nullptr;

    // 기존 BP에 저장된 단일 배율을 읽기 위한 값.
    // Details에는 표시하지 않는다.
    UPROPERTY()
    float ScaleMultiplier = 1.f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Visual", meta=(DisplayName="Scale Multiplier"))
    FVector Scale3D = FVector::OneVector;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Visual")
    FRotator RotationOffset = FRotator::ZeroRotator;

    // 바위 배치 방향 기준 이동량(cm).
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Visual")
    FVector Offset = FVector::ZeroVector;

    void PostSerialize(const FArchive& Archive)
    {
        if (Archive.IsLoading() && ScaleMultiplier != 1.f)
        {
            Scale3D *= ScaleMultiplier;
            ScaleMultiplier = 1.f;
        }
    }
};

template<>
struct TStructOpsTypeTraits<FWHCaveCorridorMeshScaleStruct>
    : TStructOpsTypeTraitsBase2<FWHCaveCorridorMeshScaleStruct>
{
    enum { WithPostSerialize = true };
};

UENUM(BlueprintType)
enum class EWHCaveCorridorStyleType : uint8 { Random, CurvedRocks, MixedObstacles };
USTRUCT()
struct PROJECTWH_API FWHCaveCorridorPathStruct
{
    GENERATED_BODY()
    UPROPERTY() TArray<FVector> Points;
};
USTRUCT()
struct PROJECTWH_API FWHCaveCorridorRockStruct
{
    GENERATED_BODY()
    UPROPERTY() TObjectPtr<UStaticMesh> Mesh;
    UPROPERTY() FTransform Transform;
    UPROPERTY() FVector Center = FVector::ZeroVector;
    UPROPERTY() float Radius = 0.f;
    UPROPERTY() FVector2D HalfFootprint = FVector2D::ZeroVector;
    UPROPERTY() float Yaw = 0.f;
};
// 실제 배치된 큰 바위만 복제한다. 격자는 연결 검사에만 사용하며 메시로 채우지 않는다.
USTRUCT()
struct PROJECTWH_API FWHCaveCorridorStateStruct
{
    GENERATED_BODY()
    UPROPERTY() bool bReady = false;
    UPROPERTY() int32 Seed = 0;
    UPROPERTY() EWHCaveCorridorStyleType Style = EWHCaveCorridorStyleType::CurvedRocks;
    UPROPERTY() int32 Columns = 0;
    UPROPERTY() int32 Rows = 0;
    UPROPERTY() float Depth = 4500.f;
    UPROPERTY() float Width = 4500.f;
    UPROPERTY() float PassageWidth = 500.f;
    UPROPERTY() float FloorZ = -100.f;
    // 연결 검사 전용 격자. 클라이언트는 확정된 바위와 경로만 받는다.
    UPROPERTY(NotReplicated) TArray<uint8> Cells;
    UPROPERTY() TArray<FWHCaveCorridorPathStruct> Paths;
    UPROPERTY() TArray<FWHCaveCorridorRockStruct> Rocks;
};
struct PROJECTWH_API FWHCaveCorridorSettingsStruct
{
    float Depth = 4500.f, Width = 4500.f, PassageWidth = 500.f;
    float BendAmount = 1500.f, DoorClearance = 500.f, Openness = 0.5f;
    float FloorZ = -100.f, CeilingZ = 2250.f;
    int32 MaxRockCount = 20;
    float MinimumRockDiameter = 500.f, MaximumRockDiameter = 1500.f;
    EWHCaveCorridorStyleType Style = EWHCaveCorridorStyleType::Random;
    TArray<UStaticMesh*> Meshes;
    TArray<UStaticMesh*> WallMeshes;
    TArray<FWHCaveCorridorMeshScaleStruct> MeshScaleOverrides;
    bool bAllowAutomaticRockShrink = true;
};
namespace WHCaveCorridor
{
    PROJECTWH_API bool Generate(FWHCaveCorridorStateStruct& Out, const FWHCaveCorridorSettingsStruct& Settings, int32 Seed, FString& Reason);
    PROJECTWH_API FVector CellCenter(const FWHCaveCorridorStateStruct& State, int32 Column, int32 Row);
    PROJECTWH_API float DistanceToRoutes(const FWHCaveCorridorStateStruct& State, const FVector& Point);
    PROJECTWH_API bool AllDoorsConnected(const FWHCaveCorridorStateStruct& State);
    PROJECTWH_API bool HasRockClearance(const FWHCaveCorridorStateStruct& State, const FWHCaveCorridorRockStruct& Rock, float Clearance);
}
