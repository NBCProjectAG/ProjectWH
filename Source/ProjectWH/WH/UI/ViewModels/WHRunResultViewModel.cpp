#include "WHRunResultViewModel.h"
#include "WHResultEntryViewModel.h"
#include "WHResultStatViewModel.h"
#include "Engine/DataTable.h"
#include "Engine/GameInstance.h"
#include "Engine/Texture2D.h"
#include "GameFramework/PlayerController.h"
#include "WH/AbilitySystem/Component/WHAugmentTypes.h"
#include "WH/Core/Message/WHMessageTags.h"
#include "WH/Core/Session/WHSessionSubsystem.h"
#include "WH/Item/Types/WHItemDefinitionRowStruct.h"
#include "WH/Monster/WHMonsterDefinitionRowStruct.h"
#include "WH/Record/WHRecordSettings.h"
#include "WH/Record/WHRecordSubsystem.h"

#define LOCTEXT_NAMESPACE "WHRunResult"

namespace
{
	enum class EStatFormat : uint8 { Number, Time };

	struct FStatLine
	{
		EWHStatType Stat;
		const TCHAR* Label;
		EStatFormat Format = EStatFormat::Number;
		bool bAlways = false;	// 0이어도 보임
	};

	struct FStatSection
	{
		const TCHAR* Title;
		TArray<FStatLine> Lines;
	};

	// 보이는 순서. RECORDS.md §3에서 "결과" 표시된 항목 중 한눈에 볼 것만. 0인 칸은 bAlways가 아니면 숨긴다.
	const TArray<FStatSection>& GetSections()
	{
		static const TArray<FStatSection> Sections = {
			{ TEXT("전투"), {
				{ EWHStatType::MonstersKilled, TEXT("처치한 몬스터"), EStatFormat::Number, true },
				{ EWHStatType::BossesKilled, TEXT("처치한 보스") },
				{ EWHStatType::DamageDealt, TEXT("입힌 피해"), EStatFormat::Number, true },
				{ EWHStatType::MaxHitDealt, TEXT("가장 큰 한 방") },
				{ EWHStatType::DamageTaken, TEXT("받은 피해"), EStatFormat::Number, true },
				{ EWHStatType::MaxHitTaken, TEXT("가장 큰 피격") },
				{ EWHStatType::HealthHealed, TEXT("회복한 체력") },
				{ EWHStatType::PerfectDodges, TEXT("저스트 회피") },
				{ EWHStatType::ParriesSucceeded, TEXT("패링 성공") },
			}},
			{ TEXT("생존"), {
				{ EWHStatType::Deaths, TEXT("사망"), EStatFormat::Number, true },
				{ EWHStatType::RevivesByRelic, TEXT("유물 부활") },
				{ EWHStatType::RevivesAtBonfire, TEXT("화톳불 부활") },
			}},
			{ TEXT("탐험"), {
				{ EWHStatType::RoomsCleared, TEXT("돌파한 방"), EStatFormat::Number, true },
				{ EWHStatType::PlaySeconds, TEXT("탐험 시간"), EStatFormat::Time, true },
				{ EWHStatType::ChestsOpened, TEXT("연 상자") },
				{ EWHStatType::MerchantsMet, TEXT("만난 상인") },
				{ EWHStatType::MimicsMet, TEXT("만난 미믹") },
				{ EWHStatType::TrapsTriggered, TEXT("발동한 함정") },
			}},
			{ TEXT("재화·아이템"), {
				{ EWHStatType::GoldEarned, TEXT("획득한 골드"), EStatFormat::Number, true },
				{ EWHStatType::RelicsAcquired, TEXT("획득한 유물") },
				{ EWHStatType::EquipmentAcquired, TEXT("획득한 장비") },
				{ EWHStatType::ConsumablesAcquired, TEXT("획득한 소모품") },
				{ EWHStatType::ConsumablesUsed, TEXT("사용한 소모품") },
				{ EWHStatType::AugmentsAcquired, TEXT("획득한 증강") },
			}},
		};
		return Sections;
	}

	int64 GetRunStat(const FWHPlayerRunResultStruct& Player, EWHStatType Type)
	{
		return UWHRecordSubsystem::GetRunStat(Player, Type);
	}

	FText FormatSeconds(int64 Seconds)
	{
		return FText::FromString(FString::Printf(TEXT("%lld:%02lld"), Seconds / 60, Seconds % 60));
	}

	const UDataTable* LoadRunResultTable(const TSoftObjectPtr<UDataTable>& Table)
	{
		return Table.IsNull() ? nullptr : Table.LoadSynchronous();
	}

	const FWHItemDefinitionRowStruct* FindItem(FName ItemId)
	{
		const UDataTable* Table = LoadRunResultTable(GetDefault<UWHRecordSettings>()->ItemTable);
		return Table ? Table->FindRow<FWHItemDefinitionRowStruct>(ItemId, TEXT("WHRunResult"), false) : nullptr;
	}

	const FWHMonsterDefinitionRowStruct* FindMonster(const FGameplayTag& SpeciesTag)
	{
		const UDataTable* Table = LoadRunResultTable(GetDefault<UWHRecordSettings>()->MonsterTable);
		const FWHMonsterDefinitionRowStruct* Found = nullptr;
		if (Table)
		{
			Table->ForeachRow<FWHMonsterDefinitionRowStruct>(TEXT("WHRunResult"), [&](const FName&, const FWHMonsterDefinitionRowStruct& Row)
			{
				if (!Found && Row.SpeciesTag == SpeciesTag)
				{
					Found = &Row;
				}
			});
		}
		return Found;
	}

	FText FindAugmentName(FName NodeId)
	{
		for (const TSoftObjectPtr<UDataTable>& AugmentTable : GetDefault<UWHRecordSettings>()->AugmentTables)
		{
			const UDataTable* Table = LoadRunResultTable(AugmentTable);
			const FWHAugmentNodeRow* Row = Table ? Table->FindRow<FWHAugmentNodeRow>(NodeId, TEXT("WHRunResult"), false) : nullptr;
			if (Row && !Row->DisplayName.IsEmpty())
			{
				return Row->DisplayName;
			}
		}
		return FText::FromName(NodeId);
	}

	template <typename EntryType>
	EntryType* MakeEntry(UObject* Outer, const FText& Title, const FText& Detail, const TSoftObjectPtr<UTexture2D>& Icon, int32 Count, bool bNew)
	{
		EntryType* Entry = NewObject<EntryType>(Outer);
		Entry->Set(Title, Detail, Icon.IsNull() ? nullptr : Icon.LoadSynchronous(), Count, bNew);
		return Entry;
	}
}

void UWHRunResultViewModel::Bind(APlayerController* InController)
{
	Super::Bind(InController);
	if (InController)
	{
		ResultListener = UGameplayMessageSubsystem::Get(InController).RegisterListener(
			WHMessageTags::Record_ResultReady, this, &ThisClass::HandleResultReady);
	}
}

void UWHRunResultViewModel::Unbind()
{
	ResultListener.Unregister();
	Super::Unbind();
}

void UWHRunResultViewModel::HandleResultReady(FGameplayTag Channel, const FWHRecordResultReadyMessageStruct& Message)
{
	View = Message.View;
	const FWHRunResultStruct& Result = View.Result;

	switch (Result.Outcome)
	{
	case EWHRecordOutcomeType::Cleared:
		UE_MVVM_SET_PROPERTY_VALUE(OutcomeText, LOCTEXT("Cleared", "클리어!"));
		UE_MVVM_SET_PROPERTY_VALUE(OutcomeIndex, 0);
		break;
	case EWHRecordOutcomeType::Wiped:
		UE_MVVM_SET_PROPERTY_VALUE(OutcomeText, LOCTEXT("Wiped", "패배!"));
		UE_MVVM_SET_PROPERTY_VALUE(OutcomeIndex, 1);
		break;
	default:
		UE_MVVM_SET_PROPERTY_VALUE(OutcomeText, LOCTEXT("Abandoned", "중단"));
		UE_MVVM_SET_PROPERTY_VALUE(OutcomeIndex, 2);
		break;
	}

	UE_MVVM_SET_PROPERTY_VALUE(SeedText, FText::Format(LOCTEXT("Seed", "시드 {0}"), Result.Seed));
	UE_MVVM_SET_PROPERTY_VALUE(NotRecordedVisibility, View.bRecorded ? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible);
	UE_MVVM_SET_PROPERTY_VALUE(PartyNavVisibility, Result.Party.Num() > 1 ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);

	BuildUnlocks();
	SelectMember(Result.LocalPlayerIndex);

	UE_MVVM_SET_PROPERTY_VALUE(bReturnEnabled, true);
	SetVisible(true);
}

void UWHRunResultViewModel::SelectPreviousMember()
{
	const int32 Num = View.Result.Party.Num();
	if (Num > 1)
	{
		SelectMember((SelectedMember + Num - 1) % Num);
	}
}

void UWHRunResultViewModel::SelectNextMember()
{
	const int32 Num = View.Result.Party.Num();
	if (Num > 1)
	{
		SelectMember((SelectedMember + 1) % Num);
	}
}

void UWHRunResultViewModel::SelectMember(int32 Index)
{
	const FWHRunResultStruct& Result = View.Result;
	if (!Result.Party.IsValidIndex(Index))
	{
		return;
	}
	SelectedMember = Index;
	const FWHPlayerRunResultStruct& Player = Result.Party[Index];

	UE_MVVM_SET_PROPERTY_VALUE(SelectedMemberText, FText::FromString(Player.PlayerName));

	const FText Element = Player.Element.IsNone() ? LOCTEXT("NoElement", "원소 없음") : FText::FromName(Player.Element);
	UE_MVVM_SET_PROPERTY_VALUE(SummaryText, FText::Format(LOCTEXT("Summary", "{0}층 도달 · {1} · 탐험 {2}"),
		Result.FloorReached, Element, FormatSeconds(GetRunStat(Player, EWHStatType::PlaySeconds))));

	if (Player.DeathCauses.Num() > 0)
	{
		const FGameplayTag Cause = Player.DeathCauses.Last();
		const FWHMonsterDefinitionRowStruct* Monster = FindMonster(Cause);
		const FText CauseName = Monster ? Monster->DisplayName : FText::FromName(Cause.GetTagName());
		UE_MVVM_SET_PROPERTY_VALUE(DeathCauseText, FText::Format(LOCTEXT("DeathCause", "사망 원인: {0}"), CauseName));
		UE_MVVM_SET_PROPERTY_VALUE(DeathCauseVisibility, ESlateVisibility::SelfHitTestInvisible);
	}
	else
	{
		UE_MVVM_SET_PROPERTY_VALUE(DeathCauseVisibility, ESlateVisibility::Collapsed);
	}

	BuildMemberLists(Player, Index == Result.LocalPlayerIndex);
}

void UWHRunResultViewModel::BuildMemberLists(const FWHPlayerRunResultStruct& Player, bool bIsLocal)
{
	// 통계: 구역 제목 + 값 줄. 구역에 보일 줄이 없으면 제목도 뺀다
	TArray<TObjectPtr<UWHResultStatViewModel>> NewStats;
	for (const FStatSection& Section : GetSections())
	{
		TArray<TObjectPtr<UWHResultStatViewModel>> Rows;
		for (const FStatLine& Line : Section.Lines)
		{
			const int64 Value = GetRunStat(Player, Line.Stat);
			if (Value == 0 && !Line.bAlways)
			{
				continue;
			}
			UWHResultStatViewModel* Row = NewObject<UWHResultStatViewModel>(this);
			const FText ValueText = Line.Format == EStatFormat::Time ? FormatSeconds(Value) : FText::AsNumber(Value);
			Row->SetRow(FText::FromString(Line.Label), ValueText, bIsLocal && View.NewRecords.Contains(Line.Stat));
			Rows.Add(Row);
		}
		if (Rows.Num() > 0)
		{
			UWHResultStatViewModel* Header = NewObject<UWHResultStatViewModel>(this);
			Header->SetHeader(FText::FromString(Section.Title));
			NewStats.Add(Header);
			NewStats.Append(Rows);
		}
	}
	UE_MVVM_SET_PROPERTY_VALUE(Stats, NewStats);

	// 획득 아이템. NEW는 본인 것만 (신규 판정이 본인 도감 기준)
	TArray<TObjectPtr<UWHResultEntryViewModel>> NewItems;
	for (const FWHItemCountStruct& Item : Player.AcquiredItems)
	{
		const FWHItemDefinitionRowStruct* Row = FindItem(Item.ItemId);
		NewItems.Add(MakeEntry<UWHResultEntryViewModel>(this,
			Row ? Row->DisplayName : FText::FromName(Item.ItemId), FText::GetEmpty(),
			Row ? Row->Icon : TSoftObjectPtr<UTexture2D>(), Item.Count, bIsLocal && View.NewItems.Contains(Item.ItemId)));
	}
	UE_MVVM_SET_PROPERTY_VALUE(Items, NewItems);
	UE_MVVM_SET_PROPERTY_VALUE(NoItemsVisibility, NewItems.Num() == 0 ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);

	// 고른 증강 (같은 증강을 여러 번 고를 수 없으므로 개수 표시 없음)
	TArray<TObjectPtr<UWHResultEntryViewModel>> NewAugments;
	for (const FName& NodeId : Player.ChosenAugments)
	{
		NewAugments.Add(MakeEntry<UWHResultEntryViewModel>(this, FindAugmentName(NodeId), FText::GetEmpty(),
			TSoftObjectPtr<UTexture2D>(), 1, false));
	}
	UE_MVVM_SET_PROPERTY_VALUE(Augments, NewAugments);
	UE_MVVM_SET_PROPERTY_VALUE(AugmentVisibility, NewAugments.Num() > 0 ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
}

void UWHRunResultViewModel::BuildUnlocks()
{
	TArray<TObjectPtr<UWHResultEntryViewModel>> NewUnlocks;
	for (const FWHCollectionKeyStruct& Key : View.Unlocked)
	{
		FText Title = FText::FromName(Key.Id);
		FText Detail;
		TSoftObjectPtr<UTexture2D> Icon;

		switch (Key.Type)
		{
		case EWHCollectionType::Relic:
		case EWHCollectionType::Equipment:
		case EWHCollectionType::Consumable:
			if (const FWHItemDefinitionRowStruct* Row = FindItem(Key.Id))
			{
				Title = Row->DisplayName;
				Icon = Row->Icon;
			}
			Detail = Key.Type == EWHCollectionType::Relic ? LOCTEXT("UnlockRelic", "유물 도감 해금")
				: Key.Type == EWHCollectionType::Equipment ? LOCTEXT("UnlockEquipment", "장비 도감 해금")
				: LOCTEXT("UnlockConsumable", "소모품 도감 해금");
			break;

		case EWHCollectionType::Augment:
			Title = FindAugmentName(Key.Id);
			Detail = LOCTEXT("UnlockAugment", "증강 도감 해금");
			break;

		case EWHCollectionType::Monster:
			if (const FWHMonsterDefinitionRowStruct* Row = FindMonster(FGameplayTag::RequestGameplayTag(Key.Id, false)))
			{
				Title = Row->DisplayName;
				Icon = Row->Icon;
			}
			Detail = LOCTEXT("UnlockMonster", "몬스터 도감 해금");
			break;

		case EWHCollectionType::Achievement:
			if (const UDataTable* Table = LoadRunResultTable(GetDefault<UWHRecordSettings>()->AchievementTable))
			{
				if (const FWHAchievementRowStruct* Row = Table->FindRow<FWHAchievementRowStruct>(Key.Id, TEXT("WHRunResult"), false))
				{
					Title = Row->DisplayName;
					Icon = Row->Icon;
				}
			}
			Detail = LOCTEXT("UnlockAchievement", "업적 달성");
			break;
		}

		NewUnlocks.Add(MakeEntry<UWHResultEntryViewModel>(this, Title, Detail, Icon, 1, false));
	}
	UE_MVVM_SET_PROPERTY_VALUE(Unlocks, NewUnlocks);
	UE_MVVM_SET_PROPERTY_VALUE(UnlockVisibility, NewUnlocks.Num() > 0 ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
}

void UWHRunResultViewModel::ReturnToHub()
{
	if (!bReturnEnabled)
	{
		return;
	}
	UE_MVVM_SET_PROPERTY_VALUE(bReturnEnabled, false);

	const APlayerController* PC = GetController();
	UWHSessionSubsystem* Sessions = PC && PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<UWHSessionSubsystem>() : nullptr;
	if (Sessions)
	{
		Sessions->ReturnToHub();
	}
}

#undef LOCTEXT_NAMESPACE
