#include "WHCharacterSelectViewModel.h"
#include "Engine/AssetManager.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInterface.h"
#include "WH/Characters/WHHeroData.h"
#include "WH/Characters/WHHeroSettings.h"
#include "WH/Core/Flow/WHFrontendFlowSubsystem.h"
#include "WH/UI/Core/WHUIManagerSubsystem.h"
#include "WH/UI/Core/WHUISettings.h"
#include "WH/UI/Preview/WHHeroPreviewActor.h"
#include "WH/UI/Widgets/WHConfirmPromptWidget.h"

#define LOCTEXT_NAMESPACE "WHCharacterSelect"

namespace
{
	ESlateVisibility ShownIf(bool bShown)
	{
		return bShown ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed;
	}

	// 미리보기 액터끼리 조명이 섞이지 않게 영웅마다 띄워 놓는 간격
	constexpr double PreviewSpacing = 2000.0;
}

void UWHHeroEntryViewModel::Init(const UWHHeroData& Hero, const FPrimaryAssetId& InHeroId, float InHoverLift)
{
	HeroId = InHeroId;
	HoverLift = InHoverLift;
	UE_MVVM_SET_PROPERTY_VALUE(DisplayName, Hero.DisplayName);
	UE_MVVM_SET_PROPERTY_VALUE(bReleased, Hero.bReleased);
	UE_MVVM_SET_PROPERTY_VALUE(ReleasedVisibility, ShownIf(Hero.bReleased));
	UE_MVVM_SET_PROPERTY_VALUE(ComingSoonVisibility, ShownIf(!Hero.bReleased));
	RefreshState();
}

void UWHHeroEntryViewModel::SetSelected(bool bInSelected)
{
	UE_MVVM_SET_PROPERTY_VALUE(bSelected, bInSelected && bReleased);
	RefreshState();
}

void UWHHeroEntryViewModel::SetPreviewMaterial(UMaterialInterface* InMaterial)
{
	UE_MVVM_SET_PROPERTY_VALUE(PreviewMaterial, InMaterial);
	UE_MVVM_SET_PROPERTY_VALUE(PreviewVisibility, ShownIf(bReleased && InMaterial != nullptr));
}

void UWHHeroEntryViewModel::RefreshState()
{
	UE_MVVM_SET_PROPERTY_VALUE(HighlightVisibility, ShownIf(bSelected));
	UE_MVVM_SET_PROPERTY_VALUE(NormalNameVisibility, ShownIf(bReleased && !bSelected));
	UE_MVVM_SET_PROPERTY_VALUE(CardTranslation, FVector2D(0.0, bSelected ? -HoverLift : 0.0));
}

void UWHHeroEntryViewModel::Select()
{
	if (bReleased)
	{
		OnSelectRequested.ExecuteIfBound(this);
	}
}

void UWHHeroEntryViewModel::Click()
{
	if (bReleased)
	{
		OnClicked.ExecuteIfBound(this);
	}
}

void UWHCharacterSelectViewModel::Unbind()
{
	// 레벨이 바뀌면 단계 변경 없이 그냥 내린다
	Hide();
	Super::Unbind();
}

void UWHCharacterSelectViewModel::Close()
{
	const APlayerController* PC = GetController();
	UWHFrontendFlowSubsystem* Flow = PC && PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<UWHFrontendFlowSubsystem>() : nullptr;
	if (Flow)
	{
		Flow->CancelCharacterSelect();
	}
	else
	{
		Hide();
	}
}

void UWHCharacterSelectViewModel::Open()
{
	if (bVisible)
	{
		return;
	}

	UE_MVVM_SET_PROPERTY_VALUE(Entries, TArray<TObjectPtr<UWHHeroEntryViewModel>>());
	SetVisible(true);

	const TArray<FPrimaryAssetId>& HeroList = GetDefault<UWHHeroSettings>()->HeroList;
	if (HeroList.IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("[WHCharacterSelect] Hero List is empty in Project Settings > WH Hero"));
		return;
	}
	LoadHandle = UAssetManager::Get().LoadPrimaryAssets(HeroList, { UWHHeroData::UIBundle },
		FStreamableDelegate::CreateUObject(this, &ThisClass::HandleHeroDataLoaded));
	if (!LoadHandle.IsValid())
	{
		// 이미 다 올라와 있으면 핸들 없이 끝난다
		HandleHeroDataLoaded();
	}
}

void UWHCharacterSelectViewModel::Hide()
{
	if (LoadHandle.IsValid())
	{
		LoadHandle->CancelHandle();
		LoadHandle.Reset();
	}
	DestroyPreviews();
	SetVisible(false);
}

void UWHCharacterSelectViewModel::HandleHeroDataLoaded()
{
	LoadHandle.Reset();
	// 이미 올라와 있으면 완료 콜백이 한 번 더 올 수 있다 (두 번째 열 때 확인됨). 한 번 열 때 한 번만 만든다
	if (!bVisible || !Entries.IsEmpty())
	{
		return;
	}

	UWorld* World = GetController() ? GetController()->GetWorld() : nullptr;
	const UWHUISettings* UISettings = GetDefault<UWHUISettings>();

	TArray<TObjectPtr<UWHHeroEntryViewModel>> NewEntries;
	UWHHeroEntryViewModel* FirstReleased = nullptr;
	for (const FPrimaryAssetId& HeroId : GetDefault<UWHHeroSettings>()->HeroList)
	{
		const UWHHeroData* Hero = UAssetManager::Get().GetPrimaryAssetObject<UWHHeroData>(HeroId);
		if (!Hero)
		{
			UE_LOG(LogTemp, Warning, TEXT("[WHCharacterSelect] Hero data %s did not load"), *HeroId.ToString());
			continue;
		}

		UWHHeroEntryViewModel* Entry = NewObject<UWHHeroEntryViewModel>(this);
		Entry->Init(*Hero, HeroId, UISettings->HeroCardHoverLift);
		Entry->OnSelectRequested.BindUObject(this, &ThisClass::HandleSelectRequested);
		Entry->OnClicked.BindUObject(this, &ThisClass::HandleEntryClicked);
		NewEntries.Add(Entry);

		if (Hero->bReleased && !FirstReleased)
		{
			FirstReleased = Entry;
		}

		const TSubclassOf<AWHHeroPreviewActor> PreviewClass = Hero->PreviewActorClass.Get();
		if (Hero->bReleased && PreviewClass && World)
		{
			const FVector Location = UISettings->HeroPreviewSpawnLocation + FVector(0.0, PreviewSpacing * PreviewActors.Num(), 0.0);
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			if (AWHHeroPreviewActor* Preview = World->SpawnActor<AWHHeroPreviewActor>(PreviewClass, Location, FRotator::ZeroRotator, Params))
			{
				PreviewActors.Add(Preview);
				Entry->SetPreviewMaterial(Preview->GetCardMaterial());
			}
		}
	}

	// 처음 열리면 첫 출시 직업이 선택(포커스)돼 있다
	if (FirstReleased)
	{
		FirstReleased->SetSelected(true);
	}
	UE_LOG(LogTemp, Log, TEXT("[WHCharacterSelect] %d cards, %d previews"), NewEntries.Num(), PreviewActors.Num());
	UE_MVVM_SET_PROPERTY_VALUE(Entries, NewEntries);
}

void UWHCharacterSelectViewModel::HandleSelectRequested(UWHHeroEntryViewModel* Entry)
{
	for (UWHHeroEntryViewModel* Other : Entries)
	{
		Other->SetSelected(Other == Entry);
	}
}

void UWHCharacterSelectViewModel::HandleEntryClicked(UWHHeroEntryViewModel* Entry)
{
	HandleSelectRequested(Entry);

	APlayerController* PC = GetController();
	UWHUIManagerSubsystem* UIManager = PC ? ULocalPlayer::GetSubsystem<UWHUIManagerSubsystem>(PC->GetLocalPlayer()) : nullptr;
	if (!UIManager)
	{
		return;
	}

	FWHConfirmPromptArgs Args;
	Args.Title = Entry->GetDisplayName();
	Args.Message = LOCTEXT("ConfirmMessage", "이 직업으로 시작하시겠습니까?");
	Args.ConfirmLabel = LOCTEXT("ConfirmLabel", "확인");
	Args.CancelLabel = LOCTEXT("CancelLabel", "취소");
	Args.ConfirmSound = GetDefault<UWHUISettings>()->GameStartConfirmSound;
	Args.OnConfirm = [WeakThis = TWeakObjectPtr<ThisClass>(this), HeroId = Entry->GetHeroId()]()
	{
		if (UWHCharacterSelectViewModel* This = WeakThis.Get())
		{
			This->ConfirmHero(HeroId);
		}
	};
	UIManager->ShowConfirmPrompt(MoveTemp(Args));
}

void UWHCharacterSelectViewModel::ConfirmHero(FPrimaryAssetId HeroId)
{
	const APlayerController* PC = GetController();
	UWHFrontendFlowSubsystem* Flow = PC && PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<UWHFrontendFlowSubsystem>() : nullptr;
	if (Flow && Flow->SetSelectedHero(HeroId))
	{
		UE_LOG(LogTemp, Log, TEXT("[WHCharacterSelect] Confirmed %s"), *HeroId.ToString());
		Flow->ConfirmCharacterSelect();
	}
}

void UWHCharacterSelectViewModel::DestroyPreviews()
{
	for (AWHHeroPreviewActor* Preview : PreviewActors)
	{
		if (IsValid(Preview))
		{
			Preview->Destroy();
		}
	}
	PreviewActors.Reset();
	for (UWHHeroEntryViewModel* Entry : Entries)
	{
		Entry->SetPreviewMaterial(nullptr);
	}
}

#undef LOCTEXT_NAMESPACE
