#pragma once

#include "CoreMinimal.h"
#include "WHMazeGrid.generated.h"

// 방향 비트: +X, +Y, -X, -Y. 외부 출입구는 방의 ExitSides가 담당한다.
USTRUCT()
struct PROJECTWH_API FWHMazeGridStruct
{
    GENERATED_BODY()

    UPROPERTY()
    int32 Columns = 0;

    UPROPERTY()
    int32 Rows = 0;

    UPROPERTY()
    TArray<uint8> Passages;

    bool IsValid() const;
    int32 Index(int32 X, int32 Y) const { return X + Y * Columns; }
    bool IsOpen(int32 Cell, int32 Direction) const;
};

namespace WHMaze
{
    PROJECTWH_API bool Generate(FWHMazeGridStruct& OutGrid, int32 Columns, int32 Rows,
        int32 Seed, int32 MinimumSolutionCells, int32 Attempts, float LoopChance);

    PROJECTWH_API TArray<int32> FindPath(const FWHMazeGridStruct& Grid, int32 Start, int32 Goal);
    PROJECTWH_API bool IsConnected(const FWHMazeGridStruct& Grid);
}
