#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WHChampionArena.generated.h"

class UBoxComponent;

// 맵에 배치해서 보스방의 전투 범위를 지정하는 상자
// 상자 크기와 위치를 방에 맞춘 뒤 챔피언 컴포넌트의 전투 구역에 연결
// 충돌이나 시야가 아니라 플레이어 중심 위치로 입장과 퇴장을 판정
// 일반 몬스터의 감지 설정에는 관여하지 않음
UCLASS()
class PROJECTWH_API AWHChampionArena : public AActor
{
    GENERATED_BODY()
public:
    AWHChampionArena();
protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
    void LinkRoomMonster(AActor* Monster);
    TWeakObjectPtr<class UWHRoomComponent> OwningRoom;
public:
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Monster|Boss|Arena")
    TObjectPtr<UBoxComponent> Bounds;

    // 회전과 크기 변경을 포함해 상자 안에 있는지 확인. 경계도 방 안으로 취급
    bool ContainsLocation(const FVector& Location) const;
};
