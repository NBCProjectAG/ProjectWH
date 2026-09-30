#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WHInteractableComponent.h"
#include "WHPartyBoard.generated.h"

class UBoxComponent;
class UStaticMeshComponent;
class UWHPartyBoardWidget;

/** F → 이 플레이어 화면에 파티 창 (방 목록 / 파티 만들기 / 참가) */
UCLASS(ClassGroup = (WH), meta = (BlueprintSpawnableComponent))
class PROJECTWH_API UWHPartyBoardComponent : public UWHInteractableComponent
{
	GENERATED_BODY()

public:
	UWHPartyBoardComponent();

	virtual void Interact(APawn* Instigator) override;

protected:
	/** 기본 /Game/WH/UI/Party/WBP_WHPartyBoard */
	UPROPERTY(EditAnywhere, Category = "WH|Party")
	TSubclassOf<UWHPartyBoardWidget> PartyBoardWidgetClass;
};

/**
 * AWHPartyBoard — 허브(L_Hub)에서 파티를 꾸리는 오브젝트.
 * 방을 만들거나 참가하면 L_Lobby(대기실)로 간다. 메시는 BP 자식이나 배치한 인스턴스에서.
 */
UCLASS()
class PROJECTWH_API AWHPartyBoard : public AActor
{
	GENERATED_BODY()

public:
	AWHPartyBoard();

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Party")
	TObjectPtr<UBoxComponent> Box;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Party")
	TObjectPtr<UStaticMeshComponent> Mesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Party")
	TObjectPtr<UWHPartyBoardComponent> PartyBoardComponent;
};
