#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WHInteractableComponent.h"
#include "WHRecordKeeper.generated.h"

class UCapsuleComponent;
class USkeletalMeshComponent;

/** F → 이 플레이어 화면에 기록 보관소 창 (Message.Record.ArchiveOpened) */
UCLASS(ClassGroup = (WH), meta = (BlueprintSpawnableComponent))
class PROJECTWH_API UWHRecordKeeperComponent : public UWHInteractableComponent
{
	GENERATED_BODY()

public:
	UWHRecordKeeperComponent();

	virtual void Interact(APawn* Instigator) override;
};

/**
 * AWHRecordKeeper — 허브(L_Hub)의 기록 보관소 NPC (RECORDS.md §1).
 * 창 내용(통계/도감/업적/시드)은 UI가 UWHRecordSubsystem에서 읽는다. 메시는 BP 자식에서.
 */
UCLASS()
class PROJECTWH_API AWHRecordKeeper : public AActor
{
	GENERATED_BODY()

public:
	AWHRecordKeeper();

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Record")
	TObjectPtr<UCapsuleComponent> Capsule;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Record")
	TObjectPtr<USkeletalMeshComponent> Mesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Record")
	TObjectPtr<UWHRecordKeeperComponent> RecordKeeperComponent;
};
