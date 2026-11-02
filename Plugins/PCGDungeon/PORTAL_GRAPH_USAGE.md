# ProjectWH 포탈 던전 사용법

이 문서는 ProjectWH의 런타임 던전 생성 설정을 설명한다. ProjectWH는 층을 만들 때 `PCGDungeon`의 **포탈 그래프 방식**을 사용한다. 방은 서로 붙여 놓지 않고 한 월드 안에 겹치지 않게 배치한다. 플레이어는 방 클리어 후 다음 방으로 향하는 포탈을 선택한다.

## 먼저 알아둘 규칙

- 시작 방과 끝 방은 각각 1개다. 기본 `IntermediateRoomCount=5`이면 어느 경로를 선택해도 **시작 → 중간 방 5개 → 끝**, 총 7개 방을 거친다.
- `MaxPortalsPerRoom`은 한 방에서 다음 단계로 나가는 포탈의 상한이다. 현재 허용 범위는 1~2개다.
- `MaxNodesPerDepth`는 같은 진행 단계에 생성할 방의 상한이다. 기본값은 4다. 갈림길은 뒤에서 합쳐질 수 있으므로 **층 전체에 생성된 방 수**는 7개보다 많을 수 있다.
- 포탈은 현재 방에서 다음 방으로만 연결된다. 뒤로 돌아가는 포탈은 만들지 않는다.
- 방 BP마다 크기와 모양을 다르게 만들 수 있다. 배치 충돌 검사는 `RoomBounds`를 사용한다.
- 같은 진행 단계의 방은 액터 원점의 X 좌표를 공유하고 Y 방향으로 나란히 배치한다. 다음 단계는 이전 단계의 `RoomBounds` 오른쪽에 배치한다. 화면상의 위치가 포탈 연결 순서를 뜻하지는 않는다.
- `DA_WHFloorMode_*`의 기존 `RoomCount`는 이 방식에서 사용하지 않는다. 경로 길이는 `IntermediateRoomCount`가 결정한다.

## 1. 방 BP 준비

시작 방, 일반 방, 중간에 고정할 방, 끝 방은 모두 `ADungeonRoomBase`를 상속한 BP를 사용한다. 실제 게임 진행에는 각 방의 `WH Room Component`도 필요하다.

1. 방 BP에서 `Room Dimensions`의 Depth, Width, Height를 실제 방 크기에 맞춘다. **방끼리 같은 크기일 필요는 없다.** 이 값은 방 진입 판정용 `OverlapVolume`과 기본 도착 위치에도 쓰인다.
2. `RoomBounds`가 바닥, 벽, 장식물까지 포함하는지 확인한다. 기본적으로 `Room Dimensions`에 맞춰 자동 설정된다. 실제 외형과 다르면 `Use Custom Room Bounds`를 켜고 `RoomBounds` 컴포넌트의 위치와 크기를 직접 조정한다. 이 박스는 배치 검사 전용이며 충돌은 꺼져 있다.
3. `Dungeon Portal Point Component`를 추가하고 `Slot=0`으로 지정한다. 방에서 두 갈래가 나올 수 있다면 두 번째를 추가해 `Slot=1`로 지정한다. 각 컴포넌트를 포탈이 나타날 원하는 위치와 방향에 놓는다. **생성된 다음 방 수만큼** 포탈이 생성된다.
4. 도착 위치를 직접 정하려면 `WH Room Spot Component`를 추가하고 `Spot Type=PlayerSpot`으로 지정한다. 화살표 방향이 도착 후 플레이어가 보는 방향이다. 여러 개라면 이름 순 첫 번째를 사용한다.
5. `WH Room Component`의 `Room Type`과 클리어 규칙을 확인한다. 시작 방은 `Start`, 일반 방은 `Normal`, 보스 방은 `Boss`, 끝 화톳불 방은 `Bonfire`로 설정한다. 방이 `Cleared` 상태가 된 뒤에만 다음 포탈이 활성화된다.

포탈 위치 컴포넌트가 빠진 슬롯은 방 안의 계산된 기본 위치에 생성된다. 실제 플레이에는 각 방 BP에 포탈 위치를 명시하는 편이 안전하다. `RoomBounds`가 외형보다 작으면 배치 검사가 통과해도 메시가 겹칠 수 있다.

## 2. 포탈 BP 만들기

`ADungeonPortal`을 부모로 하는 BP를 목적지 형식별로 만든다. 예를 들어 `BP_Portal_Normal`, `BP_Portal_Treasure`, `BP_Portal_Boss`, `BP_Portal_End`를 만들 수 있다. 포탈 BP에 메시, VFX, 사운드와 안내 UI를 추가한다. 포탈 액터는 층 생성 때 준비되지만 클리어 전에는 숨겨지고 `TriggerVolume` 충돌도 꺼져 있다. 방이 클리어되면 모습을 드러내고 트리거가 켜진다.

| 포탈 BP에서 사용할 것 | 의미 |
| --- | --- |
| `TriggerVolume` | 플레이어가 들어서면 이동 카운트다운을 시작하는 영역 |
| `TargetNodeId` | 생성 시 서버가 지정한 목적지 노드 번호. 복제되며 BP에서 읽을 수 있음 |
| `bActive` | 현재 방이 클리어되고 목적지 방을 아직 방문하지 않았는지 나타내는 복제 상태 |
| `OnActivationChanged(bIsActive)` | 방 클리어로 활성화될 때 출현 VFX·사운드를 재생하고, 비활성화될 때 정리하는 BP 이벤트 |

포탈 BP에서 목적지를 다시 무작위로 고르거나 직접 순간이동을 구현할 필요는 없다. 생성기가 **다음 방 형식으로 포탈 BP를 선택하고 목적지 ID를 지정**한다. 방 진행 시스템이 파티 이동을 처리한다. 형식에 맞는 BP를 지정하지 않으면 시각 메시가 없는 기본 `ADungeonPortal`이 생성된다.

## 3. 일반 방 목록 설정

`DungeonRoomSet` 에셋(예: `/Game/WH/Maps/Dungeon/Data/RoomSets/DA_RoomSet_Cave`)의 `Rooms` 배열에 중간 방 후보를 등록한다.

- `RoomClass`: 생성할 방 BP.
- `Weight`: 해당 후보가 뽑힐 상대 가중치. 숫자가 클수록 자주 선택된다.
- `RoomType`: **목적지 포탈의 외형을 고르는 이름**. 예를 들어 `Normal`, `Treasure`, `Challenge`처럼 입력한다. 대소문자와 철자를 `PortalStyles.DestinationType`과 맞춘다.

이 `RoomType`은 `WH Room Component`의 게임 진행용 `Room Type`과 별개다. 일반 보물방도 진행용 `Room Type`은 `Normal`로 두고, RoomSet 항목의 `RoomType`만 `Treasure`로 지정할 수 있다.

## 4. 층 모드 에셋 설정

`UWHFloorModeData` 에셋(예: `/Game/WH/Maps/Dungeon/Data/RoomSets/DA_FloorMode_Cave`)을 열어 다음을 설정한다.

| 항목 | 기본값 | 사용법 |
| --- | ---: | --- |
| `RoomSet` | 없음 | 3단계에서 만든 일반 방 목록을 선택 |
| `IntermediateRoomCount` | 5 | 시작과 끝 사이에 거칠 방 수. `PreBonfireRooms`도 이 수에 포함 |
| `MaxPortalsPerRoom` | 2 | 방 하나에서 나가는 포탈 상한. 1이면 단일 경로 |
| `MaxNodesPerDepth` | 4 | 같은 진행 단계의 최대 방 수 |
| `BranchChance` | 0.5 | 다음 단계에 노드 하나를 더 만들 수 있을 때 갈라질 확률. 실제 포탈 수는 그래프 구조에 따라 달라짐 |
| `PreBonfireRooms` | 비어 있음 | 끝 방 직전에 순서대로 배치할 고정 방. 현재 이 방들로 들어가는 포탈 형식은 `Boss` |
| `PortalStyles` | 비어 있음 | `DestinationType`과 사용할 포탈 BP의 대응표 |

`PortalStyles` 예시:

| DestinationType | PortalClass |
| --- | --- |
| `Normal` | `BP_Portal_Normal` |
| `Treasure` | `BP_Portal_Treasure` |
| `Boss` | `BP_Portal_Boss` |
| `End` | `BP_Portal_End` |

`Boss`는 `PreBonfireRooms`에 등록한 방의 목적지 형식이며, `End`는 마지막 화톳불 방의 목적지 형식이다. `PreBonfireRooms` 수가 `IntermediateRoomCount`보다 많으면 생성이 실패한다. 기본 경로 길이 7개를 유지하며 끝 직전에 보스방 하나를 넣으려면 `IntermediateRoomCount=5`, `PreBonfireRooms=[보스방 BP]`로 설정한다.

## 5. 공통 던전 설정과 맵

`/Game/WH/PCG/Data/DA_WHDungeonConfig`에서 시작 방과 끝 화톳불 방을 확인한다. `StartRoomClass`, `BonfireRoomClass`는 장(Chapter), 층 모드, 해당 층 엔트리에서 덮어쓸 수 있다. 우선순위는 **층 엔트리 > 층 모드 > 장 > 공통 설정**이다. `BonfireRoomClass`는 반드시 지정해야 한다.

플레이할 맵에는 `ADungeonGenerator` 액터가 있어야 한다. 층 진행 상태가 이 액터를 찾아 설정과 층별 시드를 전달한다. 포탈 그래프 방식에서는 기존 `DoorClass`, `PassageClass`, `ClosingWallClass`, 방의 `ExitSides`를 연결에 사용하지 않는다. 생성된 방들은 같은 월드에 동시에 존재하므로, AI가 필요하다면 `NavMeshBoundsVolume`이 배치 범위를 덮는지 확인한다.

## 플레이 흐름과 확인 방법

1. 층이 시작되면 서버가 층별 시드로 그래프를 만들고, 각 방의 `RoomBounds`를 비교해 겹치지 않게 배치한다.
2. 각 포탈은 생성 시 다음 방의 노드 ID를 저장한다. 다음 방의 `RoomType` 또는 `Boss`/`End` 형식에 따라 `PortalStyles`의 BP가 선택된다.
3. 현재 방이 클리어되면 그 방의 다음 포탈이 나타나고 `TriggerVolume`이 켜진다. 살아 있는 플레이어 한 명이 들어가면 카운트다운이 시작된다. 전원이 모이면 바로, 아니면 `DA_WHDungeonConfig.RoomAdvanceCountdownSeconds`가 지나면 암전 후 파티가 이동한다. 트리거에서 모두 나가면 카운트다운이 취소된다.
4. 파티는 대상 방의 첫 `PlayerSpot`에 도착한다. 이전 방으로 가는 연결은 없다.

테스트할 때는 먼저 `MaxPortalsPerRoom=1`로 단일 경로를 확인한 뒤 2로 늘려 분기 선택을 확인한다. `Output Log`의 `LogDungeonGeneration`과 `[WHRoomProgression]` 로그에서 생성 실패와 이동 상태를 볼 수 있다. 같은 시드로 다시 생성하면 같은 그래프가 나온다.

### 흔한 문제

- **포탈이 보이지 않음:** `PortalStyles`의 목적지 형식 이름과 포탈 BP 지정 여부를 확인한다. 기본 포탈에는 시각 메시가 없다.
- **포탈이 켜지지 않음:** 현재 방의 `WH Room Component`가 `Cleared`인지, 대상 방이 아직 `Unvisited`인지 확인한다.
- **포탈이 엉뚱한 곳에 있음:** 방 BP의 `Dungeon Portal Point Component` `Slot` 값(0/1)과 트랜스폼을 확인한다.
- **도착 위치가 어긋남:** 대상 방의 `PlayerSpot`과 `Room Dimensions`를 확인한다.
- **방 메시가 겹침:** `RoomBounds`가 메시 전체를 포함하는지 확인한다. 생성기는 같은 단계의 방을 Y 방향으로, 다음 단계의 방을 X 방향으로 놓으며 방 박스의 월드 축 정렬 경계에 500 uu 간격을 둔다. 맵에 수동 배치한 액터와의 충돌은 검사하지 않는다.
- **층 생성 실패:** 시작 방, 비어 있지 않은 `RoomSet`, 끝 방, `IntermediateRoomCount`와 `PreBonfireRooms`의 관계를 확인한다.

자동화 테스트는 에디터 콘솔에서 `Automation RunTests PCGDungeon.PortalGraph.SeededLayersAndBounds`로 실행할 수 있다. 이 테스트는 경로 길이, 노드와 포탈 상한, 목적지 ID, 겹침, 동일 시드 재현성을 검사한다.
