#include "WHInteractionPromptWidget.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/CapsuleComponent.h"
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

	/** 안내 높이를 플레이어 발밑 + MaxHeightAboveFeet 아래로 내린다. 대상 바닥보다 아래로는 내리지 않는다 */
	FVector ClampPromptHeight(const FVector& PromptLocation, const AActor* Actor, const APawn* Viewer)
	{
		const ACharacter* ViewerCharacter = Cast<ACharacter>(Viewer);
		if (!ViewerCharacter)
		{
			return PromptLocation;
		}

		const float FeetZ = ViewerCharacter->GetActorLocation().Z - ViewerCharacter->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		const float MaxZ = FeetZ + GetDefault<UWHUISettings>()->InteractionPrompt.MaxHeightAboveFeet;
		if (PromptLocation.Z <= MaxZ)
		{
			return PromptLocation;
		}

		FVector Origin, Extent;
		Actor->GetActorBounds(true, Origin, Extent);
		const float BottomZ = Extent.IsNearlyZero() ? Actor->GetActorLocation().Z : Origin.Z - Extent.Z;
		return FVector(PromptLocation.X, PromptLocation.Y, FMath::Max(MaxZ, BottomZ));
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
			ClampPromptHeight(GetPromptLocation(TargetActor), TargetActor, PC->GetPawn()), ScreenPosition, false);

	Prompt->SetVisibility(bShow ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
	if (bShow)
	{
		// 접혀 있던 안내는 크기가 0으로 남아 있어 첫 프레임에 정렬이 틀어진 채 그려진다. 위치를 잡기 전에 크기를 바로 계산한다
		Prompt->ForceLayoutPrepass();

		// 안내 아래쪽 가운데가 ScreenPosition에 붙으므로, 안내 전체가 화면 안에 들어오게 당겨 넣는다
		const float Margin = GetDefault<UWHUISettings>()->InteractionPrompt.ScreenEdgeMargin;
		const FVector2D ViewSize = UWidgetLayoutLibrary::GetViewportSize(this) / UWidgetLayoutLibrary::GetViewportScale(this);
		const FVector2D PromptSize = Prompt->GetDesiredSize();
		ScreenPosition.X = FMath::Clamp(ScreenPosition.X, Margin + PromptSize.X * 0.5f, FMath::Max(Margin + PromptSize.X * 0.5f, ViewSize.X - Margin - PromptSize.X * 0.5f));
		ScreenPosition.Y = FMath::Clamp(ScreenPosition.Y, Margin + PromptSize.Y, FMath::Max(Margin + PromptSize.Y, ViewSize.Y - Margin));

		if (UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(Prompt->Slot))
		{
			CanvasSlot->SetPosition(ScreenPosition);
		}
	}
}
