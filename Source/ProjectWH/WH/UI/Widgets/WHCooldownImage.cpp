#include "WHCooldownImage.h"
#include "Materials/MaterialInstanceDynamic.h"

void UWHCooldownImage::SetPercent(float InPercent)
{
	Percent = FMath::Clamp(InPercent, 0.f, 1.f);
	ApplyPercent();
}

void UWHCooldownImage::SynchronizeProperties()
{
	Super::SynchronizeProperties();
	ApplyPercent();
}

void UWHCooldownImage::ApplyPercent()
{
	// 브러시가 머티리얼일 때만 동적 인스턴스가 생긴다 (텍스처면 nullptr)
	if (UMaterialInstanceDynamic* Material = GetDynamicMaterial())
	{
		Material->SetScalarParameterValue(TEXT("Percent"), Percent);
	}
}
