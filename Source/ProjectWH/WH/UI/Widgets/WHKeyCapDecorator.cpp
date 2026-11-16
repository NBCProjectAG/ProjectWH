#include "WHKeyCapDecorator.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Text/STextBlock.h"
#include "WH/UI/Core/WHUISettings.h"

namespace
{
	class FWHKeyCapRichTextDecorator : public FRichTextDecorator
	{
	public:
		explicit FWHKeyCapRichTextDecorator(URichTextBlock* InOwner) : FRichTextDecorator(InOwner) {}

		virtual bool Supports(const FTextRunParseResults& RunParseResult, const FString& Text) const override
		{
			return RunParseResult.Name == TEXT("Key");
		}

	protected:
		virtual TSharedPtr<SWidget> CreateDecoratorWidget(const FTextRunInfo& RunInfo, const FTextBlockStyle& DefaultTextStyle) const override
		{
			const FWHTutorialSettingsStruct& Settings = GetDefault<UWHUISettings>()->Tutorial;
			const FSlateFontInfo& Font = Settings.KeyCapFont.HasValidFont() ? Settings.KeyCapFont : DefaultTextStyle.Font;

			return SNew(SBorder)
				.BorderImage(&Settings.KeyCapBrush)
				.Padding(Settings.KeyCapPadding)
				.HAlign(HAlign_Center)
				.VAlign(VAlign_Center)
				[
					SNew(STextBlock)
					.Text(RunInfo.Content)
					.Font(Font)
					.ColorAndOpacity(FSlateColor(Settings.KeyCapTextColor))
				];
		}
	};
}

TSharedPtr<ITextDecorator> UWHKeyCapDecorator::CreateDecorator(URichTextBlock* InOwner)
{
	return MakeShareable(new FWHKeyCapRichTextDecorator(InOwner));
}
