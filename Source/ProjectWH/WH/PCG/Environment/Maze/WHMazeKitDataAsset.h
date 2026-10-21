#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "WHMazeKitDataAsset.generated.h"

class UStaticMesh;

// 외형 메시의 규격은 고정한다. 방이 메시 크기를 자동으로 늘리지는 않는다.
UCLASS(BlueprintType)
class PROJECTWH_API UWHMazeKitDataAsset : public UDataAsset
{
    GENERATED_BODY()

public:
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dimensions", meta = (ClampMin = "200"))
    float CellSize = 500.f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dimensions", meta = (ClampMin = "10"))
    float PostSize = 100.f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dimensions", meta = (ClampMin = "250"))
    float WallHeight = 800.f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dimensions", meta = (ClampMin = "200"))
    float DoorHeight = 400.f;

    // 메시 바운드의 전체 크기: PostSize, PostSize, WallHeight.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Meshes")
    TArray<TObjectPtr<UStaticMesh>> Posts;

    // 길이 +X, 두께 Y, 높이 Z. 길이는 CellSize - PostSize.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Meshes")
    TArray<TObjectPtr<UStaticMesh>> Segments;

    // 외곽 꼭짓점을 방 안으로 넣기 때문에 끝 칸에는 반 두께만큼 짧은 부품이 필요하다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Meshes")
    TArray<TObjectPtr<UStaticMesh>> BoundarySegments;

    // 출입구 위 가로대. 길이 CellSize - PostSize, 높이 WallHeight - DoorHeight.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Meshes")
    TArray<TObjectPtr<UStaticMesh>> Lintels;

    // 메시 바운드 검사 허용 오차(cm). 연결면 모양 자체는 아트 규격을 맞춰야 한다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Validation", meta = (ClampMin = "0.1", ClampMax = "10"))
    float BoundsTolerance = 1.f;

    bool ValidateKit(FString& OutReason) const;
};
