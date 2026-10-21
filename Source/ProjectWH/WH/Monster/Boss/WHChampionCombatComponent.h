#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameplayAbilitySpecHandle.h"
#include "WHChampionCombatComponent.generated.h"

class UGameplayAbility;
class UAbilitySystemComponent;
class AWHChampionArena;
class UAnimSequence;
class UAnimMontage;

// 늦게 화면에 들어온 클라이언트도 입장 연출의 현재 시점부터 재생하도록 상태 전달
USTRUCT()
struct FWHChampionEntranceState
{
    GENERATED_BODY()
    UPROPERTY() bool bPlaying = false;
    UPROPERTY() double StartedAt = 0.;
};

// 챔피언의 돌진, 후속 공격, 간보기 설정을 모아 둔 컴포넌트
// 챔피언 블루프린트에 추가한 뒤 기본값에서 거리와 시간, 사용할 능력을 지정
// 행동 판단은 챔피언 전용 컨트롤러와 전투 태스크에서 처리하므로 이것만 붙여서는 공격하지 않음
// 검 휘두르기, 내려찍기, 연속 공격은 몬스터의 기존 근접 공격 능력과 패턴 목록에서 설정
UCLASS(ClassGroup=(Monster), meta=(BlueprintSpawnableComponent))
class PROJECTWH_API UWHChampionCombatComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	UWHChampionCombatComponent();

    // 맵에 배치한 보스방 상자 지정. 지정하지 않으면 전투를 시작하지 않음
    // 블루프린트 기본값이 아니라 맵에 배치한 챔피언의 컴포넌트에서 선택
    UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category="Monster|Boss|Arena")
    TObjectPtr<AWHChampionArena> CombatArena;

    // 방에 첫 플레이어가 들어왔을 때 한 번 재생할 입장 동작
    // 원본 애니메이션은 수정하지 않고 임시 몽타주로 재생. 비우면 연출 없이 전투 시작
    // 방이 완전히 비었다가 다시 입장하면 다시 재생
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|Arena")
    TSoftObjectPtr<UAnimSequence> BattleEntranceAnimation;

    // 애니메이션 블루프린트에서 사용하는 전신 슬롯 이름
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|Arena")
    FName EntranceSlot = TEXT("DefaultSlot");

    // 입장 연출 속도. 이동과 공격은 연출 길이만큼 대기
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|Arena", meta=(ClampMin="0.1"))
    float EntrancePlayRate = 1.f;

    void BeginEntrance();
    void EndEntrance();
    bool IsEntrancePlaying() const { return EntranceState.bPlaying; }
    void UpdateEntrance();
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	// 켜면 피해를 받을 때 자동으로 거는 짧은 경직을 생략
	// 별도로 부여한 경직 태그나 넉백까지 막는 무적 설정은 아님
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|Reaction")
	bool bIgnoreDamageStagger = true;
	// 켜면 체력이 정해진 구간 아래로 내려갈 때 발생하는 대경직을 생략
	// 끄더라도 몬스터 본체의 체력 구간 경직 설정이 켜져 있어야 적용
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|Reaction")
	bool bIgnoreHealthStagger = true;

	// 돌진에 사용할 공격 능력 클래스. 몽타주를 직접 넣는 칸이 아님
	// 실제 이동과 공격 판정은 지정한 능력에서 처리. 비워 두면 걸어서 접근
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|Approach")
	TSubclassOf<UGameplayAbility> ApproachAbilityClass;
	// 돌진 뒤 이어질 발구르기 능력 클래스
	// 돌진 능력이 정상 종료해야 실행. 피격 취소나 제한 시간 초과 시에는 생략
	// 정상 종료 여부만 확인하므로 플레이어 명중 여부와는 별개. 비워 두면 간보기로 전환
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|Approach")
	TSubclassOf<UGameplayAbility> ChargeFollowupAbilityClass;
	// 돌진을 사용할 최소 수평 거리. 단위는 센티미터, 600이면 약 6미터
	// 근접 공격이 가능하면 돌진보다 근접 공격을 먼저 선택
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|Approach", meta=(ClampMin="0", Units="cm"))
	float ApproachMinDistance = 600.f;
	// 돌진을 사용할 최대 수평 거리. 최소 거리 이상으로 설정
	// 이 범위 안이어도 대상이 보여야 사용. 범위를 벗어나면 걸어서 접근
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|Approach", meta=(ClampMin="0", Units="cm"))
	float ApproachMaxDistance = 1500.f;
	// 돌진 시작 시점부터 다음 돌진까지 기다리는 시간. 단위는 초
	// 돌진이 중간에 취소돼도 이미 시작된 대기 시간은 유지
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|Approach", meta=(ClampMin="0", Units="s"))
	float ApproachCooldown = 8.f;

    // 접근할 때 걷는 속도의 상한. 기본 전진 걷기 모션의 보폭에 맞춘 값
    // 실제 이동 속도 능력치가 더 낮으면 그 값을 사용해서 감속 효과 유지
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|Movement", meta=(ClampMin="1", Units="cm/s"))
    float ApproachWalkSpeed = 410.f;

    // 상대를 바라보며 옆·뒤로 간볼 때의 속도 상한
    // 앞뒤 이동 모두 같은 달리기 속도를 쓰지 않도록 접근 속도와 분리
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|Movement", meta=(ClampMin="1", Units="cm/s"))
    float WatchWalkSpeed = 175.f;

	// 공격 후 상대 주변에서 간보는 시간의 최솟값. 단위는 초
	// 매번 최소와 최대 사이에서 시간을 뽑음. 대상이 멀어지면 일찍 접근으로 전환
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|Watch", meta=(ClampMin="0.1", Units="s"))
	float WatchMinDuration = 1.2f;
	// 간보기 시간의 최댓값. 최소 시간 이상으로 설정
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|Watch", meta=(ClampMin="0.1", Units="s"))
	float WatchMaxDuration = 2.2f;
	// 간보기 목적지를 계산할 때 사용할 대상과의 거리. 단위는 센티미터
	// 옆 이동량과 바닥 보정도 더해지므로 실제 거리를 정확히 고정하는 값은 아님
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|Watch", meta=(ClampMin="1", Units="cm"))
	float WatchDistance = 300.f;
	// 간보기 목적지에 더할 옆 이동량. 단위는 센티미터
	// 간보기 시작 시 좌우 중 하나를 선택하고 이동할 바닥이 없으면 방향을 바꿈
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|Watch", meta=(ClampMin="0", Units="cm"))
	float StrafeStep = 140.f;

	// 공격 하나가 끝나기를 기다리는 최대 시간. 단위는 초
	// 근접, 돌진, 발구르기에 각각 적용. 넘으면 능력을 취소하고 간보기로 전환
	// 정상 공격 도중 끊기지 않도록 가장 긴 공격보다 여유 있게 설정
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss", meta=(ClampMin="1", Units="s"))
	float ActionTimeout = 12.f;

	// 서버에서 돌진 능력을 찾아 반환. 아직 없으면 한 번 부여
	FGameplayAbilitySpecHandle GetApproachHandle(UAbilitySystemComponent* ASC);
	// 서버에서 후속 발구르기 능력을 찾아 반환. 클래스가 비어 있으면 사용하지 않음
	FGameplayAbilitySpecHandle GetChargeFollowupHandle(UAbilitySystemComponent* ASC);
	// 행동이 취소돼도 돌진 대기 시간은 유지
	double NextApproachTime = 0.;
protected:
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
    UPROPERTY(ReplicatedUsing=OnRep_EntranceState)
    FWHChampionEntranceState EntranceState;
    UPROPERTY(Transient)
    TObjectPtr<UAnimMontage> EntranceMontage;
    UFUNCTION()
    void OnRep_EntranceState();
    double EntranceEndsAt = 0.;
	// 이 컴포넌트가 새로 부여한 능력만 종료 때 회수
	TWeakObjectPtr<UAbilitySystemComponent> GrantedASC;
	TArray<FGameplayAbilitySpecHandle> GrantedHandles;
	FGameplayAbilitySpecHandle GetOrGrant(UAbilitySystemComponent* ASC, TSubclassOf<UGameplayAbility> AbilityClass);
};
