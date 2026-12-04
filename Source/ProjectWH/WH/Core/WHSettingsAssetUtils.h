#pragma once

#include "CoreMinimal.h"

/**
 * 설정(UDeveloperSettings) CDO가 불러와 붙잡아 두는 에셋용.
 * 패키지 게임에서 설정 CDO는 GC 대상 밖(Disregard for GC)이라, 거기서 가리키는 에셋이 루트에 없으면
 * GC 검증에서 크래시가 나고(Development), 검증이 없는 Shipping에선 에셋이 지워져 빈 포인터가 된다.
 * 에디터는 CDO가 GC 대상 안이라 필요 없다 (루트에 올리면 에셋 삭제·리로드를 막는다).
 */
template <typename T>
T* WHKeepSettingsAsset(T* Asset)
{
	if (Asset && !GIsEditor)
	{
		Asset->AddToRoot();
	}
	return Asset;
}
