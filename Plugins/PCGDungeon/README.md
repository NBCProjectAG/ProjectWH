# PCGDungeon 플러그인 문서

## ProjectWH 포탈 그래프 방식

에디터 설정 순서와 확인 방법은 [포탈 던전 사용법](PORTAL_GRAPH_USAGE.md)을 참고한다.

ProjectWH의 `UWHDungeonConfigData::MakeLayout`은 `bUsePortalGraph`를 켠다. 이 모드에서는 방을 출구에 이어 붙이거나 문과 닫힘벽을 만들지 않는다. 시드로 층별 진행 그래프를 먼저 만들고, 시작 방 1개와 끝 방 1개를 배치한다. `IntermediateRoomCount`의 기본값 5는 모든 시작→끝 경로에 중간 방 5개, 총 7개 방이 있다는 뜻이다. 갈림길은 다음 단계에서 다시 합쳐질 수 있으므로 전체 생성 방 수는 7개보다 많을 수 있다.

- 층 모드 BP/DataAsset의 `Portal Graph`에서 `IntermediateRoomCount`, `MaxPortalsPerRoom`(1~2), `MaxNodesPerDepth`, `BranchChance`를 설정한다. 기존 `RoomCount`는 이 모드에서 사용하지 않는다. `PreBonfireRooms`는 마지막 중간 단계에 순서대로 놓고, 끝 방은 기존 Bonfire 방 설정을 사용한다.
- 각 방 BP에 `DungeonPortalPointComponent`를 최대 두 개 추가하고 `Slot`을 각각 0, 1로 지정한다. 연결 개수만큼 해당 위치에 포탈을 생성한다. 해당 컴포넌트가 없으면 방 안의 기본 위치를 사용한다.
- `DungeonRoomSet`의 각 항목에 `RoomType`을 지정한다. 층 모드의 `PortalStyles`에서 같은 `DestinationType`에 대응하는 `ADungeonPortal` 하위 BP를 지정한다. 시작 방은 목적지가 아니며, 마지막 중간 방은 `Boss`, 끝 방은 `End` 형식이다. 대응하는 BP가 없으면 시각 메시가 없는 기본 `ADungeonPortal`을 사용한다.
- 각 방 BP의 `RoomBounds`가 실제 메시와 소품을 감싸는지 확인한다. 기본값은 `RoomDimensions`를 따르며, 별도 크기나 위치가 필요하면 `bUseCustomRoomBounds`를 켠 뒤 박스를 편집한다. 생성기는 같은 진행 단계의 방을 동일 X·서로 다른 Y에 배치하고, 다음 단계를 X 방향으로 500 uu 이상 떨어뜨린다.
- 도착 위치는 대상 방의 첫 `UWHRoomSpotComponent(PlayerSpot)`이다. 없으면 방 중심을 사용한다. 포탈에는 목적지 노드 ID가 저장되고, 방 클리어 전에는 숨겨진 채 충돌도 꺼진다. 클리어 시 모습을 드러내고 트리거가 켜진다. 살아 있는 플레이어는 포탈 트리거에 들어가면 기존 파티 카운트다운과 암전 흐름을 통해 해당 노드로 이동한다. 역방향 연결은 생성하지 않는다.
- 방들은 한 월드에 동시에 생성된다. 따라서 큰 방을 많이 만드는 경우 레벨의 `NavMeshBoundsVolume`이 전체 배치 범위를 덮는지 확인해야 한다.

기존 그리드 모드는 `bUsePortalGraph=false`인 직접 생성기 테스트에서 유지된다. 자동화 테스트: `PCGDungeon.PortalGraph.SeededLayersAndBounds`.

2026년 9월 20일 · @주인

## 개요

PCGDungeon은 같은 크기의 정사각형 방(Room)을 출구 소켓 기준으로 이어 붙이고, 그리드 점유로 중복 배치를 방지하는 언리얼 엔진 5.7 플러그인이다.

## 고정 크기 그리드 배치

- 한 칸에 방 하나를 배치한다. 칸 크기는 `StartRoomClass.RoomDimensions.Depth`에서 읽는다.
- Start, RoomSet의 모든 방, FinalRooms의 모든 방은 같은 `Depth = Width`, 같은 `Height`를 사용해야 한다. 규격이나 Back 입구가 맞지 않으면 생성 전에 오류 로그와 함께 중단한다.
- Start 방의 중심이 `(0, 0)` 칸이다. Actor 원점은 기존처럼 Back 출입구에 유지한다. Generator의 이동과 수평 회전도 반영하며, 방은 Generator 기준 90도 단위로 회전한다.
- Start 칸을 먼저 예약하고, 새 방은 출구 옆의 빈 칸을 예약한 뒤 생성한다. Actor 생성이나 Construction 검증 실패 시 예약을 해제한다.
- FinalRooms의 임시 체인도 즉시 칸을 예약한다. 체인 전체가 실패하면 임시 방과 예약을 모두 정리한다. 재생성 시 이전 생성물과 그리드도 초기화한다.
- `OverlapVolume`은 방 진입/플레이어 조회용으로 유지하지만 방 배치 판정에는 사용하지 않는다. 콘텐츠의 바닥 탐색·장애물 검사는 기존 물리 검사를 유지한다.
- Actor Scale은 `(1,1,1)`, MeshAnchor는 기본 트랜스폼을 유지한다. 실제 메시도 칸 경계에 맞춰야 한다. 숫자만 바꿔도 메시가 자동 확대되는 방식은 아니다.
- 현재 생성기에 의해 등록된 방만 추적한다. 수동 배치한 방, 다른 Generator의 방, 저장 후 재실행으로 추적이 끊긴 이전 생성물은 자동 채택하지 않는다.
- 빈 칸 점유 검사만 바뀌며, 방 개수 재시도 정책과 문/닫힘벽 배치 방식은 유지한다. 인접한 별도 분기를 자동으로 연결하는 루프 생성이나 여러 칸짜리 방은 지원하지 않는다.

자동화 테스트: `PCGDungeon.Grid` (좌표/회전, BeginPlay 전 Start 보호, 최종 체인 예약 해제, 동일 시드 재생성).

## 아키텍처

Public/Private 대신 기능(도메인) 단위 폴더로 구성했다. PCGDungeon.Build.cs가 ModuleDirectory를 PublicIncludePaths에 추가해서, 이 폴더 구조 그대로 `#include "Rooms/DungeonRoomBase.h"` 식으로 외부에서 바로 참조 가능하다.

| 폴더 | 클래스 | 역할 |
| --- | --- | --- |
| `Components/` | `UDungeonExitPointComponent` | 출구 소켓 마커(`UArrowComponent` 상속). 타입 기준으로 `GetComponentsByClass`로 조회되므로 이름은 의미 없음 |
| `Rooms/` | `ADungeonRoomBase` | 방의 기능적 토대. 메시는 직접 가지지 않고, `RoomDimensions`+`ExitSides`로 출구·충돌박스를 자동 계산(`OnConstruction`) |
| `Rooms/` | `ADungeonBossRoom` | `ADungeonRoomBase` 상속, 기본 `ExitSides = {Back}`로 막다른 방 (FinalRooms 끝에 쓰기 좋음) |
| `Rooms/Struct/` | `FDungeonRoomDimensionsStruct` | Depth/Width/Height |
| `Rooms/Enum/` | `EDungeonRoomSideType` | Back/Front/Left/Right |
| `Connectors/` | `ADungeonDoor` | 서버 `SetOpen(bool)`로만 열림/닫힘(복제), 타이머 기반 이즈아웃 이동. `TriggerVolume`은 게임이 "문 앞에 누가 있나" 볼 때 쓴다 |
| `Connectors/` | `ADungeonClosingWall` | 안 쓴 출구를 막는 벽 |
| `Generation/` | `ADungeonGenerator` | 생성 알고리즘 본체. 그리드 규격 검증 → 칸 예약·방 배치 → 마지막 방 줄(FinalRooms) → 연결부/벽 배치 → NavMesh 재빌드 |
| `Generation/Struct/` | `FDungeonLayoutStruct` | 한 번 생성에 필요한 입력 묶음 (방/연결부/콘텐츠) |
| `Generation/Struct/` | `FDungeonConnectionStruct`, `FDungeonContentRecordStruct` | 생성 결과: 방 사이 연결, 방별 콘텐츠 |
| `Generation/` | `UDungeonRoomSet` | 방 카탈로그 DataAsset. 가중치 기반 랜덤 픽(`PickRandomRoomClass`) |
| `Generation/Struct/` | `FDungeonRoomPoolEntryStruct` | 방 클래스 + Weight 한 쌍 |

```mermaid
flowchart TD
    Gen[ADungeonGenerator] -->|Layout.StartRoomClass| Start[시작 방]
    Gen -->|Layout.RoomSet| RoomSet[UDungeonRoomSet]
    RoomSet -->|가중치 랜덤 픽| RoomBase[ADungeonRoomBase 하위클래스들]
    Gen -->|가장 깊은 출구에 줄줄이| Final[Layout.FinalRooms]
    Gen -->|연결된 출구에| Door[Layout.ConnectorClass]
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
2. Details 패널에서 `Room Dimensions`(Depth/Width/Height)를 같은 Layout의 Start 방과 동일하게 설정한다. Depth와 Width는 같아야 한다.
3. `Exit Sides` 배열에 이 방이 어느 쪽으로 열릴지 고름(`Back`/`Front`/`Left`/`Right`) — 위치·회전은 자동 계산됨. 일반 방과 FinalRooms는 새 방의 진입점인 `Back`을 반드시 포함한다.
4. `MeshAnchor` 선택 → static mesh를 자식으로 추가. 이 방의 로컬 좌표계는 `(0,0,0)`이 `Back` 출구 모서리, `(Depth,0,0)`이 `Front` 출구 모서리, Y는 `-Width/2`부터 `+Width/2`까지, Z는 `0`(바닥)부터 `Height`까지로 고정되어있으므로, 메시가 이 박스를 맞도록 위치를 잡는다:
   - 메시 피벗이 **중심**이면 → Location `(Depth/2, 0, Height/2)`
   - 메시 피벗이 **바닥 중앙**(모듈형 키트에 흔함)이면 → Location `(Depth/2, 0, 0)`
   - 피벗이 어디인지 헷갈리면 → Static Mesh Editor에서 피벗 위치를 먼저 확인

   (이 단계만 사람 손이 필요함)
5. Compile & Save
6. `DungeonRoomSet` DataAsset의 `Rooms` 배열에 등록, `Weight` 설정

`OverlapVolume`과 출구 컴포넌트는 건드릴 필요 없음 — `OnConstruction`에서 `RoomDimensions`/`ExitSides` 기반으로 매번 재계산된다.

### 몬스터 콘텐츠 구역

방 BP의 `MeshAnchor` 아래에 `Dungeon Content Zone Component`를 추가하고 `Category = Monster`로 설정한다. `Box Extent`를 몬스터가 나올 수 있는 바닥 영역에 맞춘 뒤 `Min Spawn Count`와 `Max Spawn Count`를 지정한다(기본 1~1). 방이 생성될 때 Zone마다 이 범위에서 개수를 한 번 뽑아 소환한다. 0~1이면 몬스터가 없는 경우도 있고, 0~0이면 항상 비어 있다. 몬스터에는 `LocalContentSpawnChance`를 적용하지 않는다. 한 방에 Monster Zone을 여러 개 둘 수 있다.

특수방에서 생성 시 몬스터를 소환하지 않으려면 방 BP의 `Dungeon|Content → Spawn Monsters During Generation`을 끈다(기본값 켜짐). 이 설정은 생성기의 Monster Zone 처리만 건너뛰며 Zone 자체와 보물·함정 생성은 유지한다.

ProjectWH 특수방에서는 방 BP에 `WH Room Monster Spawner Component`를 하나 이상 추가한다. 각 스포너의 `Monster Set`에 몬스터 클래스가 등록된 `DungeonContentSet` DA를 지정하고 `Min/Max Spawn Count`를 설정한다. `Zone Tag`가 비어 있으면 방의 모든 Monster Zone을 사용하고, 지정하면 같은 `Component Tags`를 가진 Monster Zone만 사용한다. Zone의 `Min/Max Spawn Count`는 생성기 전용이며 스포너의 소환 수와 별개다. `Spawn On Room Start`를 켜면 방 시작 시 즉시 첫 Wave를 소환한다. `Repeat Interval`이 0보다 크면 반복하며, `Max Wave Count`가 0보다 크면 첫 Wave를 포함해 해당 횟수에서 멈춘다(0은 무제한). `Kill All Monsters` 규칙은 예약된 Wave가 모두 끝나고 등록된 몬스터가 전멸했을 때 클리어한다. 방 클리어 시 반복 소환은 중지된다.

선택형 전투방에서는 스포너의 `Spawner Number`를 1 이상의 같은 번호로 설정하고 방 BP에 `WH Room Spawner Choice` Child Actor를 추가해 같은 `Spawner Number`를 지정한다. 번호가 같은 스포너는 모두 함께 시작한다. 번호 0인 스포너만 `Spawn On Room Start`가 적용되며, 1 이상의 번호는 선택 오브젝트나 직접 호출로 시작한다. 선택 오브젝트가 등록된 방에서는 `Kill All Monsters`가 선택 전 빈 방을 즉시 클리어하지 않는다. 선택 후에는 마지막 Wave가 끝나고 몬스터가 전멸하면 클리어한다. 일치하는 스포너가 없으면 선택되지 않고 경고 로그가 출력된다. 선택과 무관한 시간 종료나 포기 조건에는 `Manual` 규칙과 완료 버튼을 사용할 수 있다.

실제 몬스터 클래스는 Layout의 `MonsterSet`에 등록된 `DungeonContentSet`의 `Entries`에서 가중치로 선택한다. ProjectWH에서는 층 모드 DataAsset의 `MonsterSet`이 Layout으로 전달된다. 세트가 비어 있거나, Zone 안에 바닥 또는 여유 공간이 부족하면 최소 수를 채우지 못할 수 있으며 `LogDungeonGeneration`에 경고를 남긴다. 보물과 함정 Zone은 기존처럼 `LocalContentSpawnChance`에 따라 각각 최대 한 액터를 소환한다. 퍼즐과 비밀 상인은 던전 전체에서 정해진 개수의 Zone만 선택한다.

방 바닥보다 높은 단상·벽 위에 배치하려면 해당 Zone의 `Dungeon|Placement → Allow Elevated Floor`를 켠다. 이때 Zone의 수직 범위(아래쪽 30cm 여유 포함)에 걸리는 표면만 바닥으로 인정한다. 표면 메시가 `Visibility` 채널을 막고 스폰 지점에 Pawn 충돌 여유가 있어야 한다. 기본값은 꺼져 있으므로 일반 Zone은 방 바닥 높이만 사용한다.

## DungeonGenerator 공개 API 레퍼런스

모두 `EditAnywhere, BlueprintReadWrite` 또는 해당 표시대로 노출되어 C++/블루프린트 양쪽 다 접근 가능.

| 멤버 | 타입 | 설명 |
| --- | --- | --- |
| `Layout` | `FDungeonLayoutStruct` | 무엇을 생성할지: `StartRoomClass`, `RoomSet`, `RoomCount`, `FinalRooms`(마지막에 줄줄이 붙는 방), `ConnectorClass`(연결부, 없으면 구멍), `ClosingWallClass`, 콘텐츠 세트 |
| `Seed` | `int32` | 입력. `-1` = 매번 랜덤, 그 외 값은 그 시드로 고정 재현 |
| `LastUsedSeed` | `int32` (읽기전용) | 출력. 직전 생성에서 실제로 쓴 시드. `Seed=-1`일 때 이걸 읽어서 저장/공유하면 재현 가능 |
| `MaxPlacementAttemptsPerRoom` | `int32` | 방 하나당 겹침 재시도 최대 횟수 |
| `MaxGenerationAttempts` | `int32` | FinalRooms를 못 붙이면 던전 전체를 다시 생성하는 횟수 (시드에서 파생, 재현 유지) |
| `GenerationStepInterval` | `float` | 방 하나씩 스폰 간격(초). 크게 잡으면 순차 생성이 눈에 보임 |
| `ConnectorOffset` | `FVector` | 연결부/벽을 출구 소켓에서 얼마나 띄우고 배치할지 |
| `GenerateWithLayout(Layout, Seed)` | `UFUNCTION(BlueprintCallable)` 서버 | Layout/Seed를 바꾸고 재생성. **BeginPlay에서는 자동 생성하지 않는다** — 게임이 호출한다 |
| `RegenerateDungeon()` | `UFUNCTION(CallInEditor, BlueprintCallable)` | 이전 생성물 전부 정리 후 현재 Layout/Seed로 재생성. PIE 없이 에디터에서도 버튼으로 바로 실행 가능 |
| `OnDungeonGenerated(bSuccess)` | 델리게이트 (서버) | 생성 완료. FinalRooms를 끝내 못 붙였거나 Layout이 비었으면 false |
| `GetStartRoom` / `GetRooms` / `GetConnections` / `GetRoomContent` | 조회 | 생성 결과 (시작 방, 방 목록, 방 사이 연결, 방별 콘텐츠) |

로그는 `LogDungeonGeneration` 카테고리로 생성 과정의 모든 분기(시작/배치/재시도/실패/마무리/NavMesh)를 찍는다 — `Output Log`에서 필터링해서 확인.

## 알려진 한계와 다음 단계

### 검증 완료

- 방 배치 알고리즘(겹침 검사, 재시도, 출구 관리)
- 갈림길(3–4출구 방) 포함 실제 던전 생성
- 안 쓴 출구 닫기 / 연결부 문 배치
- `RegenerateDungeon()` 에디터 내 반복 실행
- (ProjectWH) 데디서버 PIE: FinalRooms 줄, 시드 재시도, 문 `SetOpen` 복제, 층 반복 재생성

### 미검증

- 재시도 자체가 전부 실패하는 극단 상황 — 지금까지는 무한 공간에서만 테스트해서 이 경로를 타지 않았음
- NavMesh 재빌드 후 실제 AI 경로찾기 (레벨에 `NavMeshBoundsVolume` 필요)
- 방이 많을 때(수십 개 이상) 성능

## 저장소 정보

- **GitHub**: [github.com/fanccin/PCGDungeon](https://github.com/fanccin/PCGDungeon) (Private)
- **개발 호스트**: `PCGStudy/PCGDunGeonDev.uproject` (UE 5.7). 최종 목적지는 `ProjectAG`.
- **커밋 단위**: 의존성 순서대로 역할 1개당 1커밋 (스캐폴드 → 컴포넌트 → 방 베이스 → 커넥터 → 생성기 → 로깅 → DataAsset 분리 → 파라미터화 → 재생성 함수)
