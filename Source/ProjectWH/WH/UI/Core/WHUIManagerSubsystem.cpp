#include "WHUIManagerSubsystem.h"
#include "WHUISettings.h"
#include "Blueprint/UserWidget.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/PlayerController.h"
#include "MVVMGameSubsystem.h"
#include "Types/MVVMViewModelCollection.h"
#include "WH/Core/Loading/WHLoadingSubsystem.h"
#include "WH/Core/Message/WHMessageTags.h"
#include "WH/UI/InGame/WHCombatTextWidget.h"
#include "WH/UI/InGame/WHEnemyBarsWidget.h"
#include "WH/UI/InGame/WHInteractionPromptWidget.h"
#include "WH/UI/ViewModels/WHAugmentSelectViewModel.h"
#include "WH/UI/ViewModels/WHBossViewModel.h"
#include "WH/UI/ViewModels/WHCharacterStatusViewModel.h"
#include "WH/UI/ViewModels/WHInteractionViewModel.h"
#include "WH/UI/ViewModels/WHPartyViewModel.h"
#include "WH/UI/ViewModels/WHRunInfoViewModel.h"
#include "WH/UI/ViewModels/WHSkillBarViewModel.h"
#include "WH/UI/ViewModels/WHToastViewModel.h"

namespace
{
	int32 GetLayerZOrder(EWHUILayerType Layer)
	{
		switch (Layer)
		{
		case EWHUILayerType::Menu:	return 10;
		case EWHUILayerType::Modal:	return 100;
		default:					return 0;
		}
	}
}

void UWHUIManagerSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	// 이동 직전 화면 정리. 트래블 때 엔진이 위젯을 지우긴 하지만, 매니저가 들고 있는 목록과 입력 모드도 같이 비워야 한다.
	if (UGameplayMessageSubsystem* MessageSubsystem = GetLocalPlayer()->GetGameInstance()->GetSubsystem<UGameplayMessageSubsystem>())
	{
		LoadingStartedListener = MessageSubsystem->RegisterListener(
			WHMessageTags::Loading_Started, this, &ThisClass::HandleLoadingStarted);
	}

	CreateViewModels();
}

void UWHUIManagerSubsystem::Deinitialize()
{
	LoadingStartedListener.Unregister();
	UnbindViewModels();

	if (UMVVMGameSubsystem* MVVMSubsystem = GetLocalPlayer()->GetGameInstance()->GetSubsystem<UMVVMGameSubsystem>())
	{
		for (UWHViewModelBase* ViewModel : ViewModels)
		{
			MVVMSubsystem->GetViewModelCollection()->RemoveAllViewModelInstance(ViewModel);
		}
	}
	Super::Deinitialize();
}

void UWHUIManagerSubsystem::ShowHUDAfterLoading()
{
	UWHLoadingSubsystem* LoadingSubsystem = GetLocalPlayer()->GetGameInstance()->GetSubsystem<UWHLoadingSubsystem>();
	if (!LoadingSubsystem)
	{
		HandleLoadingScreenHidden();
		return;
	}

	FWHOnLoadingScreenHiddenDelegate Callback;
	Callback.BindDynamic(this, &ThisClass::HandleLoadingScreenHidden);
	LoadingSubsystem->RunAfterLoadingScreenHidden(Callback);
}

void UWHUIManagerSubsystem::HandleLoadingScreenHidden()
{
	APlayerController* PC = GetPlayerController();
	if (!PC)
	{
		return;
	}

	BindViewModels(PC);

	// 같은 컨트롤러로 이미 떠 있으면 그대로 둔다. 레벨이 바뀌어 컨트롤러가 달라졌으면 새로 만든다.
	if (HUDWidget && HUDWidget->GetOwningPlayer() == PC && HUDWidget->IsInViewport())
	{
		return;
	}

	TSubclassOf<UUserWidget> HUDClass = GetDefault<UWHUISettings>()->HUDWidgetClass.LoadSynchronous();
	if (!HUDClass)
	{
		return;
	}

	HUDWidget = CreateWidget<UUserWidget>(PC, HUDClass);
	if (HUDWidget)
	{
		HUDWidget->AddToPlayerScreen(GetLayerZOrder(EWHUILayerType::Game));
	}

	// 월드 위치에 붙는 표시(적 체력바, 전투 숫자, 상호작용 안내)는 HUD 아래에 깐다
	for (UUserWidget* Widget : WorldWidgets)
	{
		if (Widget)
		{
			Widget->RemoveFromParent();
		}
	}
	WorldWidgets.Reset();
	for (const TSubclassOf<UUserWidget>& WidgetClass : { TSubclassOf<UUserWidget>(UWHEnemyBarsWidget::StaticClass()),
		TSubclassOf<UUserWidget>(UWHCombatTextWidget::StaticClass()), TSubclassOf<UUserWidget>(UWHInteractionPromptWidget::StaticClass()) })
	{
		if (UUserWidget* Widget = CreateWidget<UUserWidget>(PC, WidgetClass))
		{
			Widget->AddToPlayerScreen(GetLayerZOrder(EWHUILayerType::Game) - 1);
			WorldWidgets.Add(Widget);
		}
	}
}

UUserWidget* UWHUIManagerSubsystem::PushWidget(EWHUILayerType Layer, TSubclassOf<UUserWidget> WidgetClass)
{
	APlayerController* PC = GetPlayerController();
	if (!PC || !WidgetClass)
	{
		return nullptr;
	}

	UUserWidget* Widget = CreateWidget<UUserWidget>(PC, WidgetClass);
	if (!Widget)
	{
		return nullptr;
	}

	Widget->AddToPlayerScreen(GetLayerZOrder(Layer));

	// Game 레이어는 입력 모드를 바꾸지 않으니 쌓지 않는다
	if (Layer != EWHUILayerType::Game)
	{
		WidgetStack.Add({ Widget, Layer });
		ApplyInputMode();
	}
	return Widget;
}

void UWHUIManagerSubsystem::PopWidget(UUserWidget* Widget)
{
	if (!Widget)
	{
		return;
	}

	Widget->RemoveFromParent();
	if (Widget == HUDWidget)
	{
		HUDWidget = nullptr;
		return;
	}

	if (WidgetStack.RemoveAll([Widget](const FWHUIStackEntryStruct& Entry) { return Entry.Widget == Widget; }) > 0)
	{
		ApplyInputMode();
	}
}

void UWHUIManagerSubsystem::ClearAll()
{
	for (const FWHUIStackEntryStruct& Entry : WidgetStack)
	{
		if (Entry.Widget)
		{
			Entry.Widget->RemoveFromParent();
		}
	}
	WidgetStack.Reset();
	AugmentSelectWidget = nullptr;

	if (HUDWidget)
	{
		HUDWidget->RemoveFromParent();
		HUDWidget = nullptr;
	}

	for (UUserWidget* Widget : WorldWidgets)
	{
		if (Widget)
		{
			Widget->RemoveFromParent();
		}
	}
	WorldWidgets.Reset();

	ApplyInputMode();
}

void UWHUIManagerSubsystem::HandleLoadingStarted(FGameplayTag Channel, const FWHLoadingMessageStruct& Message)
{
	ClearAll();
	UnbindViewModels();
}

void UWHUIManagerSubsystem::HandleAugmentSelectVisibilityChanged(bool bVisible)
{
	if (bVisible && !AugmentSelectWidget)
	{
		AugmentSelectWidget = PushWidget(EWHUILayerType::Menu, GetDefault<UWHUISettings>()->AugmentSelectWidgetClass.LoadSynchronous());
	}
	else if (!bVisible && AugmentSelectWidget)
	{
		PopWidget(AugmentSelectWidget);
		AugmentSelectWidget = nullptr;
	}
}

void UWHUIManagerSubsystem::CreateViewModels()
{
	UMVVMGameSubsystem* MVVMSubsystem = GetLocalPlayer()->GetGameInstance()->GetSubsystem<UMVVMGameSubsystem>();

	auto Add = [this, MVVMSubsystem](TSubclassOf<UWHViewModelBase> Class, FName Name)
	{
		UWHViewModelBase* ViewModel = NewObject<UWHViewModelBase>(this, Class);
		ViewModels.Add(ViewModel);
		if (MVVMSubsystem)
		{
			MVVMSubsystem->GetViewModelCollection()->AddViewModelInstance(FMVVMViewModelContext{ Class, Name }, ViewModel);
		}
		return ViewModel;
	};

	Add(UWHCharacterStatusViewModel::StaticClass(), TEXT("PlayerStatus"));
	Add(UWHSkillBarViewModel::StaticClass(), TEXT("SkillBar"));
	Add(UWHPartyViewModel::StaticClass(), TEXT("Party"));
	Add(UWHRunInfoViewModel::StaticClass(), TEXT("RunInfo"));
	Add(UWHBossViewModel::StaticClass(), TEXT("Boss"));
	Add(UWHInteractionViewModel::StaticClass(), TEXT("Interaction"));
	Add(UWHToastViewModel::StaticClass(), TEXT("Toast"));
	AugmentSelectViewModel = Cast<UWHAugmentSelectViewModel>(Add(UWHAugmentSelectViewModel::StaticClass(), TEXT("AugmentSelect")));
	AugmentSelectViewModel->OnVisibilityChanged.AddUObject(this, &ThisClass::HandleAugmentSelectVisibilityChanged);
}

void UWHUIManagerSubsystem::BindViewModels(APlayerController* PC)
{
	if (bViewModelsBound && BoundController.Get() == PC)
	{
		return;
	}
	UnbindViewModels();

	BoundController = PC;
	bViewModelsBound = true;
	for (UWHViewModelBase* ViewModel : ViewModels)
	{
		ViewModel->Bind(PC);
	}
}

void UWHUIManagerSubsystem::UnbindViewModels()
{
	if (!bViewModelsBound)
	{
		return;
	}
	// 트래블로 컨트롤러가 이미 사라졌어도 GMR 구독(게임 인스턴스 소속)은 풀어야 한다
	for (UWHViewModelBase* ViewModel : ViewModels)
	{
		ViewModel->Unbind();
	}
	BoundController.Reset();
	bViewModelsBound = false;
}

void UWHUIManagerSubsystem::ApplyInputMode()
{
	APlayerController* PC = GetPlayerController();
	if (!PC)
	{
		return;
	}

	if (WidgetStack.IsEmpty())
	{
		PC->SetInputMode(FInputModeGameOnly());
		PC->SetShowMouseCursor(false);
		return;
	}

	const FWHUIStackEntryStruct& Top = WidgetStack.Last();
	if (Top.Layer == EWHUILayerType::Modal)
	{
		FInputModeUIOnly InputMode;
		InputMode.SetWidgetToFocus(Top.Widget->TakeWidget());
		PC->SetInputMode(InputMode);
	}
	else
	{
		FInputModeGameAndUI InputMode;
		InputMode.SetWidgetToFocus(Top.Widget->TakeWidget());
		InputMode.SetHideCursorDuringCapture(false);
		PC->SetInputMode(InputMode);
	}
	PC->SetShowMouseCursor(true);
}

APlayerController* UWHUIManagerSubsystem::GetPlayerController() const
{
	const ULocalPlayer* LocalPlayer = GetLocalPlayer();
	return LocalPlayer ? LocalPlayer->GetPlayerController(LocalPlayer->GetWorld()) : nullptr;
}
