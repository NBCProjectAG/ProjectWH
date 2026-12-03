#include "WHAnimNotify_Footstep.h"

#include "WHAudioSettings.h"
#include "Components/SkeletalMeshComponent.h"
#include "Kismet/GameplayStatics.h"

FString UWHAnimNotify_Footstep::GetNotifyName_Implementation() const
{
	return FString::Printf(TEXT("Footstep %s"), *StaticEnum<EWHFootstepType>()->GetNameStringByValue(static_cast<int64>(Type)));
}

void UWHAnimNotify_Footstep::Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	Super::Notify(MeshComp, Animation, EventReference);

	UWorld* World = MeshComp ? MeshComp->GetWorld() : nullptr;
	if (!World || World->GetNetMode() == NM_DedicatedServer)
	{
		return;
	}

	const UWHAudioSettings* Settings = GetDefault<UWHAudioSettings>();
	USoundBase* Sound = Settings->GetFootstepSound(Type);
	if (!Sound)
	{
		return;
	}

	const FVector Location = FootBone.IsNone() ? MeshComp->GetComponentLocation() : MeshComp->GetSocketLocation(FootBone);
	UGameplayStatics::PlaySoundAtLocation(World, Sound, Location, FRotator::ZeroRotator, 1.0f, 1.0f, 0.0f, Settings->GetFootstepAttenuation());
}
