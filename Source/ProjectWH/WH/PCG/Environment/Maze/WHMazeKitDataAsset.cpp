#include "WHMazeKitDataAsset.h"

#include "Engine/StaticMesh.h"

bool UWHMazeKitDataAsset::ValidateKit(FString& OutReason) const
{
    if (!FMath::IsFinite(CellSize) || !FMath::IsFinite(PostSize) || !FMath::IsFinite(WallHeight)
        || !FMath::IsFinite(DoorHeight) || !FMath::IsFinite(BoundsTolerance)
        || CellSize < 200.f || PostSize < 10.f || PostSize > CellSize * 0.3f
        || WallHeight < 250.f || DoorHeight < 200.f || DoorHeight >= WallHeight)
    {
        OutReason = TEXT("칸 크기, 기둥 두께, 벽 높이 또는 출입구 높이가 유효하지 않습니다.");
        return false;
    }
    const auto Check = [&](const TArray<TObjectPtr<UStaticMesh>>& Meshes, const FVector& Size, const TCHAR* Part)
    {
        if (Meshes.IsEmpty())
        {
            OutReason = FString::Printf(TEXT("%s 메시 목록이 비어 있습니다."), Part);
            return false;
        }
        for (const UStaticMesh* Mesh : Meshes)
        {
            if (!Mesh || !(Mesh->GetBounds().BoxExtent * 2.0).Equals(Size, FMath::Clamp(BoundsTolerance, 0.1f, 10.f)))
            {
                OutReason = FString::Printf(TEXT("%s: %s의 바운드가 규격 %s cm와 다릅니다. 자동 확대하지 않습니다."),
                    Part, *GetNameSafe(Mesh), *Size.ToString());
                return false;
            }
        }
        return true;
    };
    return Check(Posts, FVector(PostSize, PostSize, WallHeight), TEXT("기둥"))
        && Check(Segments, FVector(CellSize - PostSize, PostSize, WallHeight), TEXT("벽 조각"))
        && Check(BoundarySegments, FVector(CellSize - PostSize * 1.5f, PostSize, WallHeight), TEXT("끝 벽 조각"))
        && Check(Lintels, FVector(CellSize - PostSize, PostSize, WallHeight - DoorHeight), TEXT("출입구 가로대"));
}
