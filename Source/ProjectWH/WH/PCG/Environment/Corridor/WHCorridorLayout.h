#pragma once

#include "CoreMinimal.h"
#include "Rooms/Enum/DungeonRoomSideType.h"
#include "WHCorridorLayout.generated.h"

USTRUCT()
struct PROJECTWH_API FWHCorridorWallStruct
{
    GENERATED_BODY()

    UPROPERTY()
    TArray<FVector> Points;

    // 중심선마다 폭을 달리해 끝이 가늘고 몸통이 두꺼운 암벽 덩어리를 만든다.
    UPROPERTY()
    TArray<float> HalfWidths;
};

USTRUCT()
struct PROJECTWH_API FWHCorridorPathStruct
{
    GENERATED_BODY()

    UPROPERTY()
    EDungeonRoomSideType ExitSide = EDungeonRoomSideType::Front;

    UPROPERTY()
    TArray<FVector> Points;
};

// 서버가 확정한 곡선과 연결 경로를 복제한다. 클라이언트는 배치를 재추첨하지 않는다.
USTRUCT()
struct PROJECTWH_API FWHCorridorStateStruct
{
    GENERATED_BODY()

    UPROPERTY()
    bool bReady = false;

    UPROPERTY()
    int32 Seed = 0;

    UPROPERTY()
    float Depth = 4500.f;

    UPROPERTY()
    float Width = 4500.f;

    UPROPERTY()
    float WallHeight = 850.f;

    UPROPERTY()
    float WallThickness = 700.f;

    UPROPERTY()
    float OuterThickness = 140.f;

    UPROPERTY()
    float PassageWidth = 500.f;

    UPROPERTY()
    float DoorWidth = 400.f;

    UPROPERTY()
    float DoorHeight = 400.f;

    UPROPERTY()
    bool bCeiling = true;

    UPROPERTY()
    uint8 ExitMask = 0;

    UPROPERTY()
    TArray<FWHCorridorWallStruct> Walls;

    UPROPERTY()
    TArray<FWHCorridorPathStruct> Paths;
};

struct PROJECTWH_API FWHCorridorSettingsStruct
{
    float Depth = 4500.f;
    float Width = 4500.f;
    float WallHeight = 850.f;
    float WallThickness = 700.f;
    float PassageWidth = 600.f;
    float TurnReach = 1.f;
    float CurveBend = 900.f;
    float DiagonalSlant = 220.f;
    int32 DividerCount = 2;
    int32 Attempts = 12;
    uint8 ExitMask = 3;
    bool bCeiling = true;
};

namespace WHCorridor
{
    PROJECTWH_API float WallRadius(const FWHCorridorStateStruct& State,
        const FWHCorridorWallStruct& Wall, int32 PointIndex);
    PROJECTWH_API bool Generate(FWHCorridorStateStruct& OutState, const FWHCorridorSettingsStruct& Settings,
        int32 Seed, FString& OutReason);
    PROJECTWH_API float DistanceToWalls(const FWHCorridorStateStruct& State, const FVector& Point);
    PROJECTWH_API bool HasWallClearance(const FWHCorridorStateStruct& State, const FVector& Start,
        const FVector& End, float Radius);
    PROJECTWH_API void MakeFrameTransforms(const FWHCorridorStateStruct& State, TArray<FTransform>& OutTransforms);
}
