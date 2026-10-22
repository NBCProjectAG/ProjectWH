# Async Transition Screen

Unreal Engine을 위한 비동기, 네트워크 안전 로딩/트랜지션 화면. `TransitionScreenCore`는 싱글플레이어와
로컬 전용 트랜지션을 그 자체로 처리한다. `TransitionScreenMultiplayer`는 `ServerTravel`을 위한
피어싱크 게이트를 추가하는 선택적 확장 모듈이다 -- 아래 해당 섹션 참고.

## 설치

`AsyncTransitionScreen` 폴더를 프로젝트의 `Plugins/` 디렉토리에 넣거나 (또는 `.uproject`의
`AdditionalPluginDirectories`로 외부에서 참조), Edit > Plugins > Async Transition Screen에서
활성화한다.

## 빠른 시작

1. Project Settings > Async Transition Screen에서 `Default Widget Class`를 `TransitionScreenWidget`
   인터페이스(`Set Progress`, `Set Loading Text` -- 둘 다 `BlueprintNativeEvent`라 블루프린트에서
   둘 중 하나를 구현 안 해도 됨)를 구현하는 `UUserWidget` 블루프린트로 설정한다.
2. `UGameInstance`에 접근 가능한 어디서든 호출한다:

```cpp
FTransitionRequest Request;
Request.TargetLevel = SomeSoftLevelPtr;
GetGameInstance()->GetSubsystem<UTransitionScreenSubsystem>()->RequestTransition(Request);
```

   또는 블루프린트에서: `Get Game Instance Subsystem (Transition Screen Subsystem) -> Request Transition`.

3. 선택: 로딩화면이 사라진 뒤 자체 페이드나 컷신을 이어가려면
   `UTransitionScreenSubsystem::OnTransitionScreenHidden`을 바인딩한다.

## API 요약

- `FTransitionRequest` -- `TargetLevel`, `AssetTypesToPreload` / `AssetIdsToPreload` (타입 전체 또는
  특정 에셋만) + `PreloadBundles` (같이 불러올 에셋 번들), `bPerformLocalOpenLevel` (아래
  "네트워크 트랜지션" 참고), `bRequiresPeerSync` (아래 "TransitionScreenMultiplayer" 참고).
- `ITransitionScreenAssetPreloader` -- 프로젝트에 커스텀 에셋 로딩이 필요하면
  `UTransitionScreenSubsystem::SetAssetPreloader()`로 기본 `UAssetManager` 기반 프리로더를 교체한다.
- `ITransitionScreenWidget` -- 로딩화면 위젯에 `SetProgress(float)` / `SetLoadingText(FText)`를
  구현한다.
- `UTransitionScreenSettings` (Project Settings) -- `MinDisplayDurationSeconds`,
  `FadeOutDurationSeconds`, `SecondaryTransitionDurationSeconds`, `DefaultWidgetClass`,
  `ControllerWaitTimeoutSeconds`, `PreloadTimeoutSeconds`, `WarmupFrameCount`.

## 네트워크 트랜지션: 이중 트래블 금지

`RequestTransition`은 기본적으로(`bPerformLocalOpenLevel = true`) 자체적으로
`UGameplayStatics::OpenLevel(TargetLevel)`을 호출한다 -- 싱글플레이/로컬 트래블엔 맞는 동작이다.
레벨 변경이 실제로는 서버(`GameMode::ServerTravel`)가 주도하는 네트워크 트랜지션이라면
`bPerformLocalOpenLevel = false`로 설정한다: 클라이언트는 서버가 주도하는 트래블 위에 독자적으로
`OpenLevel`을 호출하면 안 된다. Subsystem은 여전히 위젯을 보여주고, 에셋을 프리로드하고, 레벨 로드
완료를 감지한다 -- `WaitingPreload` 상태에서 `PostLoadMapWithWorld`가 *어떤 이유로든* 발생하면
반응하는 것이지, 자신이 직접 시작한 로드에만 특정해서 반응하는 게 아니므로, 로컬이든 서버 주도든
동일하게 동작한다.

## 타임아웃

모든 대기 상태에는 안전 타임아웃이 있어서 화면이 영원히 멈추지 않는다 (멈춘 로딩화면은 플레이어에게
행이나 크래시처럼 보이는데, 이는 완전히 준비되지 않은 씬으로 그냥 진행하는 것보다 나쁘다):

- `WaitingController` (`ControllerWaitTimeoutSeconds`, 기본 5초): 제시간에 로컬 플레이어 컨트롤러가
  나타나지 않으면 Subsystem은 그냥 진행하고 경고를 로그한다.
- `WaitingPreload` (`PreloadTimeoutSeconds`, 기본 15초): 에셋 프리로딩 및/또는 레벨 로드가 제시간에
  끝나지 않으면 Subsystem은 트랜지션을 강제로 진행시키고, **에러**를 로그하고,
  `OnTransitionPreloadTimedOut`을 브로드캐스트해서 프로젝트가 반응할 수 있게 한다 (에러 메시지
  표시, 텔레메트리 로깅 등) -- 컨트롤러 타임아웃과 달리 이건 델리게이트로도 브로드캐스트되는데,
  에셋이나 로드된 레벨 없이 진행하는 게 느린 컨트롤러 스폰보다 더 심각한 실패이기 때문이다.

## `OnTransitionScreenHidden`은 동기 브로드캐스트 -- 바인딩하기 전에 읽을 것

이 델리게이트는 Subsystem 내부에서 **동기적으로** 브로드캐스트된다. 어떤 구독자든(예: 별도의
페이드투블랙 위젯) 콜백 **안에서, 즉시** 자신을 보여줘야 한다 -- 다음 틱/프레임이 아니라. 단 한
프레임이라도 미루면 이 시스템이 애초에 막으려고 했던 바로 그 플리커가 재발한다. 델리게이트가
발생하는 시점엔 이미 로딩 위젯이 뷰포트에서 제거된 상태이기 때문이다.

이 콜백 안에서(또는 `OnTransitionPreloadTimedOut` 안에서) `RequestTransition`을 다시 호출하는 것은
안전하며 명시적으로 지원된다: 현재 상태 변경 도중으로 재진입하는 대신 자동으로 다음 틱으로 지연되므로,
연쇄 트랜지션이 깊고 디버깅하기 어려운 콜스택 위에서 도는 일은 없다.

## TransitionScreenMultiplayer

선택적 모듈, `TransitionScreenCore`에 의존. `ServerTravel` 주도 트랜지션을 위해 `WaitingHideDelay`
전에 "연결된 모든 피어를 기다리는" 게이트를 추가한다.

**이 모듈이 컴파일에 포함되어도 싱글플레이 프로젝트엔 영향을 주지 않는다.** 게이트는
`FTransitionRequest::bRequiresPeerSync`(기본값 `false`) 값에 따라 **트랜지션마다** 걸리거나
풀린다. 이 값을 건드리지 않는 요청은 `TransitionScreenMultiplayer`가 아예 없는 것과 정확히 동일하게
동작한다 -- "이 모듈이 로드됐으니 피어를 기다려라" 같은 전역 스위치는 없다. 그런 게 있으면
아무 관련 없는 싱글플레이 프로젝트도 이 모듈이 컴파일에 포함되는 순간 로딩화면이 영원히 멈추게
된다(아무도 `NotifyAllPeersReady()`를 호출하지 않을 테니까).

통합 패턴 (완전하고 동작하는 참고 예제는 `Examples/MultiplayerExample` 참고):

1. **클라이언트 쪽**: 네트워크 트래블이 시작되는 순간 `bPerformLocalOpenLevel = false,
   bRequiresPeerSync = true`로 `RequestTransition`을 호출해줄 무언가가 필요하다. 클라이언트는
   트래블을 스스로 결정하지 않으므로(서버가 결정한다), 권장 방식은 `UGameInstance` 서브클래스에서
   `FCoreUObjectDelegates::PreLoadMap`(로컬이든 네트워크 주도든 *어떤* 레벨 로드든 시작 직전에
   발생)을 바인딩하는 것이다 -- `MPExampleGameInstance` 참고. 이렇게 하면 `TransitionScreenCore`는
   프로젝트가 트래블 시작을 *어떻게* 감지하는지 전혀 몰라도 된다.
2. **서버 쪽**: `AGameMode`가 (원하는 RPC 패턴으로) 어떤 플레이어가 로딩 완료를 보고했는지 추적하고,
   자신의 `ServerTravel()` 호출을 얼마나 지연시킬지 계산하기 위해
   `UTransitionScreenLibrary::CalculateTotalReadyDisplayDuration(YourBaseDuration)`을 호출한다 --
   `MPExampleGameMode` 참고. 이 값은 *서버 자신의 트래블 지연 타이머 전용*이다; 클라이언트는
   자신의 노출 시간을 로컬의 `MinDisplayDurationSeconds`로 독립적으로 결정하므로 이 값을 클라이언트에
   보낼 필요가 없다.
3. 서버 쪽 로직이 필요한 모든 플레이어가 준비됐다고 판단하면, 각 클라이언트에 RPC를 보내고
   (파라미터 없는 `Client` RPC면 충분하다) 각 클라이언트가
   `GetGameInstance()->GetSubsystem<UTransitionScreenMultiplayerSubsystem>()->NotifyAllPeersReady()`를
   호출하게 한다 -- `MPExamplePlayerController` 참고.

`FPeerSyncGate`는 순수 C++ 클래스로(`FTransitionScreenStateMachine`과 같은 테스트 용이성 철학),
`UTransitionScreenMultiplayerSubsystem`이 소유하고 매 트랜지션 시작마다
(`UTransitionScreenSubsystem::OnTransitionBegan`을 통해) 자동으로 리셋되므로 이전 트랜지션의
준비 상태가 다음 트랜지션으로 새어 들어가지 않는다.

**이 통합을 건드릴 때 주의할 점 #1**: `FPeerSyncGate`의 내부 bool을 뒤집기만 해서는 상태머신이 그걸
다시 들여다보지 않는다 -- `Evaluate()`는 `Notify*()` 호출에 반응해서만 다시 실행된다. 그래서
`NotifyAllPeersReady()`는 게이트를 갱신한 직후 `UTransitionScreenSubsystem::ReevaluatePendingGate()`도
같이 호출한다; 이건 실제 2-클라이언트 헤드리스 실행으로 잡아낸 진짜 버그였다 (유닛테스트만으로는
못 잡았는데, 상태머신 테스트 자체가 `Evaluate()`를 직접 호출해서 프로덕션 코드가 원래 해야 했지만
안 하고 있던 걸 시뮬레이션했기 때문이다).

**주의할 점 #2: `PreLoadMap`이 전부 피어싱크 대상은 아님.** 클라이언트 쪽 훅은 *모든* 레벨 로드에
반응하는데, 여기엔 클라이언트가 (별도 매칭 후) 서버에 최초로 접속하는 순간의 로드도 포함된다 --
이 시점엔 이 로드에 대해 GameMode의 레디 추적이 아예 시작도 안 한 상태라 `NotifyAllPeersReady()`를
불러줄 대상이 없고, 여기서 `bRequiresPeerSync = true`를 걸면 로딩화면이 영원히 안 사라진다.
`MPExampleGameInstance`는 "이전에 접속한 적 있는지"를 나타내는 간단한 플래그
(`bHasConnectedToServer`)로 이를 구분해서, 그게 `true`가 된 이후부터만 `bRequiresPeerSync`를 켠다.
이 방식은 인스턴스 생애주기당 접속이 한 번이라고 가정한다 -- 세션 도중 다른 서버로 재접속할 수 있는
프로젝트라면 실제 접속 호출 지점에서 명시적으로 신호를 세팅하는 방식이 필요하다.

## 설계 노트

- `FTransitionScreenStateMachine`은 엔진 의존성이 없는 순수 C++ 클래스다 -- 엔진을 부팅하지 않고도
  유닛테스트된다 (Automation 창의 `TransitionScreen.StateMachine.*` / `RunTests TransitionScreen`).
  `UTransitionScreenSubsystem`은 실제 `FTSTicker` 타이머, 위젯 생명주기, 레벨 로드 연동을 소유하는
  얇은 어댑터다.
- 상태 전환은 (`switch`가 아니라) 순차적인 if 체인을 통해 연쇄적으로 진행되어, 이미 충족된 여러
  단계를 한 번의 호출로 통과할 수 있다 -- `FTransitionScreenStateMachine::Evaluate()` 상단의 주석
  참고.
