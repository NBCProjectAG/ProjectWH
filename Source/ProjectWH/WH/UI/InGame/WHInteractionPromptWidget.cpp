#include "WHInteractionPromptWidget.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "WH/Core/Message/WHMessageTags.h"
#include "WH/Interaction/WHInteractableComponent.h"
#include "WH/Interaction/WHInteractionComponent.h"
#include "WH/UI/Core/WHUISettings.h"

namespace
{
	/** 대상 몸 꼭대기. 캐릭터(시체)는 쓰러진 메시 기준, 나머지는 충돌체 기준 */
	FVector GetTopLocation(const AActor* Actor)
	{
		if (const ACharacter* Character = Cast<ACharacter>(Actor))
		{
			const FBoxSphereBounds& Bounds = Character->GetMesh()->Bounds;
			return Bounds.Origin + FVector(0.0f, 0.0f, Bounds.BoxExtent.Z);
		}

		FVector Origin, Extent;
		Actor->GetActorBounds(true, Origin, Extent);
		return Extent.IsNearlyZero() ? Actor->GetActorLocation() : Origin + FVector(0.0f, 0.0f, Extent.Z);
	}

	/** 안내가 붙을 위치. 대상이 바운드 중앙 표시를 켰으면 충돌 바운드 중앙, 아니면 꼭대기 + HeightOffset */
	FVector GetPromptLocation(const AActor* Actor)
	{
		const UWHInteractableComponent* Interactable = Actor->FindComponentByClass<UWHInteractableComponent>();
		if (Interactable && Interactable->IsPromptAtBoundsCenter())
		{
			FVector Origin, Extent;
			Actor->GetActorBounds(true, Origin, Extent);
			return Extent.IsNearlyZero() ? Actor->GetActorLocation() : Origin;
		}

		return GetTopLocation(Actor) + FVector(0.0f, 0.0f, GetDefault<UWHUISettings>()->InteractionPrompt.HeightOffset);
	}
}

void UWHInteractionPromptWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	Canvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("InteractionPromptCanvas"));
	WidgetTree->RootWidget = Canvas;
	SetVisibility(ESlateVisibility::HitTestInvisible);

	if (const TSubclassOf<UUserWidget> PromptClass = GetDefault<UWHUISettings>()->InteractionPrompt.WidgetClass.LoadSynchronous())
	{
		Prompt = CreateWidget<UUserWidget>(GetOwningPlayer(), PromptClass);
	}
	if (Prompt)
	{
		UCanvasPanelSlot* CanvasSlot = Canvas->AddChildToCanvas(Prompt);
		CanvasSlot->SetAutoSize(true);
		CanvasSlot->SetAlignment(FVector2D(0.5f, 1.0f));
		Prompt->SetVisibility(ESlateVisibility::Collapsed);
	}

	if (UGameplayMessageSubsystem::HasInstance(this))
	{
		FocusListener = UGameplayMessageSubsystem::Get(this).RegisterListener(
			WHMessageTags::Interaction_FocusChanged, this, &ThisClass::HandleFocusChanged);
	}
}

void UWHInteractionPromptWidget::NativeDestruct()
{
	FocusListener.Unregister();
	Super::NativeDestruct();
}

void UWHInteractionPromptWidget::HandleFocusChanged(FGameplayTag Channel, const FWHInteractionFocusMessageStruct& Message)
{
	Target = Message.Target;
}

void UWHInteractionPromptWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	if (!Prompt)
	{
		return;
	}

	const AActor* TargetActor = Target.Get();
	APlayerController* PC = GetOwningPlayer();
	FVector2D ScreenPosition = FVector2D::ZeroVector;
	const bool bShow = TargetActor && PC
		&& UWidgetLayoutLibrary::ProjectWorldLocationToWidgetPosition(PC,
			GetPromptLocation(TargetActor), ScreenPosition, false);

	Prompt->SetVisibility(bShow ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
	if (bShow)
	{
		if (UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(Prompt->Slot))
		{
			CanvasSlot->SetPosition(ScreenPosition);
		}
	}
}
