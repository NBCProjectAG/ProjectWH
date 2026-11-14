#include "WHScreenViewModelBase.h"

void UWHScreenViewModelBase::Unbind()
{
	// 레벨이 바뀌면 열려 있던 화면도 닫는다 (위젯은 로딩 시작 때 매니저가 이미 치웠다)
	if (bVisible)
	{
		ForceClose();
	}
	Super::Unbind();
}

void UWHScreenViewModelBase::Close()
{
	SetVisible(false);
}

void UWHScreenViewModelBase::SetVisible(bool bInVisible)
{
	if (UE_MVVM_SET_PROPERTY_VALUE(bVisible, bInVisible))
	{
		OnVisibilityChanged.Broadcast(bVisible);
	}
}
