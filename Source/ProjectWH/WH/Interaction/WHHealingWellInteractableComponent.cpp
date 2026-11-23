#include "WHHealingWellInteractableComponent.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerState.h"
#include "Net/UnrealNetwork.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "TimerManager.h"
#include "WH/AbilitySystem/Attribute/WHCharacterAttributeSet.h"
#include "WH/Characters/WHCharacter.h"
#include "WHHealingWellEffect.h"

UWHHealingWellInteractableComponent::UWHHealingWellInteractableComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	SetIsReplicatedByDefault(true);
	InteractionText = NSLOCTEXT("WHHealingWell", "Use", "우물에서 회복");
	HealingVFX = TSoftObjectPtr<UNiagaraSystem>(FSoftObjectPath(TEXT(
		"/Game/Fab/Free_Spells/VFX_Niagara/NS_Free_Spells_Buff_Healing.NS_Free_Spells_Buff_Healing")));
}

void UWHHealingWellInteractableComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UWHHealingWellInteractableComponent, UsedPlayers);
	DOREPLIFETIME(UWHHealingWellInteractableComponent, WaterState);
}

void UWHHealingWellInteractableComponent::BeginPlay()
{
	Super::BeginPlay();
	ResolveWaterSurface();
	UpdateWaterSurface();
}

void UWHHealingWellInteractableComponent::TickComponent(float DeltaTime, ELevelTick TickType,
	FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	UpdateWaterSurface();
}

bool UWHHealingWellInteractableComponent::CanInteract(const APawn* Instigator) const
{
	const AWHCharacter* Character = Cast<AWHCharacter>(Instigator);
	const APlayerState* PlayerState = Character ? Character->GetPlayerState() : nullptr;
	const UAbilitySystemComponent* ASC = Character
		? UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Character) : nullptr;
	if (!PlayerState || !ASC || UsedPlayers.Contains(PlayerState))
	{
		return false;
	}

	const float Health = ASC->GetNumericAttribute(UWHCharacterAttributeSet::GetHealthAttribute());
	const float MaxHealth = ASC->GetNumericAttribute(UWHCharacterAttributeSet::GetMaxHealthAttribute());
	return Health > 0.f && MaxHealth > 0.f && HealRatio > 0.f;
}

void UWHHealingWellInteractableComponent::Interact(APawn* Instigator)
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || !CanInteract(Instigator))
	{
		return;
	}

	UAbilitySystemComponent* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Instigator);
	const float Health = ASC->GetNumericAttribute(UWHCharacterAttributeSet::GetHealthAttribute());
	const float MaxHealth = ASC->GetNumericAttribute(UWHCharacterAttributeSet::GetMaxHealthAttribute());
	const float Amount = FMath::Min(FMath::Max(0.f, MaxHealth - Health),
		MaxHealth * FMath::Clamp(HealRatio, 0.f, 1.f));
	if (Amount > 0.f)
	{
		const FGameplayTag HealTag = FGameplayTag::RequestGameplayTag(TEXT("Data.HealingWell.Amount"), false);
		if (!HealTag.IsValid())
		{
			return;
		}

		const FGameplayEffectSpecHandle Spec = ASC->MakeOutgoingSpec(
			UWHHealingWellEffect::StaticClass(), 1.f, ASC->MakeEffectContext());
		if (!Spec.IsValid())
		{
			return;
		}
		Spec.Data->SetSetByCallerMagnitude(HealTag, Amount);
		ASC->ApplyGameplayEffectSpecToSelf(*Spec.Data.Get());
		if (ASC->GetNumericAttribute(UWHCharacterAttributeSet::GetHealthAttribute()) <= Health)
		{
			return;
		}
	}

	// Full health still counts as using the well once.
	UsedPlayers.AddUnique(Instigator->GetPlayerState());
	StartWaterDrop();
	Multicast_PlayHealingVFX(Instigator);
}

void UWHHealingWellInteractableComponent::ResolveWaterSurface()
{
	if (WaterSurface.IsValid() || !GetOwner())
	{
		return;
	}

	TArray<UStaticMeshComponent*> Meshes;
	GetOwner()->GetComponents(Meshes);
	for (UStaticMeshComponent* Mesh : Meshes)
	{
		if (Mesh && Mesh->GetFName() == WaterSurfaceComponentName)
		{
			WaterSurface = Mesh;
			InitialWaterRelativeLocation = Mesh->GetRelativeLocation();
			return;
		}
	}
}

float UWHHealingWellInteractableComponent::GetServerTime() const
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return 0.f;
	}
	const AGameStateBase* GameState = World->GetGameState();
	return GameState ? GameState->GetServerWorldTimeSeconds() : World->GetTimeSeconds();
}

float UWHHealingWellInteractableComponent::GetCurrentWaterOffset() const
{
	const float Duration = FMath::Max(0.1f, WaterDropDuration);
	const float Alpha = FMath::Clamp((GetServerTime() - WaterState.StartServerTime) / Duration, 0.f, 1.f);
	return FMath::Lerp(WaterState.StartOffset, WaterState.TargetOffset, Alpha);
}

void UWHHealingWellInteractableComponent::UpdateWaterSurface()
{
	ResolveWaterSurface();
	if (USceneComponent* Surface = WaterSurface.Get())
	{
		Surface->SetRelativeLocation(InitialWaterRelativeLocation + FVector(0.f, 0.f, GetCurrentWaterOffset()));
	}
	if (GetCurrentWaterOffset() <= WaterState.TargetOffset + KINDA_SMALL_NUMBER)
	{
		SetComponentTickEnabled(false);
	}
}

void UWHHealingWellInteractableComponent::OnRep_WaterState()
{
	UpdateWaterSurface();
	if (GetCurrentWaterOffset() > WaterState.TargetOffset + KINDA_SMALL_NUMBER)
	{
		SetComponentTickEnabled(true);
	}
}

void UWHHealingWellInteractableComponent::StartWaterDrop()
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || WaterDropPerUse <= 0.f)
	{
		return;
	}

	const float NewTarget = FMath::Max(-FMath::Max(0.f, MaxWaterDrop),
		WaterState.TargetOffset - WaterDropPerUse);
	if (NewTarget >= WaterState.TargetOffset)
	{
		return;
	}

	const float CurrentOffset = GetCurrentWaterOffset();
	WaterState.StartOffset = CurrentOffset;
	WaterState.TargetOffset = NewTarget;
	WaterState.StartServerTime = GetServerTime();
	SetComponentTickEnabled(true);
	GetOwner()->ForceNetUpdate();
}

void UWHHealingWellInteractableComponent::Multicast_PlayHealingVFX_Implementation(APawn* Instigator)
{
	if (GetNetMode() == NM_DedicatedServer || !IsValid(Instigator) || !Instigator->GetRootComponent())
	{
		return;
	}

	UNiagaraSystem* System = HealingVFX.LoadSynchronous();
	if (!System)
	{
		return;
	}

	UNiagaraComponent* Effect = UNiagaraFunctionLibrary::SpawnSystemAttached(
		System, Instigator->GetRootComponent(), NAME_None, HealingVFXOffset,
		FRotator::ZeroRotator, FVector(FMath::Max(0.01f, HealingVFXScale)),
		EAttachLocation::KeepRelativeOffset, true, ENCPoolMethod::None);
	if (Effect && GetWorld())
	{
		FTimerHandle StopHandle;
		GetWorld()->GetTimerManager().SetTimer(StopHandle,
			FTimerDelegate::CreateWeakLambda(Effect, [Effect]() { Effect->Deactivate(); }),
			FMath::Max(0.1f, HealingVFXDuration), false);
	}
}
