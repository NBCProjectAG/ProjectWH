# 마을 방 흙·잡초 자동 배치

## 구성

- 방 BP에 `WHRoomGroundDecorationComponent`를 추가한다.
- 공통 설정은 `/Game/WH/Maps/Dungeon/Data/GroundDecoration/DA_VillageGroundDecoration`을 컴포넌트의 `Preset`에 지정한다. 지정하지 않아도 C++ 기본값으로 마을 흙 데칼과 세 종류의 풀이 사용된다.
- 배치 대상이 될 **각 층의 바닥 Static Mesh Component**에 Component Tag `DecorFloor`를 넣는다. 이름이 아닌 태그를 사용한다. 바닥 메쉬의 Collision을 켜야 그 바닥 자체에만 레이캐스트할 수 있다.
- 계단, 포탈 앞, 기타 배치 금지 구역은 해당 Box/Primitive Component에 `NoGroundDecoration` 태그를 넣는다. 포탈 포인트 주변에는 `PortalClearance`가 자동 적용된다.

## 에디터에서 확인

레벨에 방 BP 인스턴스를 두고 `WHRoomGroundDecorationComponent`를 선택한 다음 `Preview Decoration`을 누른다. `PreviewSeed`를 바꾸면 패턴을 바꿔 볼 수 있고 `Clear Decoration`으로 지운다. 실제 던전 생성 시에는 생성기의 시드와 노드 ID로 다시 계산한다. 같은 방 BP가 여러 번 나와도 노드마다 다른 패턴이 나오며, 같은 던전 시드에서는 재현된다.

## 생성 방식

포탈 그래프는 방을 최종 위치로 옮긴 뒤 장식을 생성한다. 바닥 컴포넌트마다 따로 충돌 검사를 하므로, 동일 XY에 1층과 2층 바닥이 있어도 각각 올바른 높이를 사용한다. 흙은 `MI_VillageDirtDecal`의 불규칙 가장자리로 찍고 데칼마다 방향과 크기가 달라진다. 풀은 같은 패치의 내부에서 여러 메쉬를 가중치에 따라 골라 HISM으로 배치한다. 프리셋에서 패치 수, 반지름, 풀 밀도·크기, 포탈 여백을 조절할 수 있다.

## 흙 데칼 조절

`/Game/WH/Maps/Environment/Villige/Decals/MI_VillageDirtDecal`을 열어 `OpacityStrength`를 조절한다. 기본값 1.0에서는 얼룩 중앙이 바닥 색을 거의 전부 덮고, 가장자리만 부드럽게 섞인다. 부모 머티리얼 `M_VillageDirtDecal`은 `T_VillageDirtPatch`의 RGB와 Alpha를 각각 색과 투명도에 사용하고, 기존 흙 재질의 `T_Mud_N`을 노멀에 사용한다. `DirtTint`는 색 보정, `DirtRoughness`는 거칠기다. 돌의 높낮이가 실제 메쉬 형상에 들어 있다면 데칼로 그 형상까지 없앨 수는 없다. 현재 `BP_Village_2FStreet`의 프리셋에는 이 데칼 인스턴스가 이미 지정되어 있다.

## 주의

- 흙 데칼은 주변 수직 면까지 투사될 수 있다. `DecalProjectionDepth`를 바닥 두께에 맞춰 작게 설정한다.
- 바닥이 여러 개라면 해당 층의 모든 배치 대상 컴포넌트에 태그를 넣는다. `RoomBounds`와 `OverlapVolume`은 바닥 추적에 사용하지 않는다.
- 클라이언트는 서버가 복제한 장식 시드로 동일한 로컬 장식을 만든다. 풀과 데칼 개별 인스턴스는 복제하지 않는다.
