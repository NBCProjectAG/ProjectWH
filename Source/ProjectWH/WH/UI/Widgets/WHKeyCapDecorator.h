#pragma once

#include "CoreMinimal.h"
#include "Components/RichTextBlockDecorator.h"
#include "WHKeyCapDecorator.generated.h"

/**
 * 리치 텍스트 <Key>ESC</> 를 키캡(T_WHUI_KeyCap 바탕 + 글자)으로 그린다.
 * 모양은 WH UI 설정 → Tutorial → Key Cap. RichTextBlock의 Decorator Classes에 넣어 쓴다.
 */
UCLASS()
class PROJECTWH_API UWHKeyCapDecorator : public URichTextBlockDecorator
{
	GENERATED_BODY()

public:
	virtual TSharedPtr<ITextDecorator> CreateDecorator(URichTextBlock* InOwner) override;
};
