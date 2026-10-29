#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "WHChampionRoomLinkComponent.generated.h"

class AWHChampionArena;
class UWHChampionCombatComponent;
class UWHRoomComponent;
class UWHRoomPhaseComponent;
class UWHRockfallComponent;

// 챔피언이 아니라 보스방 BP에 붙이는 연결 컴포넌트.
// Kill Boss가 생성해서 이 방에 등록한 챔피언에 전투 구역을 지정한다.
// 대포효 시작 신호를 방의 Phase2 요청으로 전달한다.
// 파괴형 낙석 사용 시에는 Rockfall 생성기를 직접 반복 호출한다.
// RoomPhase는 Boss Signal, 3페이즈 사용은 해제로 설정한다.
// 보스를 새로 생성하거나 체력, 공격 패턴, 일반 몬스터 설정을 변경하지 않는다.
UCLASS(ClassGroup=(Monster), meta=(BlueprintSpawnableComponent))
class PROJECTWH_API UWHChampionRoomLinkComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    UWHChampionRoomLinkComponent();

    // 방 안에 넣은 Child Actor Component의 이름. Actor 이름이나 Component Tag가 아니다.
    // 해당 컴포넌트의 Child Actor Class는 BP_WHChampionArena 계열이어야 한다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|Room Link")
    FName ArenaComponentName = TEXT("BP_WHChampionArena");

    // 방 밖에 따로 배치한 Arena를 쓸 때만 지정. 비워 두면 위 이름의 자손 액터를 사용한다.
    // 던전에서 방을 여러 개 생성할 때는 각 방의 자손 Arena를 쓰는 편이 안전하다.
    UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category="Monster|Boss|Room Link")
    TObjectPtr<AWHChampionArena> ArenaOverride;

    // 켜면 2페이즈부터 Rockfall 컴포넌트의 낙석 목록을 반복 생성한다.
    // 파괴 후 사라지는 보스 낙석 전용이다. 기존 PhaseRockfall의 재사용 기둥 규칙은 꺼야 한다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|Room Link|Rockfall")
    bool bUseDestructibleRockfall = false;

    // 첫 낙석은 2페이즈 시작 때 떨어지고, 다음 회차부터 이 간격을 사용한다. 단위는 초.
    // 한 회차의 개수와 낙석 종류는 방의 Rockfall 컴포넌트에서 조절한다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|Room Link|Rockfall", meta=(ClampMin="0.1", Units="s"))
    float DestructibleRockfallInterval = 7.f;

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
    // 등록 이벤트를 먼저 구독하고 기존 등록 목록도 확인해서 초기화 순서 차이를 처리한다.
    void HandleMonsterRegistered(AActor* Monster);
    void HandleRoomStateChanged(UWHRoomComponent* ChangedRoom);
    void RefreshLink();
    AWHChampionArena* ResolveArena() const;
    void DisconnectChampion();
    void StopLink();
    void RefreshRockfall();
    void SpawnRockfallWave();
    void StopRockfall();

    UFUNCTION()
    void HandleRoarStarted();

    TWeakObjectPtr<UWHRoomComponent> Room;
    TWeakObjectPtr<UWHRoomPhaseComponent> Phase;
    TWeakObjectPtr<UWHChampionCombatComponent> Champion;
    TWeakObjectPtr<AWHChampionArena> AssignedArena;
    TWeakObjectPtr<AWHChampionArena> PreviousArena;
    FTimerHandle RetryTimer;
    FTimerHandle RockfallTimer;
    TWeakObjectPtr<UWHRockfallComponent> Rockfall;
    int32 RockfallWaveNumber = 0;
    bool bRockfallRunning = false;
    bool bPhaseTwoRequested = false;
    bool bStopped = false;
    bool bWarnedArena = false;
    bool bWarnedMultiple = false;
};
