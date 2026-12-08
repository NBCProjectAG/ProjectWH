#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "AbilitySystemComponent.h"
#include "Components/MaterialBillboardComponent.h"
#include "Components/DecalComponent.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "Engine/DataTable.h"
#include "Engine/StreamableManager.h"
#include "GameFramework/PlayerState.h"
#include "Misc/ScopeExit.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "WH/AbilitySystem/Attribute/WHCharacterAttributeSet.h"
#include "WH/Characters/WHCharacter.h"
#include "WH/Item/Actors/WHItemEffectVisualActor.h"
#include "WH/Item/Components/WHRelicRuntimeComponent.h"
#include "WH/Item/Data/WHItemDefinitionDataAsset.h"
#include "WH/Item/Effects/WHRelicRuntimeEffects.h"
#include "WH/Item/Fragments/WHItemUseEffectFragment.h"
#include "WH/Item/Types/WHItemDefinitionRowStruct.h"

namespace
{
// These synchronous unit tests exercise state/lifetime after streaming. Cold loads are covered by PIE.
void PreloadVisualTestMaterials()
{
	for (const TCHAR* Name : {TEXT("M_WHRelicDefenseGround"), TEXT("M_WHZombieAura"),
		TEXT("M_WHSuppressionGround"), TEXT("M_WHSuppressionAura"), TEXT("M_WHPlagueGround"),
		TEXT("M_WHPlagueAura"), TEXT("M_WHPsychoAura"), TEXT("M_WHSealAura"), TEXT("M_WHGrimoireAura")})
		LoadObject<UMaterialInterface>(nullptr,
			*FString::Printf(TEXT("/Game/WH/Item/VFX/Materials/%s.%s"), Name, Name));
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWHItemVisualLifecycleTest, "ProjectWH.Item.Visuals.Lifecycle",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWHItemVisualLifecycleTest::RunTest(const FString& Parameters)
{
	const bool bPreviouslyVisible = AWHItemEffectVisualActor::bShowCharacterAurasForTests;
	AWHItemEffectVisualActor::bShowCharacterAurasForTests = true;
	ON_SCOPE_EXIT { AWHItemEffectVisualActor::bShowCharacterAurasForTests = bPreviouslyVisible; };
	PreloadVisualTestMaterials();
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	ON_SCOPE_EXIT { World->DestroyWorld(false); GEngine->DestroyWorldContext(World); };
	FActorSpawnParameters Spawn;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	auto* Pawn = World->SpawnActor<AWHCharacter>(Spawn);
	auto* PS = World->SpawnActor<APlayerState>(Spawn);
	Pawn->SetPlayerState(PS);
	auto* ASC = Pawn->GetAbilitySystemComponent();
	ASC->InitAbilityActorInfo(Pawn, Pawn);
	ASC->AddAttributeSetSubobject(CastChecked<UWHCharacterAttributeSet>(Pawn->GetDefaultSubobjectByName(TEXT("AttributeSet"))));
	ASC->SetNumericAttributeBase(UWHCharacterAttributeSet::GetMaxHealthAttribute(), 100.f);
	ASC->SetNumericAttributeBase(UWHCharacterAttributeSet::GetHealthAttribute(), 100.f);
	auto* Runtime = NewObject<UWHRelicRuntimeComponent>(PS);
	Runtime->RegisterComponent();
	Runtime->OwnerASC = ASC;
	Runtime->UpdateItemVisuals();
	TestNull(TEXT("No effect creates no cosmetic actor"), Runtime->ItemVisuals.Get());

	auto& State = Runtime->States.AddDefaulted_GetRef();
	State.Settings.AuraRadius = 400.f;
	State.Settings.AuraDefenseReduction = 5.f;
	Runtime->UpdateItemVisuals();
	auto* Visual = Runtime->ItemVisuals.Get();
	if (!TestNotNull(TEXT("Defense relic creates visual actor"), Visual)) return false;
	TestEqual(TEXT("Visual radius matches gameplay 4m radius"), Visual->VisualState.DefenseRadius, 400.f);
	TestTrue(TEXT("Replicated actor follows pawn relevancy"), Visual->GetIsReplicated() && Visual->bNetUseOwnerRelevancy && Visual->GetOwner() == Pawn);
	TestFalse(TEXT("Movement is derived locally"), Visual->IsReplicatingMovement());
	TestNull(TEXT("Inactive suppression does not allocate a sprite"), Visual->SuppressionBillboard.Get());
	auto& Suppression = Runtime->States.AddDefaulted_GetRef();
	Suppression.Settings.AuraRadius = 500.f;
	Suppression.Settings.AuraAttackPowerReductionPercent = 0.2f;
	Runtime->UpdateItemVisuals();
	TestTrue(TEXT("Suppression and defense share an actor"), Runtime->ItemVisuals.Get() == Visual);
	TestEqual(TEXT("Suppression uses its independent 5m radius"), Visual->VisualState.SuppressionRadius, 500.f);
	TestEqual(TEXT("Defense remains 4m while both are equipped"), Visual->VisualState.DefenseRadius, 400.f);
	TestNotNull(TEXT("Suppression ground component exists"), Visual->SuppressionDecal.Get());
	TestNotNull(TEXT("Suppression billboard exists"), Visual->SuppressionBillboard.Get());
	auto* OriginalSuppressionSprite = Visual->SuppressionBillboard.Get();
	if (Visual->SuppressionDecal)
		TestEqual(TEXT("Ground size matches suppression radius"), Visual->SuppressionDecal->DecalSize.Y, 500.0);
	Runtime->States.RemoveAt(0);
	Runtime->UpdateItemVisuals();
	TestEqual(TEXT("Unequip defense retains suppression-only actor"), Visual->VisualState.DefenseRadius, 0.f);
	TestEqual(TEXT("Suppression remains after defense unequip"), Visual->VisualState.SuppressionRadius, 500.f);
	auto& DefenseAgain = Runtime->States.AddDefaulted_GetRef();
	DefenseAgain.Settings.AuraRadius = 400.f;
	DefenseAgain.Settings.AuraDefenseReduction = 5.f;
	Runtime->UpdateItemVisuals();

	// The same duration handle is tracked on reapplication; no duplicate sprite is spawned.
	auto Spec = ASC->MakeOutgoingSpec(UWHConsumableLifeStealEffect::StaticClass(), 1.f, ASC->MakeEffectContext());
	Spec.Data->SetSetByCallerMagnitude(FGameplayTag::RequestGameplayTag(TEXT("Data.Item.Duration")), 8.f);
	const auto Handle = ASC->ApplyGameplayEffectSpecToSelf(*Spec.Data.Get());
	Runtime->TrackZombieEffect(ASC, Handle);
	Runtime->UpdateItemVisuals();
	TestTrue(TEXT("Successful duration effect enables zombie aura"), Visual->VisualState.bZombieAura);
	TestTrue(TEXT("Ground and aura share one cosmetic actor"), Runtime->ItemVisuals.Get() == Visual);
	TestTrue(TEXT("Three effects coexist on one actor"), Visual->VisualState.SuppressionRadius > 0.f && Visual->SuppressionBillboard->IsVisible());
	TestNotNull(TEXT("Camera-facing 2D billboard exists"), Visual->ZombieBillboard.Get());
	if (Visual->ZombieBillboard)
		TestFalse(TEXT("Sprite uses world size"), Visual->ZombieBillboard->Elements[0].bSizeIsInScreenSpace != 0);
	Runtime->ZombieEffectHandles.Add(Handle);
	TestEqual(TEXT("Repeated handle does not duplicate tracking"), Runtime->ZombieEffectHandles.Num(), 1);
	World->TimeSeconds += 4.f;
	const auto Refreshed = ASC->ApplyGameplayEffectSpecToSelf(*Spec.Data.Get());
	Runtime->ZombieEffectHandles.Add(Refreshed);
	World->TimeSeconds += 4.1f;
	const_cast<FActiveGameplayEffectsContainer&>(ASC->GetActiveGameplayEffects()).CheckDuration(Refreshed);
	Runtime->UpdateItemVisuals();
	TestTrue(TEXT("Reapplication stays visible beyond original eight seconds"), Visual->VisualState.bZombieAura);
	ASC->RemoveActiveGameplayEffect(Handle);
	Runtime->UpdateItemVisuals();
	TestFalse(TEXT("Removal clears aura while ground remains"), Visual->VisualState.bZombieAura);
	TestEqual(TEXT("Inactive duration handles are pruned"), Runtime->ZombieEffectHandles.Num(), 0);
	Runtime->States.RemoveAt(0);
	Runtime->UpdateItemVisuals();
	TestEqual(TEXT("Suppression unequip clears only its state"), Visual->VisualState.SuppressionRadius, 0.f);
	TestFalse(TEXT("Suppression unequip hides the local sprite"), Visual->SuppressionBillboard->IsVisible());
	auto& Reequipped = Runtime->States.AddDefaulted_GetRef();
	Reequipped.Settings.AuraRadius = 500.f;
	Reequipped.Settings.AuraAttackPowerReductionPercent = 0.2f;
	Runtime->UpdateItemVisuals();
	TestTrue(TEXT("Re-equip reuses the suppression sprite"), Visual->SuppressionBillboard.Get() == OriginalSuppressionSprite);
	Runtime->States.Reset();
	Runtime->UpdateItemVisuals();
	TestNull(TEXT("Unequip last visual relic removes actor"), Runtime->ItemVisuals.Get());
	TestTrue(TEXT("Former cosmetic actor was actually destroyed"), Visual->IsActorBeingDestroyed());
	const auto Expiring = ASC->ApplyGameplayEffectSpecToSelf(*Spec.Data.Get());
	Runtime->ZombieEffectHandles.Add(Expiring);
	Runtime->UpdateItemVisuals();
	TestNotNull(TEXT("Potion without relic still creates aura"), Runtime->ItemVisuals.Get());
	World->TimeSeconds += 8.1f;
	const_cast<FActiveGameplayEffectsContainer&>(ASC->GetActiveGameplayEffects()).CheckDuration(Expiring);
	Runtime->UpdateItemVisuals();
	TestNull(TEXT("Natural expiry removes potion-only actor"), Runtime->ItemVisuals.Get());

	Runtime->States.AddDefaulted();
	Runtime->States[0].Settings.AuraRadius = 400.f;
	Runtime->States[0].Settings.AuraDefenseReduction = 5.f;
	auto& DeathSuppression = Runtime->States.AddDefaulted_GetRef();
	DeathSuppression.Settings.AuraRadius = 500.f;
	DeathSuppression.Settings.AuraAttackPowerReductionPercent = 0.2f;
	Runtime->UpdateItemVisuals();
	ASC->SetNumericAttributeBase(UWHCharacterAttributeSet::GetHealthAttribute(), 0.f);
	Runtime->UpdateItemVisuals();
	TestNull(TEXT("Death hides ongoing relic visuals"), Runtime->ItemVisuals.Get());
	Runtime->ResetRuntime();
	TestNull(TEXT("Pawn change/logout cleanup leaves no actor"), Runtime->ItemVisuals.Get());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWHItemVisualAssetsTest, "ProjectWH.Item.Visuals.Assets",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWHItemVisualAssetsTest::RunTest(const FString& Parameters)
{
	const auto* Relics = LoadObject<UDataTable>(nullptr,
		TEXT("/Game/WH/Item/Data/DataTable/DT_Item/DT_WHRelics.DT_WHRelics"));
	if (!TestNotNull(TEXT("Relic table exists"), Relics)) return false;
	const auto* SuppressionRow = Relics->FindRow<FWHItemDefinitionRowStruct>(TEXT("300032"), TEXT("ItemVisualTest"));
	if (!TestNotNull(TEXT("Suppression item 300032 exists in the actual asset"), SuppressionRow)) return false;
	TestTrue(TEXT("Suppression item opts into runtime"), SuppressionRow->RelicSettings.Runtime.bReplaceOwnedEffects);
	TestEqual(TEXT("Suppression asset uses 5m radius"), SuppressionRow->RelicSettings.Runtime.AuraRadius, 500.f);
	TestEqual(TEXT("Suppression asset reduces attack power by 20 percent"), SuppressionRow->RelicSettings.Runtime.AuraAttackPowerReductionPercent, 0.2f);
	for (const TCHAR* Id : {TEXT("300033"), TEXT("300017"), TEXT("300011")})
	{
		const auto* Row = Relics->FindRow<FWHItemDefinitionRowStruct>(FName(Id), TEXT("ItemVisualTest"));
		if (!TestNotNull(FString::Printf(TEXT("Candidate %s exists in the actual table"), Id), Row)) return false;
		TestTrue(TEXT("Candidate uses runtime effects"), Row->RelicSettings.Runtime.bReplaceOwnedEffects);
		if (FCString::Strcmp(Id, TEXT("300033")) == 0)
			TestTrue(TEXT("Plague uses 4m damage aura"), Row->RelicSettings.Runtime.AuraRadius == 400.f && Row->RelicSettings.Runtime.AuraDamagePerSecond == 5.f);
		if (FCString::Strcmp(Id, TEXT("300017")) == 0)
			TestTrue(TEXT("Seal uses an 8s non-stacking movement buff"), Row->RelicSettings.Runtime.KillMoveSpeedPercent == 0.35f && Row->RelicSettings.Runtime.KillBuffDuration == 8.f && Row->RelicSettings.Runtime.MaxKillStacks == 1);
		if (FCString::Strcmp(Id, TEXT("300011")) == 0)
			TestTrue(TEXT("Grimoire uses an 8s five-stack attack buff"), Row->RelicSettings.Runtime.KillAttackPowerPerStack == 10.f && Row->RelicSettings.Runtime.KillBuffDuration == 8.f && Row->RelicSettings.Runtime.MaxKillStacks == 5);
	}
	const auto* Definition = LoadObject<UWHItemDefinitionDataAsset>(nullptr,
		TEXT("/Game/WH/Item/Data/DataAsset/ItemDataAsset/DA_WHBuffZombie.DA_WHBuffZombie"));
	if (!TestNotNull(TEXT("Zombie item asset exists"), Definition)) return false;
	bool bEnabled = false;
	for (const auto& Fragment : Definition->Fragments)
		if (const auto* Use = Cast<UWHItemUseEffectFragment>(Fragment)) bEnabled |= Use->bZombieAura;
	TestTrue(TEXT("Zombie item explicitly opts into aura"), bEnabled);
	TestNotNull(TEXT("Ground material is packaged"), LoadObject<UMaterialInterface>(nullptr,
		TEXT("/Game/WH/Item/VFX/Materials/M_WHRelicDefenseGround.M_WHRelicDefenseGround")));
	TestNotNull(TEXT("Aura material is packaged"), LoadObject<UMaterialInterface>(nullptr,
		TEXT("/Game/WH/Item/VFX/Materials/M_WHZombieAura.M_WHZombieAura")));
	TestNotNull(TEXT("Suppression ground material exists"), LoadObject<UMaterialInterface>(nullptr,
		TEXT("/Game/WH/Item/VFX/Materials/M_WHSuppressionGround.M_WHSuppressionGround")));
	TestNotNull(TEXT("Suppression aura material exists"), LoadObject<UMaterialInterface>(nullptr,
		TEXT("/Game/WH/Item/VFX/Materials/M_WHSuppressionAura.M_WHSuppressionAura")));
	for (const TCHAR* Name : {TEXT("M_WHPlagueGround"), TEXT("M_WHPlagueAura"), TEXT("M_WHPsychoAura"), TEXT("M_WHSealAura"), TEXT("M_WHGrimoireAura")})
		TestNotNull(FString::Printf(TEXT("Candidate material %s exists"), Name), LoadObject<UMaterialInterface>(nullptr,
			*FString::Printf(TEXT("/Game/WH/Item/VFX/Materials/%s.%s"), Name, Name)));
	const auto* Psycho = LoadObject<UWHItemDefinitionDataAsset>(nullptr,
		TEXT("/Game/WH/Item/Data/DataAsset/ItemDataAsset/DA_WHPsychoSuppressantSupreme.DA_WHPsychoSuppressantSupreme"));
	if (!TestNotNull(TEXT("Psycho item definition exists"), Psycho)) return false;
	bool bPsychoConfigured = false;
	for (const auto& Fragment : Psycho->Fragments)
		if (const auto* Use = Cast<UWHItemUseEffectFragment>(Fragment))
			for (const auto& Effect : Use->Effects)
				if (const UClass* EffectClass = Effect.GameplayEffect.LoadSynchronous())
					bPsychoConfigured |= EffectClass->IsChildOf(UWHConsumableLifeStealEffect::StaticClass());
	TestTrue(TEXT("Psycho item actually uses tracked life-steal effect"), bPsychoConfigured);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWHItemVisualCandidatesTest, "ProjectWH.Item.Visuals.Candidates",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWHItemVisualCandidatesTest::RunTest(const FString& Parameters)
{
	const bool bPreviouslyVisible = AWHItemEffectVisualActor::bShowCharacterAurasForTests;
	AWHItemEffectVisualActor::bShowCharacterAurasForTests = true;
	ON_SCOPE_EXIT { AWHItemEffectVisualActor::bShowCharacterAurasForTests = bPreviouslyVisible; };
	PreloadVisualTestMaterials();
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	ON_SCOPE_EXIT { World->DestroyWorld(false); GEngine->DestroyWorldContext(World); };
	World->TimeSeconds = 1.f;
	FActorSpawnParameters Spawn;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	auto* Pawn = World->SpawnActor<AWHCharacter>(Spawn);
	auto* PS = World->SpawnActor<APlayerState>(Spawn);
	Pawn->SetPlayerState(PS);
	auto* ASC = Pawn->GetAbilitySystemComponent();
	ASC->InitAbilityActorInfo(Pawn, Pawn);
	ASC->AddAttributeSetSubobject(CastChecked<UWHCharacterAttributeSet>(Pawn->GetDefaultSubobjectByName(TEXT("AttributeSet"))));
	ASC->SetNumericAttributeBase(UWHCharacterAttributeSet::GetMaxHealthAttribute(), 100.f);
	ASC->SetNumericAttributeBase(UWHCharacterAttributeSet::GetHealthAttribute(), 100.f);
	auto* Runtime = NewObject<UWHRelicRuntimeComponent>(PS);
	Runtime->RegisterComponent();
	Runtime->OwnerASC = ASC;
	auto& Seal = Runtime->States.AddDefaulted_GetRef();
	Seal.Settings.KillMoveSpeedPercent = 0.2f;
	Seal.Settings.KillBuffDuration = 8.f;
	Seal.Settings.MaxKillStacks = 1;
	auto& Book = Runtime->States.AddDefaulted_GetRef();
	Book.Settings.KillAttackPowerPerStack = 3.f;
	Book.Settings.KillBuffDuration = 8.f;
	Book.Settings.MaxKillStacks = 5;
	Runtime->UpdateItemVisuals();
	TestNull(TEXT("Equipping kill relics does not display an inactive kill buff"), Runtime->ItemVisuals.Get());
	auto& Plague = Runtime->States.AddDefaulted_GetRef();
	Plague.Settings.AuraRadius = 400.f;
	Plague.Settings.AuraDamagePerSecond = 5.f;
	Runtime->UpdateItemVisuals();
	auto* Visual = Runtime->ItemVisuals.Get();
	if (!TestNotNull(TEXT("Plague alone creates a cosmetic actor"), Visual)) return false;
	TestEqual(TEXT("Plague has its own 4m radius"), Visual->VisualState.PlagueRadius, 400.f);
	TestNotNull(TEXT("Plague ground layer exists"), Visual->PlagueDecal.Get());
	TestNotNull(TEXT("Plague smoke layer exists"), Visual->PlagueBillboard.Get());
	TestFalse(TEXT("Seal is invisible before a kill"), Visual->VisualState.bSealAura);
	TestEqual(TEXT("Grimoire has no stacks before a kill"), Visual->VisualState.GrimoireStacks, 0);

	auto Spec = ASC->MakeOutgoingSpec(UWHConsumableLifeStealEffect::StaticClass(), 1.f, ASC->MakeEffectContext());
	Spec.Data->SetSetByCallerMagnitude(FGameplayTag::RequestGameplayTag(TEXT("Data.Item.Duration")), 30.f);
	Spec.Data->SetSetByCallerMagnitude(FGameplayTag::RequestGameplayTag(TEXT("Data.Item.RuntimeMagnitude")), 0.15f);
	const auto Handle = ASC->ApplyGameplayEffectSpecToSelf(*Spec.Data.Get());
	Runtime->UpdateItemVisuals();
	TestTrue(TEXT("Active life-steal GE enables psycho aura"), Visual->VisualState.bPsychoAura);
	if (!TestNotNull(TEXT("Psycho dynamic material exists"), Visual->PsychoMID.Get())) return false;
	TestEqual(TEXT("Potion consumption alone produces no attack pulse"), Visual->PsychoMID->K2_GetScalarParameterValue(TEXT("Pulse")), 0.f);

	Runtime->PendingDamage.Add({nullptr, 10.f, true, 0.15f});
	Runtime->ProcessDamageEvents();
	Runtime->UpdateItemVisuals();
	TestTrue(TEXT("A kill activates seal"), Visual->VisualState.bSealAura);
	TestEqual(TEXT("A kill creates the first grimoire stack"), Visual->VisualState.GrimoireStacks, 1);
	if (!TestNotNull(TEXT("Grimoire MID exists"), Visual->GrimoireMID.Get()) || !TestNotNull(TEXT("Seal MID exists"), Visual->SealMID.Get())) return false;
	TestEqual(TEXT("First stack is passed to the shader"), Visual->GrimoireMID->K2_GetScalarParameterValue(TEXT("Stacks")), 1.f);
	TestEqual(TEXT("An actual healing hit starts a red pulse"), Visual->PsychoMID->K2_GetScalarParameterValue(TEXT("Pulse")), 1.f);
	TestEqual(TEXT("First kill opens a golden seal"), Visual->SealMID->K2_GetScalarParameterValue(TEXT("Pulse")), 1.f);
	auto* OriginalSeal = Visual->SealBillboard.Get();
	auto* OriginalBook = Visual->GrimoireBillboard.Get();
	World->TimeSeconds = 2.f;
	Visual->UpdatePlacement();
	TestEqual(TEXT("Attack pulse ages out without another replicated state"), Visual->PsychoMID->K2_GetScalarParameterValue(TEXT("Pulse")), 0.f);
	const double OriginalHit = Runtime->LastPsychoHitAt;
	Runtime->PendingDamage.Add({nullptr, 5.f, false, 0.f});
	Runtime->ProcessDamageEvents();
	TestEqual(TEXT("Passive damage excluded from consumable healing creates no pulse"), Runtime->LastPsychoHitAt, OriginalHit);
	for (int32 Index = 0; Index < 6; ++Index)
	{
		World->TimeSeconds = 4.f + Index * 0.5f;
		Runtime->PendingDamage.Add({nullptr, 10.f, true, 0.f});
		Runtime->ProcessDamageEvents();
		Runtime->UpdateItemVisuals();
	}
	TestEqual(TEXT("Grimoire is capped at five stacks"), Visual->VisualState.GrimoireStacks, 5);
	TestEqual(TEXT("Five stacks reach the shader"), Visual->GrimoireMID->K2_GetScalarParameterValue(TEXT("Stacks")), 5.f);
	TestEqual(TEXT("Seal remains non-stacking"), Runtime->States[0].KillStacks, 1);
	TestEqual(TEXT("Refreshing a kill buff does not replay its initial burst"), Runtime->LastSealActivatedAt, 1.0);
	TestTrue(TEXT("Repeated kills reuse both sprite components"), Visual->SealBillboard.Get() == OriginalSeal && Visual->GrimoireBillboard.Get() == OriginalBook);
	World->TimeSeconds = 9.1f;
	Runtime->UpdateItemVisuals();
	TestTrue(TEXT("Repeated kills extend buffs beyond the original eight seconds"), Visual->VisualState.bSealAura && Visual->VisualState.GrimoireStacks == 5);
	World->TimeSeconds = 14.6f;
	Runtime->UpdateItemVisuals();
	TestFalse(TEXT("Expired seal hides even before modifier maintenance"), Visual->VisualState.bSealAura);
	TestEqual(TEXT("Expired grimoire stacks hide"), Visual->VisualState.GrimoireStacks, 0);
	TestFalse(TEXT("Expired seal sprite is hidden"), Visual->SealBillboard->IsVisible());
	Runtime->UpdateOwnedModifiers();
	Runtime->PendingDamage.Add({nullptr, 10.f, true, 0.f});
	Runtime->ProcessDamageEvents();
	Runtime->UpdateItemVisuals();
	TestEqual(TEXT("New kill after expiry starts at one book stack"), Visual->VisualState.GrimoireStacks, 1);
	TestTrue(TEXT("Seal opens again after expiry"), Runtime->LastSealActivatedAt > 14.5);

	World->TimeSeconds = 20.f;
	const auto Refreshed = ASC->ApplyGameplayEffectSpecToSelf(*Spec.Data.Get());
	World->TimeSeconds = 31.1f;
	const_cast<FActiveGameplayEffectsContainer&>(ASC->GetActiveGameplayEffects()).CheckDuration(Refreshed);
	Runtime->UpdateItemVisuals();
	TestTrue(TEXT("Psycho re-use extends beyond the original 30s"), Visual->VisualState.bPsychoAura);
	World->TimeSeconds = 50.1f;
	const_cast<FActiveGameplayEffectsContainer&>(ASC->GetActiveGameplayEffects()).CheckDuration(Refreshed);
	Runtime->UpdateItemVisuals();
	TestFalse(TEXT("Psycho natural expiry hides only its aura"), Visual->VisualState.bPsychoAura);
	TestTrue(TEXT("Plague remains after transient buffs expire"), Visual->VisualState.PlagueRadius > 0.f);
	const auto Removed = ASC->ApplyGameplayEffectSpecToSelf(*Spec.Data.Get());
	Runtime->UpdateItemVisuals();
	ASC->RemoveActiveGameplayEffect(Removed);
	Runtime->UpdateItemVisuals();
	TestFalse(TEXT("Psycho early removal also hides its aura"), Visual->VisualState.bPsychoAura);
	Runtime->States.Reset();
	Runtime->UpdateItemVisuals();
	TestNull(TEXT("Unequipping last aura removes the actor"), Runtime->ItemVisuals.Get());
	TestTrue(TEXT("The old actor was destroyed"), Visual->IsActorBeingDestroyed());
	const auto PotionOnly = ASC->ApplyGameplayEffectSpecToSelf(*Spec.Data.Get());
	Runtime->UpdateItemVisuals();
	TestNotNull(TEXT("Psycho works without any relic equipped"), Runtime->ItemVisuals.Get());
	ASC->SetNumericAttributeBase(UWHCharacterAttributeSet::GetHealthAttribute(), 0.f);
	Runtime->UpdateItemVisuals();
	TestNull(TEXT("Death hides potion-only aura"), Runtime->ItemVisuals.Get());
	Runtime->ResetRuntime();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWHItemVisualOptimizationTest, "ProjectWH.Item.Visuals.Optimization",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWHItemVisualOptimizationTest::RunTest(const FString& Parameters)
{
	const bool bPreviouslyVisible = AWHItemEffectVisualActor::bShowCharacterAurasForTests;
	AWHItemEffectVisualActor::bShowCharacterAurasForTests = true;
	ON_SCOPE_EXIT { AWHItemEffectVisualActor::bShowCharacterAurasForTests = bPreviouslyVisible; };
	PreloadVisualTestMaterials();
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	ON_SCOPE_EXIT { World->DestroyWorld(false); GEngine->DestroyWorldContext(World); };
	FActorSpawnParameters Spawn;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	auto* Pawn = World->SpawnActor<AWHCharacter>(Spawn);
	const float HalfHeight = Pawn->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	auto* FloorActor = World->SpawnActor<AActor>(Spawn);
	auto* Floor = NewObject<UBoxComponent>(FloorActor);
	FloorActor->SetRootComponent(Floor);
	Floor->SetBoxExtent(FVector(2000.f, 2000.f, 10.f));
	Floor->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Floor->SetCollisionResponseToAllChannels(ECR_Block);
	Floor->RegisterComponent();
	FloorActor->SetActorLocation(FVector(0.f, 0.f, -HalfHeight - 10.f));
	auto* Visual = World->SpawnActor<AWHItemEffectVisualActor>(Spawn);
	FWHItemVisualState State;
	State.TargetPawn = Pawn;
	State.DefenseRadius = State.PlagueRadius = 400.f;
	State.SuppressionRadius = 500.f;
	State.bZombieAura = State.bPsychoAura = State.bSealAura = true;
	State.GrimoireStacks = 5;
	Visual->SetVisualState(State);
	if (!TestNotNull(TEXT("All materials were preloaded"), Visual->GroundDecal.Get())) return false;
	TestTrue(TEXT("Ground trace finds the test floor"), Visual->GroundDecal->IsVisible());
	World->SendAllEndOfFrameUpdates();
	TestTrue(TEXT("Render-state counter observes an actual decal render state"), Visual->GroundDecal->IsRenderStateCreated());
	TestTrue(TEXT("Render-state counter observes an actual billboard render state"), Visual->PsychoBillboard->IsRenderStateCreated());
	int32 DirtyCount = 0;
	const FDelegateHandle DirtyHandle = UActorComponent::MarkRenderStateDirtyEvent.AddLambda(
		[Visual, &DirtyCount](UActorComponent& Component) { if (Component.GetOwner() == Visual) ++DirtyCount; });
	ON_SCOPE_EXIT { UActorComponent::MarkRenderStateDirtyEvent.Remove(DirtyHandle); };
	const uint32 StartTraces = Visual->GroundTraceCount;
	for (int32 Frame = 0; Frame < 120; ++Frame)
	{
		World->TimeSeconds += 1.f / 60.f;
		State.PsychoHitAt = World->GetTimeSeconds();
		Visual->SetVisualState(State);
		Visual->Tick(1.f / 60.f);
		World->SendAllEndOfFrameUpdates();
	}
	TestEqual(TEXT("Stationary visuals and repeated hit accents do not recreate render state"), DirtyCount, 0);
	const uint32 TraceCount = Visual->GroundTraceCount - StartTraces;
	TestTrue(TEXT("Two seconds at 60 fps use at most 20 stationary ground queries"), TraceCount > 0 && TraceCount <= 20);
	AddInfo(FString::Printf(TEXT("120 frames with seven effects and 120 hit updates: render-state dirties=%d ground traces=%u"), DirtyCount, TraceCount));

	State.DefenseRadius = 450.f;
	Visual->SetVisualState(State);
	TestEqual(TEXT("Real radius changes still resize the decal"), Visual->GroundDecal->DecalSize.Y, 450.0);
	if (Visual->GroundDecal->IsRenderStateCreated())
		TestTrue(TEXT("Real size change dirties render state (counter is live)"), DirtyCount > 0);
	World->SendAllEndOfFrameUpdates();
	Pawn->SetActorLocation(FVector(100.f, 0.f, 0.f));
	const uint32 BeforeMove = Visual->GroundTraceCount;
	Visual->Tick(0.f);
	TestEqual(TEXT("Moving invalidates cached ground immediately"), Visual->GroundTraceCount, BeforeMove + 1);
	TestTrue(TEXT("Ground follows movement"), FMath::IsNearlyEqual(Visual->GroundDecal->GetComponentLocation().X, 100.0));
	Pawn->SetActorLocation(FVector(100.f, 0.f, 200.f));
	Visual->Tick(0.f);
	TestFalse(TEXT("Airborne movement hides ground immediately"), Visual->GroundDecal->IsVisible());
	Pawn->SetActorLocation(FVector(100.f, 0.f, 0.f));
	Visual->Tick(0.f);
	TestTrue(TEXT("Landing restores ground immediately"), Visual->GroundDecal->IsVisible());
	Floor->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	World->TimeSeconds += 0.11f;
	Visual->Tick(0.f);
	TestFalse(TEXT("Stationary cache detects a removed floor within its refresh interval"), Visual->GroundDecal->IsVisible());
	State = FWHItemVisualState();
	State.TargetPawn = Pawn;
	Visual->SetVisualState(State);
	TestFalse(TEXT("Deactivation hides retained billboard"), Visual->PsychoBillboard->IsVisible());
	const uint32 BeforeIdle = Visual->GroundTraceCount;
	World->TimeSeconds += 1.f;
	Visual->Tick(0.f);
	TestEqual(TEXT("No active ground means no ground queries"), Visual->GroundTraceCount, BeforeIdle);
	return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWHItemVisualStreamingTest, "ProjectWH.Item.Visuals.Streaming",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWHItemVisualStreamingTest::RunTest(const FString& Parameters)
{
	const bool bPreviouslyVisible = AWHItemEffectVisualActor::bShowCharacterAurasForTests;
	AWHItemEffectVisualActor::bShowCharacterAurasForTests = true;
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	FActorSpawnParameters Spawn;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	auto* Pawn = World->SpawnActor<AWHCharacter>(Spawn);
	auto* Live = World->SpawnActor<AWHItemEffectVisualActor>(Spawn);
	auto* Expired = World->SpawnActor<AWHItemEffectVisualActor>(Spawn);
	auto* Deleted = World->SpawnActor<AWHItemEffectVisualActor>(Spawn);
	const bool bColdLoad = !Live->GroundMaterial.IsValid();
	FWHItemVisualState State;
	State.TargetPawn = Pawn;
	State.DefenseRadius = 400.f;
	Live->SetVisualState(State);
	Expired->SetVisualState(State);
	if (bColdLoad)
	{
		TestTrue(TEXT("Unloaded material starts an asynchronous request"), Live->MaterialLoadHandle.IsValid());
		TestNull(TEXT("Cold activation does not synchronously create a decal"), Live->GroundDecal.Get());
	}
	// Change the desired effect while the original batch is still loading.
	State.bZombieAura = true;
	State.DefenseRadius = 0.f;
	Live->SetVisualState(State);
	Deleted->SetVisualState(State);
	const TSharedPtr<FStreamableHandle> CanceledLoad = Deleted->MaterialLoadHandle;
	TestFalse(TEXT("Cancellation also covers destruction before BeginPlay"), Deleted->HasActorBegunPlay());
	Deleted->Destroy();
	if (CanceledLoad)
		TestTrue(TEXT("Destruction cancels the actor's pending callback"), CanceledLoad->WasCanceled());
	State.bZombieAura = false;
	Expired->SetVisualState(State);
	const double StartedAt = FPlatformTime::Seconds();
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, World, Live, Expired, StartedAt, bColdLoad, bPreviouslyVisible]()
	{
		const bool bFinished = !Live->MaterialLoadHandle && !Expired->MaterialLoadHandle;
		if (!bFinished && FPlatformTime::Seconds() - StartedAt < 30.) return false;
		TestTrue(TEXT("Pending loads complete within timeout"), bFinished);
		TestNotNull(TEXT("Latest active effect is created after streaming"), Live->ZombieBillboard.Get());
		if (Live->ZombieBillboard)
			TestTrue(TEXT("Latest active effect is visible"), Live->ZombieBillboard->IsVisible());
		TestTrue(TEXT("Superseded ground effect stays hidden"), !Live->GroundDecal || !Live->GroundDecal->IsVisible());
		TestTrue(TEXT("Expired effect never reappears on completion"), !Expired->GroundDecal || !Expired->GroundDecal->IsVisible());
		if (bColdLoad)
			TestNull(TEXT("Expired cold effect did not allocate an unused component"), Expired->GroundDecal.Get());
		AddInfo(bColdLoad ? TEXT("Cold asynchronous load, state replacement, expiry and cancellation verified")
			: TEXT("Materials already loaded; immediate-load path verified (run Streaming alone for cold-load coverage)"));
		World->DestroyWorld(false);
		GEngine->DestroyWorldContext(World);
		AWHItemEffectVisualActor::bShowCharacterAurasForTests = bPreviouslyVisible;
		return true;
	}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWHItemVisualDisabledTest, "ProjectWH.Item.Visuals.DisabledAuras",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWHItemVisualDisabledTest::RunTest(const FString& Parameters)
{
	TestFalse(TEXT("Character aura visuals are off by default"), AWHItemEffectVisualActor::AreCharacterAurasVisible());
	PreloadVisualTestMaterials();
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	ON_SCOPE_EXIT { World->DestroyWorld(false); GEngine->DestroyWorldContext(World); };
	FActorSpawnParameters Spawn;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	auto* Pawn = World->SpawnActor<AWHCharacter>(Spawn);
	auto* PS = World->SpawnActor<APlayerState>(Spawn);
	Pawn->SetPlayerState(PS);
	auto* ASC = Pawn->GetAbilitySystemComponent();
	ASC->InitAbilityActorInfo(Pawn, Pawn);
	ASC->AddAttributeSetSubobject(CastChecked<UWHCharacterAttributeSet>(Pawn->GetDefaultSubobjectByName(TEXT("AttributeSet"))));
	ASC->SetNumericAttributeBase(UWHCharacterAttributeSet::GetMaxHealthAttribute(), 100.f);
	ASC->SetNumericAttributeBase(UWHCharacterAttributeSet::GetHealthAttribute(), 100.f);
	auto* Runtime = NewObject<UWHRelicRuntimeComponent>(PS);
	Runtime->RegisterComponent();
	Runtime->OwnerASC = ASC;
	auto Spec = ASC->MakeOutgoingSpec(UWHConsumableLifeStealEffect::StaticClass(), 1.f, ASC->MakeEffectContext());
	Spec.Data->SetSetByCallerMagnitude(FGameplayTag::RequestGameplayTag(TEXT("Data.Item.Duration")), 30.f);
	Spec.Data->SetSetByCallerMagnitude(FGameplayTag::RequestGameplayTag(TEXT("Data.Item.RuntimeMagnitude")), 0.15f);
	const auto Handle = ASC->ApplyGameplayEffectSpecToSelf(*Spec.Data.Get());
	Runtime->TrackZombieEffect(ASC, Handle);
	Runtime->UpdateItemVisuals();
	TestNull(TEXT("Potion effects alone do not spawn an invisible visual actor"), Runtime->ItemVisuals.Get());

	auto& Defense = Runtime->States.AddDefaulted_GetRef();
	Defense.Settings.AuraRadius = 400.f;
	Defense.Settings.AuraDefenseReduction = 5.f;
	auto& Suppression = Runtime->States.AddDefaulted_GetRef();
	Suppression.Settings.AuraRadius = 500.f;
	Suppression.Settings.AuraAttackPowerReductionPercent = 0.2f;
	auto& Plague = Runtime->States.AddDefaulted_GetRef();
	Plague.Settings.AuraRadius = 400.f;
	Plague.Settings.AuraDamagePerSecond = 5.f;
	Runtime->UpdateItemVisuals();
	auto* Visual = Runtime->ItemVisuals.Get();
	if (!TestNotNull(TEXT("Ground relics still spawn a visual actor"), Visual)) return false;
	TArray<UDecalComponent*> Decals;
	Visual->GetComponents(Decals);
	TestEqual(TEXT("Three ground decals remain available"), Decals.Num(), 3);
	TArray<UMaterialBillboardComponent*> Billboards;
	Visual->GetComponents(Billboards);
	TestEqual(TEXT("No character billboards are allocated"), Billboards.Num(), 0);
	TestTrue(TEXT("Defense ground radius is retained"), Visual->GetEffectState().DefenseRadius == 400.f);
	TestTrue(TEXT("Suppression ground radius is retained"), Visual->GetEffectState().SuppressionRadius == 500.f);
	TestTrue(TEXT("Plague ground radius is retained"), Visual->GetEffectState().PlagueRadius == 400.f);
	TestFalse(TEXT("Zombie state is not sent to the cosmetic actor"), Visual->GetEffectState().bZombieAura);
	TestFalse(TEXT("Psycho state is not sent to the cosmetic actor"), Visual->GetEffectState().bPsychoAura);

	Runtime->States.Reset();
	Runtime->UpdateItemVisuals();
	TestNull(TEXT("Removing ground relics removes the actor even while potions are active"), Runtime->ItemVisuals.Get());
	FWHItemVisualState DirectState;
	DirectState.TargetPawn = Pawn;
	DirectState.bZombieAura = DirectState.bPsychoAura = DirectState.bSealAura = true;
	DirectState.GrimoireStacks = 5;
	auto* DirectVisual = World->SpawnActor<AWHItemEffectVisualActor>(Spawn);
	DirectVisual->SetVisualState(DirectState);
	DirectVisual->GetComponents(Billboards);
	TestEqual(TEXT("Direct aura-only state also creates no billboards"), Billboards.Num(), 0);
	return true;
}
#endif
