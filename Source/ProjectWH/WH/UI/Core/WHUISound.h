#pragma once

#include "CoreMinimal.h"

class UButton;
class USoundBase;

/** C++로 만드는 UI 버튼·창의 소리 (소리 에셋은 UWHUISettings "Sound") */
namespace WHUISound
{
	/** 버튼을 누를 때 Sound가 나게 한다 (버튼 스타일 Pressed Sound). Sound가 없으면 설정의 ButtonClickSound */
	void ApplyClickSound(UButton* Button, USoundBase* Sound = nullptr);
}
