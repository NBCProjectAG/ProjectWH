// WHRelicDragDropOperation.h

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/DragDropOperation.h"
#include "WHRelicDragDropOperation.generated.h"

class UWHRelicComponent;

// 유물 전용 드래그 데이터.
// 일반 아이템의 GridInventory 드래그와 구분합니다.
UCLASS()
class PROJECTWH_API UWHRelicDragDropOperation : public UDragDropOperation
{
	GENERATED_BODY()

public:
	UPROPERTY(Transient)
	TObjectPtr<UWHRelicComponent> SourceRelicComponent;

	UPROPERTY(Transient)
	FGuid RelicInstanceId;
};