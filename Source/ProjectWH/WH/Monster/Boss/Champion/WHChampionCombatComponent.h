#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameplayAbilitySpecHandle.h"
#include "WHChampionCombatComponent.generated.h"

class UGameplayAbility;
class UGameplayEffect;
class UAbilitySystemComponent;
class AWHChampionArena;
class UAnimSequence;
class UAnimMontage;

// 이번 돌진의 종료 결과로 후속 동작 선택. 적중 없이 시간이 끝나면 발구르기 생략
UENUM(BlueprintType)
enum class EWHChampionChargeResult : uint8
{
    None, TimedOut, SolidWall, BrokenWall, Interrupted,
    // 기존 결과 값은 유지. 회피 무적으로 지나간 경우도 빗나감으로 처리
    Missed
};

// 늦게 화면에 들어온 클라이언트도 입장 연출의 현재 시점부터 재생하도록 상태 전달
USTRUCT()
struct FWHChampionEntranceState
{
    GENERATED_BODY()
    UPROPERTY() bool bPlaying = false;
    UPROPERTY() double StartedAt = 0.;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FWHChampionPhaseTwoEvent);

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

    // 실제로 생성된 플레이어 장판에 들어갔을 때만 백스텝. 간보기·접근 중에만 판단한다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|Backstep")
    bool bEnableHazardBackstep = true;
    // 원본 자세를 보존한 루트 모션 전용 몽타주. 이동량 180cm 기준 에셋을 사용한다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|Backstep")
    TSoftObjectPtr<UAnimMontage> BackstepMontage;
    // 장판을 인식한 뒤 반응까지 기다리는 실제 시간. 공격 중에는 이 시간이 쌓이지 않는다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|Backstep", meta=(ClampMin="0", Units="s"))
    float BackstepReactionDelay = .3f;
    // 시작 시점부터 재사용까지의 시간. 같은 장판 때문에 연속으로 뛰지 않게 제한한다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|Backstep", meta=(ClampMin="0.1", Units="s"))
    float BackstepCooldown = 5.f;
    // 최대 후퇴 거리. 뒤가 막혔거나 장판 밖에 착지할 수 없으면 발동하지 않는다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|Backstep", meta=(ClampMin="50", ClampMax="600", Units="cm"))
    float BackstepDistance = 360.f;
    // 모션 전체 재생속도. 루트 이동도 같은 속도로 따라간다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|Backstep", meta=(ClampMin="0.1"))
    float BackstepPlayRate = 1.5f;
    // 착지할 때 보스 캡슐과 장판 사이에 더 확보할 거리. 다른 장판도 함께 확인한다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|Backstep", meta=(ClampMin="0", Units="cm"))
    float BackstepSafetyMargin = 30.f;
    // 뒤쪽이 막히거나 장판에서 벗어날 수 없으면 기존 돌진으로 반격. 돌진 거리·시야·쿨타임은 그대로 검사한다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|Backstep")
    bool bEnableHazardCharge = true;
    // 장판 대응에서만 포효를 생략하고 돌진 준비부터 재생하기 위한 일회성 요청.
    bool bHazardChargeRequested = false;
    FGameplayAbilitySpecHandle GetBackstepHandle(UAbilitySystemComponent* ASC);


    // 체력 비율이 이 값 이하가 되면 2페이즈 예약. 현재 공격 연계와 기상이 끝난 뒤 대포효 시작
    // 0.5는 최대 체력의 50%. 체력이 회복돼도 이미 예약한 전환은 유지
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|Phase2", meta=(ClampMin="0.01", ClampMax="1"))
    float PhaseTwoHealthRatio = .5f;
    // 기존 포효·발구르기와 분리한 전환용 몽타주. 비어 있으면 전환을 시작하지 않음
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|Phase2")
    TSoftObjectPtr<UAnimMontage> PhaseTwoRoarMontage;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|Phase2", meta=(ClampMin="0.1"))
    float PhaseTwoRoarPlayRate = 1.f;

    // 몽타주 기준 첫 압력파 시점. 발 디딤 뒤 포효를 시작하는 구간에 맞춘다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|Phase2|Roar", meta=(ClampMin="0"))
    float RoarPulseStartTime = 1.0f;

    // 몽타주 기준 마지막 방출 시점. Idle 복귀 구간에는 새 파동을 만들지 않는다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|Phase2|Roar", meta=(ClampMin="0"))
    float RoarPulseEndTime = 3.0f;

    // 파동 방출 간격(실제 초). 너무 짧으면 이전 밀어내기가 끝난 뒤 다음 파동부터 적용.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|Phase2|Roar", meta=(ClampMin="0.1"))
    float RoarPulseInterval = .35f;

    // 밀어내기를 멈출 거리(cm). 보스와 플레이어 중심의 수평 거리 기준. 밖에서는 더 밀지 않는다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|Phase2|Roar", meta=(ClampMin="1"))
    float RoarPushLimitRadius = 650.f;

    // 파동 하나당 밀 거리(cm). 제한 거리까지 남은 거리보다 크면 남은 만큼만 이동.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|Phase2|Roar", meta=(ClampMin="0"))
    float RoarPushDistance = 120.f;

    // 한 번 밀리는 시간(초). 벽 충돌은 CharacterMovement가 처리하고 입력 설정은 바꾸지 않는다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|Phase2|Roar", meta=(ClampMin="0.05"))
    float RoarPushDuration = .22f;

    // 파동이 제한 반경까지 퍼지는 시간(초). 보이는 파동이 도달할 때 한 번 밀어낸다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|Phase2|Roar", meta=(ClampMin="0.1"))
    float RoarPulseTravelTime = .65f;

    // 전진 접근 속도 배율. 1.5면 기존보다 50% 빠름. 좌우 간보기와 돌진 기술 속도는 별도
    // 현재 이동 속도 능력치에도 같은 배율을 적용하므로 감속 효과는 유지
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|Phase2", meta=(ClampMin="1"))
    float PhaseTwoApproachSpeedMultiplier = 1.5f;
    UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Replicated, Category="Monster|Boss|Phase2")
    bool bPhaseTwo = false;
    // 맵 기믹은 추후 여기에 연결. 서버에서 대포효 시작 / 정상 완료 시 한 번씩 알림
    UPROPERTY(BlueprintAssignable, Category="Monster|Boss|Phase2")
    FWHChampionPhaseTwoEvent OnPhaseTwoRoarStarted;
    UPROPERTY(BlueprintAssignable, Category="Monster|Boss|Phase2")
    FWHChampionPhaseTwoEvent OnPhaseTwoStarted;
    void UpdatePhaseTwoRequest();
    bool IsPhaseTwoPending() const { return bPhaseTwoPending && !bPhaseTwo; }
    void CompletePhaseTwo();
    FGameplayAbilitySpecHandle GetPhaseTwoHandle(UAbilitySystemComponent* ASC);


    // 2페이즈 전용 광역 3연속 발구르기. 기존 돌진 후 단발 발구르기와 별개 패턴.
    // 기본 모션 착지는 1.2 / 2.2 / 5.2초. 아래 간격에 맞춰 타격 사이 재생속도를 조절한다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|TripleStomp")
    bool bEnableTripleStomp = true;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|TripleStomp")
    TSoftObjectPtr<UAnimMontage> TripleStompMontage;
    // 1타가 땅을 찍은 순간부터 2타가 찍히기까지의 실제 시간(초). 기본 1초.
    // 짧게 주면 1~2타 사이 모션이 빨라진다. 충격파도 발 착지에 맞춰 함께 발생한다.
    // 이미 시작한 발구르기에는 적용하지 않고 다음 발동부터 사용한다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|TripleStomp", meta=(ClampMin="0.1", Units="s"))
    float TripleStompFirstToSecondInterval = 1.f;
    // 2타 착지부터 3타 착지까지의 실제 시간(초). 기본 3초.
    // 첫 준비 동작과 마지막 회복 속도는 유지하고, 이 구간만 늘리거나 줄인다.
    // 값을 늘려도 행동 트리가 도중에 끊지 않도록 전체 패턴 대기시간도 함께 계산한다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|TripleStomp", meta=(ClampMin="0.1", Units="s"))
    float TripleStompSecondToThirdInterval = 3.f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|TripleStomp")
    TSoftClassPtr<UGameplayEffect> TripleStompDamageEffect;
    // 능력 시작 기준 재사용 시간. 발구르기 재생 시간도 포함하며 기본값은 25초.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|TripleStomp", meta=(ClampMin="12", Units="s"))
    float TripleStompCooldown = 25.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|TripleStomp", meta=(ClampMin="0", ClampMax="1"))
    float TripleStompSelectionChance = .35f;
    // 사용 거리 상한. 실제 선택은 1타 반경에서 1m 안쪽까지로 제한하고 발 위치 기준으로 확인.
    // 반경을 변경하면 사용 가능 거리도 같이 줄어들며, 다른 공격 도중에는 끼워 넣지 않음.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|TripleStomp", meta=(ClampMin="1", Units="cm"))
    float TripleStompStartDistance = 1800.f;
    // 1·2타 반경(cm). 3타는 Combat Arena의 가장 먼 모서리까지 계산해 방 전체를 덮음.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|TripleStomp", meta=(ClampMin="1", Units="cm"))
    float TripleStompFirstRadius = 600.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|TripleStomp", meta=(ClampMin="1", Units="cm"))
    float TripleStompSecondRadius = 1200.f;
    // X=1타, Y=2타, Z=3타. 몬스터 공격력에 각각 곱하는 배율.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|TripleStomp")
    FVector TripleStompDamageMultipliers = FVector(1.f,1.25f,1.75f);
    // 실제 판정과 시각 효과가 공유하는 전파 속도(cm/s). 순간 전체 피해가 아님.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|TripleStomp", meta=(ClampMin="100", Units="cm/s"))
    float TripleStompWaveSpeed = 1200.f;
    // 파동 도착 시 발이 바닥에서 이 높이 이상 떠 있으면 점프로 피함. 회피 무적도 그대로 적용.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|TripleStomp", meta=(ClampMin="1", Units="cm"))
    float TripleStompJumpClearance = 40.f;
    double NextTripleStompTime = 0.;
    FGameplayAbilitySpecHandle GetTripleStompHandle(UAbilitySystemComponent* ASC);

    // 2페이즈 공중 내려찍기. 상승 중 대상 위치를 따라가고 최고점에서 착지 지점을 고정
    // 착지 한 번에만 피해를 적용하며, 끝나면 돌진으로 연계. 일반 몬스터에는 사용하지 않음
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|JumpSlam")
    bool bEnableJumpSlam = true;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|JumpSlam")
    TSoftObjectPtr<UAnimMontage> JumpSlamMontage;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|JumpSlam")
    TSoftClassPtr<UGameplayEffect> JumpSlamDamageEffect;
    // 경고 원과 착지 피해가 공유하는 반경. 300이면 반경 3m, 직경 6m
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|JumpSlam", meta=(ClampMin="1", Units="cm"))
    float JumpSlamRadius = 300.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|JumpSlam", meta=(ClampMin="0"))
    float JumpSlamDamageMultiplier = 1.5f;
    // 캡슐의 실제 도약 높이. 포즈에 남아 있는 무릎 접기는 별도로 유지
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|JumpSlam", meta=(ClampMin="1", Units="cm"))
    float JumpSlamHeight = 300.f;
    // 아래 시각은 몽타주 원본 초 기준. 재생 속도를 바꾸면 이동과 피해 시각도 같이 조절
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|JumpSlam", meta=(ClampMin="0"))
    float JumpSlamTakeoffTime = .5f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|JumpSlam", meta=(ClampMin="0"))
    float JumpSlamApexTime = 1.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|JumpSlam", meta=(ClampMin="0"))
    float JumpSlamLandingTime = 1.55f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|JumpSlam", meta=(ClampMin="0.1"))
    float JumpSlamPlayRate = 1.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|JumpSlam", meta=(ClampMin="0", Units="s"))
    float JumpSlamCooldown = 12.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|JumpSlam", meta=(ClampMin="0", Units="cm"))
    float JumpSlamMinDistance = 350.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|JumpSlam", meta=(ClampMin="1", Units="cm"))
    float JumpSlamMaxDistance = 2500.f;
    // 중간 거리에서의 공중 시간 기준. 최소~중간~최대 거리 사이를 연속 보간
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|JumpSlam", meta=(ClampMin="1", Units="cm"))
    float JumpSlamReferenceDistance = 1500.f;
    // 준비와 회복을 제외한 공중 시간. 발동 시 거리로 한 번 결정해서 비행 중 속도가 튀지 않게 함
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|JumpSlam", meta=(ClampMin="0.1", Units="s"))
    float JumpSlamNearFlightTime = .85f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|JumpSlam", meta=(ClampMin="0.1", Units="s"))
    float JumpSlamReferenceFlightTime = 1.05f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|JumpSlam", meta=(ClampMin="0.1", Units="s"))
    float JumpSlamFarFlightTime = 1.575f;
    // 돌진과 공중 내려찍기가 모두 가능할 때 내려찍기를 고를 확률
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|JumpSlam", meta=(ClampMin="0", ClampMax="1"))
    float JumpSlamSelectionChance = .5f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|JumpSlam")
    bool bJumpSlamFollowWithCharge = true;
    FGameplayAbilitySpecHandle GetJumpSlamHandle(UAbilitySystemComponent* ASC);
    // 피해 없는 착지 충격파. 경고 원 없이 착지 순간 바깥으로 퍼지며 한 번만 비틀거리게 함
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|JumpSlam", meta=(ClampMin="0", Units="cm"))
    float JumpShockwaveRadius = 900.f;
    // 중심에서 최대 반경까지 퍼지는 실제 시간
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|JumpSlam", meta=(ClampMin="0.05", Units="s"))
    float JumpShockwaveTravelTime = .35f;
    // 기존 경직 효과에 전달할 지속시간. 충격파는 체력을 깎지 않음
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|JumpSlam", meta=(ClampMin="0", Units="s"))
    float JumpShockwaveStaggerTime = .65f;
    double NextJumpSlamTime = 0.;

    // 검→발차기→돌진 연계. GA 근접 패턴의 SwordKickCharge 항목에서 선택 확률 조절
    // 끄면 해당 연계를 선택하지 않으며 기존 근접 공격과 단독 돌진은 그대로 사용
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|PushKick")
    bool bEnablePushKickCombo = true;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|PushKick")
    TSubclassOf<UGameplayAbility> PushKickAbilityClass;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|PushKick")
    TSoftObjectPtr<UAnimMontage> PushKickMontage;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|PushKick", meta=(ClampMin="0.1"))
    float PushKickPlayRate = 1.15f;
    // 검 공격 종료 시 이 거리 밖으로 빠졌으면 발차기 연계 중단. 실제 타격은 발 상자와의 접촉으로 판정
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|PushKick", meta=(ClampMin="0", Units="cm"))
    float PushKickMaxDistance = 230.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|PushKick")
    FName PushKickBone = TEXT("ankle_r");
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|PushKick")
    FVector PushKickOffset = FVector::ZeroVector;
    // 반쪽 크기. 회피 가능한 발 주변 범위만 잡고 몸통 전체를 감싸지 않음
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|PushKick")
    FVector PushKickExtent = FVector(25.f, 22.f, 25.f);
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|PushKick")
    bool bDrawPushKickHitbox = false;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|PushKick")
    TSoftClassPtr<UGameplayEffect> PushKickDamageEffect;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|PushKick", meta=(ClampMin="0"))
    float PushKickDamageMultiplier = 1.f;
    // 도착 거리는 ApproachMinDistance를 공유. 이 값은 그 거리까지 밀려나는 속도만 조절
    // 회피 무적이면 피해와 밀어내기 모두 제외. 장애물은 관통하지 않음
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|PushKick", meta=(ClampMin="0", Units="cm/s"))
    float PushKickSpeed = 850.f;
    // 이전 Launch 방식의 호환용 값. 현재 지면 밀어내기에는 사용하지 않음
    UPROPERTY(meta=(DeprecatedProperty, DeprecationMessage="지면 밀어내기로 교체되어 사용하지 않음"))
    float PushKickLift = 150.f;
    FGameplayAbilitySpecHandle GetPushKickHandle(UAbilitySystemComponent* ASC);
    // 이번 돌진 발동에서만 소비하는 서버 예약. 실패해도 태스크에서 즉시 해제
    bool bKickChargeRequested = false;
    // 점프 후속 돌진만 준비 완료 후 피격 해제·회피 여유를 기다림. 발차기 연계와 구분
    bool bJumpChargeRequested = false;
    double JumpLandedAt = 0.;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|JumpSlam", meta=(ClampMin="0", Units="s"))
    float JumpFollowupPrepareDelay = .25f;
    // 충격파 피격 상태가 끝난 후 실제 돌진 출발까지 남기는 회피 여유
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|JumpSlam", meta=(ClampMin="0", Units="s"))
    float JumpFollowupDodgeGrace = .25f;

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
	// 기본 발구르기 대신 사용할 후속 능력. 비우면 돌진 능력 안의 기본 발구르기 실행
	// 돌진 능력이 정상 종료해야 실행. 피격 취소나 제한 시간 초과 시에는 생략
	// 벽 없이 시간 종료된 돌진에만 실행. 단단한 벽·파괴된 벽·취소 뒤에는 실행하지 않음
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

    // 돌진이 왼팔 히트박스로 맞았을 때만 적용할 피해 배율
    // 1이면 기존 피해, 1.5면 1.5배, 2면 2배. 검 공격의 피해에는 영향 없음
    // 챔피언 BP에서 기본값을 정하고 맵에 배치한 챔피언마다 따로 변경 가능
    // 공격력에 이 값을 곱한 뒤 기존 방어력·피해 감소·피해 편차 계산을 적용. 0이면 피해 없음
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|Approach", meta=(ClampMin="0", UIMin="0"))
    float ChargeDamageMultiplier = 1.f;

    // 붙잡은 플레이어가 있는 상태에서 벽에 충돌했을 때 주는 추가 피해 배율
    // 최초 돌진 적중 배율과 별개로 공격력에 곱함. 두 배율을 서로 곱하지 않음
    // 1이면 공격력 1배 기준으로 기존 방어력·피해 편차 계산. 0이면 충돌 피해만 끔
    // 시간 종료·능력 취소·대상 사망으로 놓는 경우에는 적용하지 않음
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|Approach", meta=(ClampMin="0", UIMin="0"))
    float ChargeWallImpactDamageMultiplier = 1.f;

    // 원본 모션은 수정하지 않고 실행 중에 몽타주로 감싸서 재생
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|ChargeEnd")
    TSoftObjectPtr<UAnimSequence> ChargeStompAnimation;
    // 발이 땅에 닿는 시점(원본 초). 현재 발구르기는 33프레임, 1.1초에 왼발 착지
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|ChargeEnd", meta=(ClampMin="0", Units="s"))
    float ChargeStompHitTime = 1.1f;
    // 발구르기 시작 때 왼발 아래 바닥에 고정하는 경고 원과 피해의 공통 반경
    // 착지 순간 원에 캡슐이 걸치고 높이 차이가 80cm 이하인 플레이어만 판정
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|ChargeEnd", meta=(ClampMin="1", Units="cm"))
    float ChargeStompRadius = 180.f;
    // 최초 돌진·벽 충돌과 독립된 발구르기 피해 배율. 0이면 발구르기 피해 없음
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|ChargeEnd", meta=(ClampMin="0"))
    float ChargeStompDamageMultiplier = 1.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|ChargeEnd")
    TSoftObjectPtr<UAnimSequence> ChargeWallFallAnimation;
    // 넘어짐 모션이 끝난 뒤 마지막 자세로 유지하는 딜타임. 이때 돌진 쿨다운도 멈춤
    // 무적은 부여하지 않음. 기상 모션이 비어 있으면 이 시간 뒤 Idle로 복귀하는 임시 처리
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|ChargeEnd", meta=(ClampMin="0", Units="s"))
    float ChargeKnockdownDuration = 3.f;
    // 아직 기상 모션이 없으므로 기본값은 비워 둠. 준비되면 여기에 시퀀스 지정
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss|ChargeEnd")
    TSoftObjectPtr<UAnimSequence> ChargeGetUpAnimation;
    // 서버 행동 판단용 결과. 매 돌진 시작 시 초기화하고 취소되면 Interrupted로 변경
    UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Transient, Category="Monster|Boss|ChargeEnd")
    EWHChampionChargeResult LastChargeResult = EWHChampionChargeResult::None;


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
    bool bPhaseTwoPending = false;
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
