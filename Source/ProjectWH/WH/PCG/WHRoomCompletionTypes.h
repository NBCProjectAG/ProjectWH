#pragma once

#include "CoreMinimal.h"
#include "WHRoomCompletionTypes.generated.h"

/** 방이 끝난 이유. 포기/시간 종료는 문 진행에는 사용하지만 성공 보상에는 포함하지 않는다. */
UENUM(BlueprintType)
enum class EWHRoomCompletionResultType : uint8
{
	None,
	Success,
	GiveUp,
	TimedOut
};
