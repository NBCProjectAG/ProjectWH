#pragma once

#include "CoreMinimal.h"

/** One square room per cell. Coordinates refer to room centers, not their Back-edge actor origins. */
class FDungeonPlacementGrid
{
public:
	void Initialize(const FTransform& StartTransform, double InCellSize)
	{
		Reset();
		CellSize = InCellSize;
		Origin = FTransform(StartTransform.GetRotation(),
			StartTransform.TransformPosition(FVector(CellSize * 0.5, 0.0, 0.0)));
	}

	void Reset()
	{
		OccupiedCells.Reset();
		CellSize = 0.0;
		Origin = FTransform::Identity;
	}

	bool TryGetCell(const FTransform& RoomTransform, FIntPoint& OutCell) const
	{
		constexpr double PositionTolerance = 0.1; // uu, only floating-point drift; never round an off-grid room into a cell.
		if (!FMath::IsFinite(CellSize) || CellSize <= 0.0 || RoomTransform.ContainsNaN()
			|| !RoomTransform.GetScale3D().Equals(FVector::OneVector))
		{
			return false;
		}

		const FQuat LocalRotation = Origin.GetRotation().Inverse() * RoomTransform.GetRotation();
		const FVector Forward = LocalRotation.GetForwardVector();
		const FVector Up = LocalRotation.GetUpVector();
		const bool bAlongX = FMath::IsNearlyEqual(FMath::Abs(Forward.X), 1.0, 1.e-4) && FMath::IsNearlyZero(Forward.Y, 1.e-4);
		const bool bAlongY = FMath::IsNearlyEqual(FMath::Abs(Forward.Y), 1.0, 1.e-4) && FMath::IsNearlyZero(Forward.X, 1.e-4);
		if (!Up.Equals(FVector::UpVector, 1.e-4) || (!bAlongX && !bAlongY))
		{
			return false;
		}

		const FVector Center = RoomTransform.TransformPosition(FVector(CellSize * 0.5, 0.0, 0.0));
		const FVector LocalCenter = Origin.InverseTransformPosition(Center);
		const double X = LocalCenter.X / CellSize;
		const double Y = LocalCenter.Y / CellSize;
		if (FMath::Abs(X) > MAX_int32 - 1.0 || FMath::Abs(Y) > MAX_int32 - 1.0)
		{
			return false;
		}
		const FIntPoint Cell(FMath::RoundToInt(X), FMath::RoundToInt(Y));
		if (!LocalCenter.Equals(FVector(Cell.X * CellSize, Cell.Y * CellSize, 0.0), PositionTolerance))
		{
			return false;
		}
		OutCell = Cell;
		return true;
	}

	bool TryReserve(const FTransform& RoomTransform, FIntPoint& OutCell)
	{
		if (!TryGetCell(RoomTransform, OutCell) || OccupiedCells.Contains(OutCell))
		{
			return false;
		}
		OccupiedCells.Add(OutCell);
		return true;
	}

	void Release(const FIntPoint& Cell) { OccupiedCells.Remove(Cell); }
	int32 Num() const { return OccupiedCells.Num(); }

private:
	FTransform Origin = FTransform::Identity;
	double CellSize = 0.0;
	TSet<FIntPoint> OccupiedCells;
};
