#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimNotifies/AnimNotify.h"
#include "WHAnimNotify_Footstep.generated.h"

/** 발소리 종류. 종류별 소리는 WH Audio 설정의 FootstepSounds */
UENUM(BlueprintType)
enum class EWHFootstepType : uint8
{
	Walk,
	WalkStop,
	Jog,
	JogStop,
	Run,
	RunStop,
	/** 노티파이에 안 씀. 캐릭터가 착지 순간 직접 재생 */
	Land
};

/**
 * 발이 땅에 닿는(뜨는) 프레임에 넣는 발소리. 그 발 위치에서 각 화면이 재생한다 (데디 서버는 안 함).
 * 블렌드스페이스에 쓰면 블렌드스페이스의 Notify Trigger Mode를 Highest Weighted Animation으로 둔다 (두 번 울리지 않게)
 */
UCLASS(meta = (DisplayName = "WH Footstep"))
class PROJECTWH_API UWHAnimNotify_Footstep : public UAnimNotify
{
	GENERATED_BODY()

public:
	virtual FString GetNotifyName_Implementation() const override;
	virtual void Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference) override;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Footstep")
	EWHFootstepType Type = EWHFootstepType::Jog;

	/** 소리 위치가 되는 뼈 (Foot_L, Foot_R). 비우면 메시 위치 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Footstep")
	FName FootBone;
};
