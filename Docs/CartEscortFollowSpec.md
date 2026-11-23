# 수레 밀기 중 플레이어 자동 따라가기 명세

## 목적과 범위

플레이어가 수레 근처에서 F를 누르면 서버가 밀기 시작을 승인한다. F를 누르고 있는 동안 수레는 기존 스플라인을 따라 이동하고, 해당 플레이어는 수레 뒤의 경로를 자동으로 따라간다. F를 놓으면 둘 다 멈춘다. WASD 입력은 이때 캐릭터를 움직이거나 질주 전환·공격 취소 같은 `Input_Move()`의 부수 동작을 일으키지 않는다. 공격·스킬1·스킬2·점프·대시·회피도 사용할 수 없다. F를 다시 누르면 수레는 기존 `DistanceAlongRoute`에서 재개한다. 바퀴 회전·이펙트는 이 명세의 구현 범위 밖이다.

수레 이동의 기준 값은 `UWHCartEscortComponent::MoveSpeed`(현재 기본 100 cm/s)다. 플레이어는 동일한 경로 진행 속도를 목표로 한다. 코너, 가속, 충돌, 감속 효과 때문에 실제 월드 속도가 매 프레임 정확히 같을 수는 없으므로, **수레 뒤 간격 유지**를 최종 판정 기준으로 한다.

## 현재 코드와 담당 파일

- `Source/ProjectWH/WH/PCG/Environment/Escort/WHCartEscortComponent.h/.cpp`: 서버의 `ActivePusher`, `bIsBeingPushed`, `DistanceAlongRoute`, `Advance()`, `StopPush()`가 있다. 수레 이동은 서버에서 처리하고 액터 이동 및 상태를 복제한다.
- `Source/ProjectWH/WH/Interaction/WHInteractionComponent.h/.cpp`: 클라이언트의 `HeldInteractable`, F 입력 시작·유지·해제, 서버 RPC가 있다. 컴포넌트 Tick은 현재 0.1초 간격이다.
- `Source/ProjectWH/WH/Characters/WHCharacter.cpp`: `Input_Move()`가 WASD, 질주 전환, 공격 취소를 직접 처리한다. `IA_Interact`의 Started/Triggered/Completed/Canceled 바인딩은 이미 있다.
- `Source/ProjectWH/WH/Characters/WHCharacter.h`: 이 설계에서는 수정할 필요가 없다.

## 파일별 변경 계약

### 수레 호위 컴포넌트

1. `ActivePusher`가 현재 밀고 있는 플레이어인지 확인하는 서버용 조회 함수를 제공한다. `Interact()`가 실제로 승인했을 때만 상호작용 컴포넌트에 시작 성공을 알린다. 경로가 없거나 다른 플레이어가 밀고 있으면 성공 알림을 보내지 않는다.
2. 수레 진행값 `DistanceAlongRoute`와 경로를 사용해 **플레이어 목표점**을 계산할 수 있게 한다. 목표 진행값은 `max(0, DistanceAlongRoute - FollowGap)`이다. 시작점보다 뒤에 있어야 할 때는 첫 스플라인 접선의 역방향으로 남은 거리를 연장한다. 목표 위치의 XY만 따라가고, Z와 바닥 충돌은 캐릭터 이동 컴포넌트가 처리한다. 별도 BP 위치가 필요하면 수레 뒤의 `PushAnchor` Scene Component로 시작 지점을 지정할 수 있다.
   - 현재 `BuildRouteFromWaypoints()`는 서버가 `Interact()`할 때 스플라인을 재구성한다. **스플라인 점 변경은 자동 복제되지 않는다.** 따라서 소유 클라이언트도 같은 `CartPathPoint_` 컴포넌트로 경로를 재구성한 뒤 목표점을 계산해야 한다. 서버와 클라이언트의 점 개수·길이가 같지 않으면 자동 이동을 시작하지 않고 오류를 기록한다. 별도 `RouteActor`를 쓰는 경우에도 양쪽이 동일한 경로를 참조해야 한다.
3. `Advance()`에서 F 유지 상태와 플레이어 생존·유효성 확인 후, 플레이어가 목표점과 너무 멀면 **수레의 거리 증가만 일시 정지**한다. 플레이어가 다시 가까워지면 재개한다. 정지 중에도 F 유지 감시와 기존 체력·웨이브 처리는 계속한다.
4. `StopPush()`, 수레 성공·파괴, 플레이어 사망·연결 종료, `State.HitReact` 시작 시 따라가기 종료를 알리고 서버의 밀기 상태를 정리한다. 이미 구현된 1초 F 유지 갱신 타임아웃은 안전장치로 유지한다.

### 상호작용 컴포넌트

1. 로컬 상태를 `None → Pending → Active`의 단일 enum으로 관리한다. `IsCartPushInputBlocked() const`는 Pending 또는 Active에서 true, `IsCartAutoFollowActive() const`는 Active에서만 true를 반환한다. **현재 F를 누르고 있고, 서버가 해당 플레이어의 수레 밀기를 승인한 경우에만** Active가 된다. 승인 거절·F 해제·피격 중단은 None으로 정리한다.
2. 서버 승인 결과를 소유 클라이언트 RPC로 전달한다. 입력 시작마다 세션 번호를 증가시키고 승인 응답에 같은 번호를 실어 보낸다. F를 놓은 뒤 늦게 도착한 승인 응답은 번호가 달라 무시한다. 일반 상호작용의 기존 한 번 누르기 동작은 유지한다.
3. F 해제 시 클라이언트의 자동 이동을 즉시 종료하고 기존 `Server_ReleaseHold`를 보낸다. 서버도 `StopPush()`를 실행한다. 서버가 강제로 중단한 경우에도 소유 클라이언트에 종료를 통지한다.
4. 자동 따라가기 중에는 **소유 플레이어 클라이언트의 컴포넌트 Tick을 매 프레임** 실행한다. 기존 상호작용 대상 탐색은 0.1초 주기로 유지해 불필요한 탐색 증가를 막는다. 따라가기 종료 시 원래 Tick 간격으로 돌린다.
5. 매 프레임 수레의 복제된 위치·경로 진행값으로 목표점을 구하고, 현재 플레이어 위치에서 목표점으로 `AddMovementInput()`을 준다. 이동은 `CharacterMovement`와 기존 클라이언트 예측/서버 보정을 통과해야 한다. `SetActorLocation()`, Attach, Teleport로 플레이어를 끌고 가지 않는다.
6. 기본 이동 목표 속도는 수레 `MoveSpeed`다. 목표점과의 오차가 커지면 제한된 범위에서 따라잡기 속도를 허용하고, 너무 가까우면 입력을 줄인다. 플레이어의 현재 최대 이동 속도가 수레보다 낮아 따라갈 수 없으면 수레를 기다리게 한다. `MaxWalkSpeed`를 임시로 덮어쓰고 예전 값을 복원하는 방식은 피한다. 이 값은 캐릭터의 능력치 변경 콜백에서도 갱신된다.

### 캐릭터 코드: 팀원에게 요청할 이동 입력 변경

`AWHCharacter::Input_Move()`의 첫 부분에 아래 조건을 추가한다. 기존 `ActiveFieldTargetActor`, 공격 취소, 질주 전환, `AddMovementInput()`보다 먼저 확인해야 한다. `IsCartPushInputBlocked()`는 상호작용 컴포넌트에 새로 추가할 함수이며, 아직 현행 코드에는 없다.

```cpp
if (InteractionComponent && InteractionComponent->IsCartPushInputBlocked())
{
    return;
}
```

이 변경은 WASD 수동 입력과 그 부수 동작만 차단한다. 상호작용 컴포넌트가 직접 주는 자동 이동 입력은 계속 작동한다. 이동 입력 검사만으로는 `WHCharacter.h`에 새 멤버·Tick·RPC를 추가할 필요가 없다. **아래 전투 입력 및 서버 발동 검사도 팀원 요청 범위에 포함한다.**

## 공격·스킬·이동 능력 처리

원래 기획의 “상호작용하는 동안 플레이어는 공격 및 이동 불가”에 따라, 수레 밀기는 전투 행동을 함께 잠근다.

1. **시작 전:** 기본 공격, 스킬1·2, 대시, 회피, 점프 또는 스킬2의 지면 지정이 진행 중이면 밀기 시작을 거절한다. 진행 중인 스킬을 F 입력으로 강제 취소하지 않는다. 종료 후 F를 다시 누르면 시작한다.
2. **클라이언트 입력:** `WHCharacter.cpp`의 `Input_BasicAttack`, `Input_Skill1`, `Input_Skill2`, `Input_Dash`, `Input_Dodge`, `Input_Jump`에서 `IsCartPushInputBlocked()`를 검사해 반환한다. 각 함수의 타깃 확정, 콤보 입력, 공격 취소, 스킬 버퍼 등록보다 먼저 검사한다. 단, `Input_BasicAttack()`의 사망 중 관전 대상 전환 분기는 기존대로 먼저 처리한다. F를 누른 직후 서버 승인 전에도 잠시 막고, 서버가 거절하면 즉시 해제한다. `BufferedSkillClass`는 수레 상호작용 입력 시 폐기하고, `ActivateBufferedSkill()`도 밀기 대기/진행 중에는 버퍼를 폐기한다. 이렇게 하면 밀기 종료 직후 지연 콜백으로 스킬이 발동하지 않는다.
3. **서버 검증:** 승인된 플레이어의 ASC에 `State.Escort.Pushing` 태그를 부여하고 종료 시 제거한다. `Config/DefaultGameplayTags.ini`에 태그를 등록한다. `UWHGameplayAbility::CanActivateAbility()` 등 중앙 발동 경로에서 이 태그가 있으면 공격·스킬1·2·대시·회피 능력만 거절한다. 증강으로 교체된 스킬도 능력 태그(`Ability.Skill1`/`Ability.Skill2`)를 기준으로 판정한다. 피격 반응·패시브·사망 처리 능력은 막지 않는다. 클라이언트 입력 반환만으로 서버 발동을 막았다고 간주하지 않는다.
   - 기존 `AWHCharacter::ServerTryActivateAbilityByClass_Validate()`는 클래스가 null인지 검사하는 RPC 형식 검증이다. 밀기 중 스킬 사용 같은 **정상적인 게임 규칙 위반은 여기서 RPC 실패로 처리하지 않는다.** `TryActivateAbilityByClass()`와 이벤트 기반 발동 경로가 모두 통과하는 서버의 `CanActivateAbility()`에서 거절한다. 서버가 직접 호출한 어빌리티도 같은 결과여야 한다.
4. **해제:** F 해제·강제 중단 시 서버 ASC 태그와 로컬 입력 차단 상태를 모두 지운다. 쿨다운·비용·기존 버프에는 변화를 주지 않는다. 밀기 중에는 스킬 입력을 예약하지 않으므로 F를 놓은 뒤 스킬이 자동 발동하지 않는다.

### 피격 처리

피해를 받는 것과 피격 반응 모션이 재생되는 것은 다르다. 현재 `AWHCharacter::ReactToHit()`은 상황에 따라 `Event.HitReact`를 발생시키고, `UWHAbility_HitReact`는 모션 동안 `State.HitReact`를 부여한다. 모션이 발생하지 않는 피해는 기존 피해 처리만 수행한다.

밀기 중 `State.HitReact`가 시작되면 **서버가 `StopPush()`를 호출해 수레를 멈추고, 클라이언트 자동 따라가기도 종료한다.** 피격 모션과 피해는 정상 적용한다. 피격 모션이 끝나도 F를 계속 누르고 있다는 이유만으로 자동 재개하지 않는다. 플레이어가 F를 떼었다가 다시 눌러야 한다. 이는 피격 도중 자동 이동 입력이 몽타주·넉백과 충돌하는 것을 막고, 피격으로 밀기가 끊겼음을 분명히 한다. 사망 시에도 같은 종료 경로를 사용한다.

### 팀원에게 전달할 입력 검증 완료 조건

- `WHCharacter.cpp`: `Input_Move`, `Input_BasicAttack`, `Input_Skill1`, `Input_Skill2`, `Input_Dash`, `Input_Dodge`, `Input_Jump`에서 **로컬 밀기 대기/진행 상태**를 공통 조회 함수로 검사한다. 검사는 각 함수의 부수 동작보다 앞에 둔다. 서버 태그 복제를 기다리면 F 직후의 입력이 통과할 수 있으므로 로컬 입력 게이트를 ASC 태그 하나에만 의존시키지 않는다. 사망 중 기본 공격 버튼의 관전 전환은 유지한다. F 해제, 카메라, 지도, UI 등 허용할 입력에는 이 검사를 추가하지 않는다.
- `WHGameplayAbility.cpp` 또는 능력별 공통 발동 정책: 서버 ASC의 **`State.Escort.Pushing` 태그**를 검사한다. 공격·스킬1·2·대시·회피 능력에만 적용하고, 증강으로 대체된 능력에도 적용한다. `ServerTryActivateAbilityByClass`, `TriggerAbilityFromGameplayEvent` 양쪽 발동 경로를 확인한다.
- `WHCartEscortComponent.cpp`: F 시작 요청은 서버에서 기존 거리·방 상태·다른 플레이어 선점과 현재 공격/스킬/대시/회피/점프 상태를 검사한다. 승인 전에는 서버 밀기 태그와 클라이언트 자동 이동을 시작하지 않는다. 클라이언트의 `IsCartPushInputBlocked()`만 서버 판단 근거로 쓰지 않는다.
- `WHInteractionComponent.cpp`: 승인 거절 및 강제 종료 시 로컬의 잠정 입력 차단을 반드시 해제한다. 클라이언트의 입력 검사는 즉각적인 조작감용이고, 서버 검사가 최종 판정이다.

`Input_Move`와 `Input_Jump`는 GAS 어빌리티 발동 경로가 아니다. 따라서 공통 `CanActivateAbility()` 검사는 이 둘을 막지 않는다. 일반 입력 차단은 위의 로컬 게이트로 처리한다. 악의적인 클라이언트가 이동 패킷을 직접 보내는 상황까지 서버가 막아야 한다면 `CharacterMovement`의 서버 측 이동 검증/호위 전용 이동 모드를 별도로 설계해야 한다. 이는 입력 함수에 태그 검사를 반복하는 것으로 해결되지 않는다.

### 요청할 코드 변경 형태 예시

아래는 **구현 계약을 설명하는 예시**다. 아직 실제 코드에 적용된 변경은 아니며, 함수 정의와 태그 등록은 구현 시 추가한다.

```cpp
// WHInteractionComponent.h: 별도 bool 둘 대신 단일 로컬 상태를 둔다.
enum class EWHCartPushLocalPhase : uint8 { None, Pending, Active };
EWHCartPushLocalPhase CartPushPhase = EWHCartPushLocalPhase::None;

// WHInteractionComponent.cpp: F 직후부터 승인/거절까지도 로컬 입력을 막는다.
bool UWHInteractionComponent::IsCartPushInputBlocked() const
{
    return CartPushPhase != EWHCartPushLocalPhase::None;
}

// WHCharacter.cpp: 기존 본문 앞에 추가한다.
void AWHCharacter::Input_Move(const FInputActionValue& Value)
{
    if (InteractionComponent && InteractionComponent->IsCartPushInputBlocked()) return;
    // 기존 이동 본문
}

void AWHCharacter::Input_Skill1()
{
    if (InteractionComponent && InteractionComponent->IsCartPushInputBlocked()) return;
    ActivateSkillOrBuffer(GetSkillAbilityClass(1));
}
```

`Input_Skill2`, `Input_Dash`, `Input_Dodge`, `Input_Jump`도 기존 부수 동작보다 앞에 같은 검사를 넣는다. `Input_BasicAttack`은 **사망 중 관전 전환 분기 다음, `ActiveFieldTargetActor` 확정 분기 앞**에 넣는다. F 해제 처리는 이 검사로 막지 않는다.

```cpp
// WHGameplayAbility.cpp: 기존 CanActivateAbility()의 Super 호출 전에 추가할 판정 형태.
// 아래 bBlockedAction은 GetAssetTags()에 공격·스킬1·스킬2·대시·회피 태그 중
// 하나가 있는지 검사한 결과다. 피격 반응/패시브 태그는 포함하지 않는다.
if (bBlockedAction && ActorInfo && ActorInfo->AbilitySystemComponent.IsValid()
    && ActorInfo->AbilitySystemComponent->HasMatchingGameplayTag(PushingTag))
{
    return false;
}
return Super::CanActivateAbility(Handle, ActorInfo, SourceTags, TargetTags, OptionalRelevantTags);
```

`PushingTag`는 등록된 `State.Escort.Pushing`이다. 이 서버 판정은 클라이언트의 `IsCartPushInputBlocked()` 값을 신뢰하지 않는다. `ServerTryActivateAbilityByClass_Validate()`는 기존의 null 검사만 유지한다. 캐릭터 입력 함수의 중복된 한 줄 검사는 각 함수가 타깃 확정·콤보·질주 등 다른 부수 동작을 갖기 때문에, 현재 코드 구조에서는 명시적으로 두는 편이 안전하다.

## 상태 흐름

1. **대기:** F 누름 → 클라이언트가 수레와 세션 번호를 기억 → 기존 서버 상호작용 거리·상태 검증.
2. **승인:** 서버가 `ActivePusher`를 설정하고 승인 응답 → 해당 세션의 F가 여전히 눌린 경우 클라이언트 자동 이동 시작. 초기 목표점에 도착하기 전에는 수레가 플레이어를 기다린다.
3. **이동:** F 유지 갱신은 기존 약 0.2초 주기, 수레와 플레이어 이동은 매 프레임. 수레의 `DistanceAlongRoute`는 서버만 증가시킨다.
4. **일시 대기:** 플레이어가 벽 등으로 일정 거리 이상 뒤처지면 수레만 정지. 플레이어가 접근하면 재개. 이 상태에서도 F를 놓으면 즉시 종료.
5. **종료:** F 해제, 피격 반응 시작, 사망, 연결 종료, 수레 파괴·도착, 1초 유지 갱신 타임아웃 중 하나가 발생하면 양쪽 이동 상태를 해제한다. 재상호작용은 남은 경로에서 시작한다. 피격으로 종료됐으면 F를 떼었다가 다시 눌러야 한다.

## 조정값 초안

- `FollowGap`: 150 cm. 수레 뒤 목표 간격. 실제 수레 메시/캡슐 충돌 크기에 맞춰 BP 또는 컴포넌트에서 조정.
- `StartTolerance`: 60 cm. 시작 전에 플레이어가 목표점에 충분히 접근했는지 판정.
- `PauseDistance`: 250 cm, `ResumeDistance`: 120 cm. 서로 다른 임계값을 써서 경계에서 수레가 떨리지 않게 한다.
- `CatchUpSpeedMultiplier`: 최대 1.3. 플레이어가 뒤처졌을 때만 적용하며 현재 캐릭터 이동 제한보다 빨라지지 않는다.

이 값은 초기 제안이며, 방 경로 폭과 수레/플레이어 충돌체를 보며 조정한다. 웨이브 발동 반경이나 몬스터 피해 반경은 플레이어 따라가기 거리와 별개다.

## 수용 기준

1. F를 누르지 않으면 플레이어가 수레 옆에 있어도 수레는 움직이지 않는다.
2. F를 누르면 승인된 플레이어만 수레 뒤로 자동 이동하고, WASD 입력을 동시에 넣어도 경로를 벗어나지 않으며 질주/공격 취소 부수 동작이 발생하지 않는다.
3. F를 놓으면 클라이언트 플레이어의 자동 이동이 즉시 멈추고 서버 수레도 멈춘다. 다시 누르면 수레와 플레이어가 남은 경로를 이어 간다.
4. 코너에서도 플레이어가 수레 뒤 경로를 따르고 수레/벽을 통과하지 않는다. 뒤처지면 수레가 기다리고, 가까워지면 재개한다.
5. 경로 오류·다른 플레이어의 선점 등으로 서버가 시작을 거절하면 플레이어는 자동 이동 상태에 들어가지 않는다.
6. 2인 PIE에서 비소유 플레이어가 조작권을 빼앗거나 타인의 F 해제로 수레를 멈출 수 없고, 소유 플레이어의 위치가 반복해서 크게 보정되지 않는다.
7. 사망·연결 종료·호위 성공·수레 파괴 후에는 입력 차단이나 자동 이동 상태가 남지 않는다.
8. 밀기 중 공격·스킬1·2·점프·대시·회피 입력이 작동하지 않고, 클라이언트가 서버 발동 요청을 직접 보내도 공격·스킬·대시·회피 능력은 발동하지 않는다. 피격 반응과 패시브 효과는 정상 작동한다.
9. 밀기 중 피격 반응 모션이 시작되면 피해와 모션은 정상 처리되고, 수레와 플레이어 자동 이동은 모두 멈춘다. 모션 종료 후 F를 계속 누르고 있어도 재개하지 않는다.
