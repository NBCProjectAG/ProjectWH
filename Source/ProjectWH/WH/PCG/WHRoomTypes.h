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
	Start UMETA(ToolTip = "층의 시작 방. 1층 원소 선택은 별도 런 진행 단계에서 처리한다."),
	Normal UMETA(ToolTip = "일반 방. 몬스터 전투 등에 사용하며 클리어 조건은 방 설정에 따른다."),
	Boss UMETA(ToolTip = "보스 방. 보스 전투와 클리어 조건은 방 설정에 따른다."),
	Bonfire UMETA(ToolTip = "층의 마지막 화톳불 방. 입장하면 층 종료 진행을 시작한다."),
	Gimmick UMETA(ToolTip = "기믹 방. 기믹 내용과 클리어 조건은 방 설정에 따른다."),
	Rest UMETA(ToolTip = "휴식 방. 회복 기능은 방에 배치한 요소에서 제공한다.")
};
