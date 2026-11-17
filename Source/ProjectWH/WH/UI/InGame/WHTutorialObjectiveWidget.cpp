#include "WHTutorialObjectiveWidget.h"
#include "Animation/WidgetAnimation.h"
#include "Components/Image.h"
#include "Components/RichTextBlock.h"
#include "Components/TextBlock.h"
#include "WH/Core/WHPlayerController.h"
#include "WH/Core/Message/WHMessageTags.h"
#include "WH/UI/Core/WHUISettings.h"

#define LOCTEXT_NAMESPACE "WHTutorialObjective"

void UWHTutorialObjectiveWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	SetVisibility(ESlateVisibility::Collapsed);
	CheckImage->SetColorAndOpacity(GetDefault<UWHUISettings>()->Tutorial.CompleteColor);

	if (AnimOut)
	{
		FWidgetAnimationDynamicEvent OutFinished;
		OutFinished.BindDynamic(this, &ThisClass::HandleAnimOutFinished);
		BindToAnimationFinished(AnimOut, OutFinished);
	}

	if (UGameplayMessageSubsystem::HasInstance(this))
	{
		Listener = UGameplayMessageSubsystem::Get(this).RegisterListener(
			WHMessageTags::Tutorial_ProgressChanged, this, &ThisClass::HandleProgress);
	}

	// 위젯이 첫 진행보다 늦게 만들어졌으면 컨트롤러에 남은 마지막 진행으로 시작
	if (const AWHPlayerController* PC = Cast<AWHPlayerController>(GetOwningPlayer()))
	{
		if (PC->GetTutorialProgress().IsValid())
		{
			HandleProgress(WHMessageTags::Tutorial_ProgressChanged, PC->GetTutorialProgress());
		}
	}
}

void UWHTutorialObjectiveWidget::NativeDestruct()
{
	Listener.Unregister();
	Super::NativeDestruct();
}

void UWHTutorialObjectiveWidget::HandleProgress(FGameplayTag Channel, const FWHTutorialProgressStruct& Progress)
{
	if (!Progress.IsValid())
	{
		return;
	}

	// 처음: 바로 내용 채우고 들어온다
	if (!Current.IsValid())
	{
		ShowStep(Progress);
		return;
	}

	// 다른 단계: 지금 것을 내보낸 뒤 바꾼다 (나가는 중이면 마지막 것만 기억)
	if (Progress.StepIndex != Current.StepIndex || bSwapping)
	{
		Pending = Progress;
		if (!bSwapping)
		{
			bSwapping = true;
			if (AnimOut)
			{
				PlayAnimation(AnimOut);
			}
			else
			{
				HandleAnimOutFinished();
			}
		}
		return;
	}

	ApplyCount(Progress);
}

void UWHTutorialObjectiveWidget::ShowStep(const FWHTutorialProgressStruct& Progress)
{
	Current = Progress;

	StageText->SetText(Progress.StageText);
	StageText->SetVisibility(Progress.StageText.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	DescriptionText->SetText(Progress.Description);
	CountBox->SetVisibility(Progress.bShowCount ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	CountText->SetText(FText::AsNumber(Progress.Count));
	RequiredText->SetText(FText::Format(LOCTEXT("Required", "/ {0}"), Progress.RequiredCount));
	CheckImage->SetVisibility(Progress.bCompleted ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);

	SetVisibility(ESlateVisibility::HitTestInvisible);
	if (AnimIn)
	{
		PlayAnimation(AnimIn);
	}
}

void UWHTutorialObjectiveWidget::ApplyCount(const FWHTutorialProgressStruct& Progress)
{
	const bool bCountUp = Progress.Count > Current.Count;
	const bool bJustCompleted = Progress.bCompleted && !Current.bCompleted;
	Current = Progress;

	CountText->SetText(FText::AsNumber(Progress.Count));
	if (bCountUp && AnimCountPop)
	{
		PlayAnimation(AnimCountPop);
	}

	if (bJustCompleted)
	{
		CheckImage->SetVisibility(ESlateVisibility::HitTestInvisible);
		if (AnimComplete)
		{
			PlayAnimation(AnimComplete);
		}
	}
}

void UWHTutorialObjectiveWidget::HandleAnimOutFinished()
{
	if (!bSwapping)
	{
		return;
	}
	bSwapping = false;
	ShowStep(Pending);
}

#undef LOCTEXT_NAMESPACE
