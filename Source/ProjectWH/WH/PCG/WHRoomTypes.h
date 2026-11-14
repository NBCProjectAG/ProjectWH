#pragma once

#include "CoreMinimal.h"
#include "WHRoomTypes.generated.h"

/**
 * 방 종류. 방 BP의 UWHRoomComponent에 정하는 그 방 고유의 값 (지도 아이콘·포탈 모양·다음 방 아이콘도 이 값).
 * 상인·상자는 방 안에 스폰되는 액터일 뿐이라 종류가 아니다.
 */
UENUM(BlueprintType)
enum class EWHRoomType : uint8
{
	Start,		// 층 첫 방 (1층은 원소 선택)
	Normal,		// 일반방 (몬스터)
	Boss,
	Bonfire,	// 포탈방 (층 마지막, 다음 층으로)
	Gimmick,	// 기믹방
	Rest		// 휴식방
};
