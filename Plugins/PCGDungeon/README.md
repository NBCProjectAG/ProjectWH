# PCGDungeon 플러그인 문서

2026년 9월 20일 · @주인

## 개요

PCGDungeon은 방(Room)을 출구 소켓 기준으로 이어 붙여 던전을 절차적으로 생성하는 언리얼 엔진 5.7 플러그인이다.

## 아키텍처

Public/Private 대신 기능(도메인) 단위 폴더로 구성했다. PCGDungeon.Build.cs가 ModuleDirectory를 PublicIncludePaths에 추가해서, 이 폴더 구조 그대로 `#include "Rooms/DungeonRoomBase.h"` 식으로 외부에서 바로 참조 가능하다.

| 폴더 | 클래스 | 역할 |
| --- | --- | --- |
| `Components/` | `UDungeonExitPointComponent` | 출구 소켓 마커(`UArrowComponent` 상속). 타입 기준으로 `GetComponentsByClass`로 조회되므로 이름은 의미 없음 |
| `Rooms/` | `ADungeonRoomBase` | 방의 기능적 토대. 메시는 직접 가지지 않고, `RoomDimensions`+`ExitSides`로 출구·충돌박스를 자동 계산(`OnConstruction`) |
| `Rooms/` | `ADungeonBossRoom` | `ADungeonRoomBase` 상속, 기본 `ExitSides = {Back}`로 막다른 방 |
| `Rooms/Struct/` | `FDungeonRoomDimensionsStruct` | Depth/Width/Height |
| `Rooms/Enum/` | `EDungeonRoomSideType` | Back/Front/Left/Right |
| `Connectors/` | `ADungeonDoor` | 플레이어 태그 오버랩으로 열림/닫힘, 타이머 기반 이즈아웃 이동 |
| `Connectors/` | `ADungeonClosingWall` | 안 쓴 출구를 막는 벽 |
| `Generation/` | `ADungeonGenerator` | 생성 알고리즘 본체. 방 배치 → 겹침 충돌 검사 → 문/벽 배치 → NavMesh 재빌드 |
| `Generation/` | `UDungeonRoomSet` | 방 카탈로그 DataAsset. 가중치 기반 랜덤 픽(`PickRandomRoomClass`) |
| `Generation/Struct/` | `FDungeonRoomPoolEntryStruct` | 방 클래스 + Weight 한 쌍 |

```mermaid
flowchart TD
    Gen[ADungeonGenerator] -->|스폰| Start[StartRoomClass]
    Gen -->|참조| RoomSet[UDungeonRoomSet]
    RoomSet -->|가중치 랜덤 픽| RoomBase[ADungeonRoomBase 하위클래스들]
    Gen -->|마지막 출구에| Boss[ADungeonBossRoom]
    Gen -->|연결된 출구에| Door[ADungeonDoor]
    Gen -->|남은 출구에| Wall[ADungeonClosingWall]
    RoomBase -->|보유| Exit[UDungeonExitPointComponent]
```

## 핵심 설계 결정과 버그 수정 히스토리

실제 개발 중 마주친 문제와 해결법을 시간순으로 정리한다. 다음에 같은 실수를 반복하지 않기 위한 기록.

| 문제 | 증상 | 원인 | 해결 |
| --- | --- | --- | --- |
| 방이 항상 서로 겹침 | 재시도 32번 전부 실패 | 출구 회전이 방의 자기 몸통 쪽(안쪽)을 향하고 있었음 | 출구 회전은 몸통 반대쪽(밖으로)을 향해야 함 — Back은 Yaw180, Front은 Yaw0 |
| `OverlapVolume` Scale X가 0 | `LogPhysics` 경고 | 에디터에서 실수로 스케일 필드를 건드림 | `RoomDimensions` 기반 자동 계산으로 전환해 사람이 수동으로 만지지 않게 함 |

### 설계 원칙

1. **에셋 창구만 열어둔다** — `DungeonGenerator`는 `TSubclassOf`/`UDungeonRoomSet` 같은 UPROPERTY로만 외부와 소통하고, 메시·토폴로지는 한 줄도 코드에 들어있지 않다. 아트/디자이너는 숫자를 타이핑하는 게 아니라 에셋 교체만 하면 된다.
2. **파라미터화 > 수동 배치** — `RoomDimensions`+`ExitSides`만 정하면 출구 위치/회전과 충돌박스가 `OnConstruction`에서 자동 계산된다. 사람이 트랜스폼 값을 직접 입력하면서 회전 방향을 헷갈려 오입하는 사고(위 표 1번)가 구조적으로 불가능해진다.
3. **모든 스폰 결과를 추적** — `SpawnedActors`에 모든 생성물을 담아두면 `RegenerateDungeon()`이 이전 결과를 깔끔하게 지우고 다시 생성할 수 있다.

## 방(Room) 작성 가이드

새로운 종류의 방을 추가할 때는 아래 순서를 따른다.

1. Content Browser 우클릭 → `Blueprint Class` → `ADungeonRoomBase`(또는 `ADungeonBossRoom`) 상속받아 생성
2. Details 패널에서 `Room Dimensions`(Depth/Width/Height) 설정 — 사용할 메시 에셋을 Content Browser에서 선택하면 Details 패널에 `Bound` 항목으로 실제 크기(X/Y/Z)가 나온다 — 그 값을 그대로 Depth=X, Width=Y, Height=Z에 입력
3. `Exit Sides` 배열에 이 방이 어느 쪽으로 열릴지 고름(`Back`/`Front`/`Left`/`Right`) — 위치·회전은 자동 계산됨
4. `MeshAnchor` 선택 → static mesh를 자식으로 추가. 이 방의 로컬 좌표계는 `(0,0,0)`이 `Back` 출구 모서리, `(Depth,0,0)`이 `Front` 출구 모서리, Y는 `-Width/2`부터 `+Width/2`까지, Z는 `0`(바닥)부터 `Height`까지로 고정되어있으므로, 메시가 이 박스를 맞도록 위치를 잡는다:
   - 메시 피벗이 **중심**이면 → Location `(Depth/2, 0, Height/2)`
   - 메시 피벗이 **바닥 중앙**(모듈형 키트에 흔함)이면 → Location `(Depth/2, 0, 0)`
   - 피벗이 어디인지 헷갈리면 → Static Mesh Editor에서 피벗 위치를 먼저 확인

   (이 단계만 사람 손이 필요함)
5. Compile & Save
6. `DungeonRoomSet` DataAsset의 `Rooms` 배열에 등록, `Weight` 설정

`OverlapVolume`과 출구 컴포넌트는 건드릴 필요 없음 — `OnConstruction`에서 `RoomDimensions`/`ExitSides` 기반으로 매번 재계산된다.

## DungeonGenerator 공개 API 레퍼런스

모두 `EditAnywhere, BlueprintReadWrite` 또는 해당 표시대로 노출되어 C++/블루프린트 양쪽 다 접근 가능.

| 멤버 | 타입 | 설명 |
| --- | --- | --- |
| `StartRoomClass` | `TSubclassOf<ADungeonRoomBase>` | 시작방 클래스 |
| `RoomSet` | `UDungeonRoomSet*` | 방 카탈로그 참조 |
| `BossRoomClass` / `DoorClass` / `ClosingWallClass` | `TSubclassOf<...>` | 종착점/문/벽 클래스 |
| `RoomCount` | `int32` | 생성할 방 개수 |
| `Seed` | `int32` | 입력. `-1` = 매번 랜덤, 그 외 값은 그 시드로 고정 재현 |
| `LastUsedSeed` | `int32` (읽기전용) | 출력. 직전 생성에서 실제로 쓴 시드. `Seed=-1`일 때 이걸 읽어서 저장/공유하면 재현 가능 |
| `MaxPlacementAttemptsPerRoom` | `int32` | 방 하나당 겹침 재시도 최대 횟수 |
| `GenerationStepInterval` | `float` | 방 하나씩 스폰 간격(초). 크게 잡으면 순차 생성이 눈에 보임 |
| `ConnectorOffset` | `FVector` | 문/벽을 출구 소켓에서 얼마나 띄우고 배치할지 |
| `RegenerateDungeon()` | `UFUNCTION(CallInEditor, BlueprintCallable)` | 이전 생성물 전부 정리 후 재생성. PIE 없이 에디터에서도 버튼으로 바로 실행 가능 |
| `GenerateDungeon()` | `UFUNCTION(BlueprintCallable)` | 정리 없이 바로 생성(내부적으로는 `RegenerateDungeon`이 이걸 감쌈) |

로그는 `LogDungeonGeneration` 카테고리로 생성 과정의 모든 분기(시작/배치/재시도/실패/마무리/NavMesh)를 찍는다 — `Output Log`에서 필터링해서 확인.

## 알려진 한계와 다음 단계

### 검증 완료

- 방 배치 알고리즘(겹침 검사, 재시도, 출구 관리)
- 갈림길(3–4출구 방) 포함 실제 던전 생성
- 안 쓴 출구 닫기 / 연결부 문 배치
- `RegenerateDungeon()` 에디터 내 반복 실행

### 미검증

- 재시도 자체가 전부 실패하는 극단 상황 — 지금까지는 무한 공간에서만 테스트해서 이 경로를 타지 않았음
- `ADungeonDoor`의 실제 플레이어 태그 오버랩 열림/닫힘 동작
- NavMesh 재빌드 후 실제 AI 경로찾기 (레벨에 `NavMeshBoundsVolume` 필요)
- 방이 많을 때(수십 개 이상) 성능

## 저장소 정보

- **GitHub**: [github.com/fanccin/PCGDungeon](https://github.com/fanccin/PCGDungeon) (Private)
- **개발 호스트**: `PCGStudy/PCGDunGeonDev.uproject` (UE 5.7). 최종 목적지는 `ProjectAG`.
- **커밋 단위**: 의존성 순서대로 역할 1개당 1커밋 (스캐폴드 → 컴포넌트 → 방 베이스 → 커넥터 → 생성기 → 로깅 → DataAsset 분리 → 파라미터화 → 재생성 함수)
