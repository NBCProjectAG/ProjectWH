# 수레 호위 연결

새로 만든 `BP_WHCart`는 마차 메시와 `WH Cart Escort` 컴포넌트를 이미 포함한다. `BP_WHEscortRoute`는 고정된 이동 경로다. 둘 다 콘텐츠 브라우저의 `WH/Maps/Dungeon/Blueprints/Content/Environment/Escort`에 있다. 기존 `BP_Village_Cart`는 방 전체 BP이므로 수레로 이동시키지 않는다.

## BP_Village_Cart 안에 Cart와 Route가 있는 경우

`Cart`와 `Route`가 모두 Child Actor Component이면 수레가 부모 방 BP의 `Route` 자식 액터 안에서 스플라인을 찾는다. `Route Actor`를 수동 연결하지 않는다. 흰 스플라인 점을 편집하지 못하면 `SceneRoot` 아래에 Arrow 컴포넌트 `CartPathPoint_01`, `CartPathPoint_02` ... 를 배치한다. 호위 시작 시 이 위치들로 `Route` 스플라인을 새로 만든다. 첫 번호는 시작점, 마지막 번호는 도착점이다. `CartPathPoint_02`부터 마지막 바로 전 점까지는 방의 `WH Room Monster Spawner`들과 이름순으로 연결되어 수레가 가까워질 때 웨이브가 시작된다. 이 호위에서는 방 스포너의 `Spawn On Room Start` 자동 시작을 막고, 적이 아직 없어도 방이 클리어되지 않도록 `Manual` 클리어 규칙을 적용한다.

1. 방에 `BP_WHCart`와 `BP_WHEscortRoute`를 배치한다. 경로 BP의 스플라인 점을 시작점부터 도착점까지 편집하고 수레 컴포넌트의 `Route Actor`에 지정한다. 스플라인 시작점과 수레 초기 위치를 맞춘다. `Move Speed`, `Max Health`를 조정한다.
   - `BP_Village_Cart` 안에 `Cart` Child Actor와 `Route` 스플라인 컴포넌트를 함께 넣었다면, 수레가 부모 방 BP의 `Route`를 자동으로 찾는다. 이 경우 `Route Actor`를 지정하지 않는다.
   - `BP_Village_Cart`의 BP 편집 화면에서 스플라인 흰 점을 잡을 수 없다면 **Arrow 컴포넌트**를 `SceneRoot` 바로 아래에 추가해 `CartPathPoint_01`, `CartPathPoint_02`, `CartPathPoint_03`처럼 이름을 붙인다. `Cart`의 자식으로 넣지 않는다. 각 Arrow를 컴포넌트 목록에서 선택해 Details의 Transform 위치를 조절한다. 호위를 시작하면 이름순으로 이 위치를 읽어 `Route` 스플라인을 생성한다. 최소 두 개가 필요하다.
2. F 상호작용은 수레 컴포넌트가 생성하는 작은 충돌 구로 탐지한다. **F를 누르고 있는 동안에만** 수레가 이동한다. 손을 떼면 정지하며 다시 누르면 같은 지점부터 이동한다. 시작 시 기존 HUD 토스트에 **수레를 수호하세요**가 나온다. 상호작용은 시작할 때 수레 근처에서 해야 한다. `BP_WHCart`의 **Escort 컴포넌트 → Escort > Route > Hold Release Distance**에서 밀기 유지 거리를 cm 단위로 조정한다(기본 650cm). 플레이어와 수레 충돌 표면 사이의 거리가 이 값을 넘으면 F를 계속 누르고 있어도 수레가 멈춘다. 이동에는 주변 플레이어 수를 사용하지 않는다.
3. 카트가 방의 Child Actor라면 부모의 `WH Room`을 자동으로 찾는다. 별도 배치 액터라면 `Room Actor Override`에 방 액터를 지정한다. 방의 클리어 규칙은 `Manual`로 설정한다.
4. 방 BP에 `WH Room Monster Spawner`를 웨이브 수만큼 추가하고 각 `Spawn On Room Start`를 끈다. 기존 방 스포너처럼 Monster Set과 Monster Zone/Spawn Exit을 설정한다. 수레 컴포넌트의 `Wave Triggers`에 건물 부근 마커 액터, 스포너 **컴포넌트 이름**, 발동 반경을 같은 순서로 연결한다.
5. 계속 조금씩 소환하려면 별도 스포너를 추가하고 `Repeat Interval`, `Max Wave Count`, `Max Living Monsters`를 설정한 뒤 `Ambient Spawner Component Name`을 지정한다. 이 스포너도 `Spawn On Room Start`를 끈다. 사용하지 않을 경우 이름을 비워 둔다.
6. `Reward Chest Class`는 기본적으로 `BP_WHTreasureChest`다. 상자는 시작부터 수레에 붙어 보이지만 도착 전에는 열 수 없다. `BP_WHCart`의 **RewardChestAnchor** 컴포넌트를 옮기면 상자의 위치를 조정할 수 있다. 현재 수레 메시 `SM_Wagon02`에 맞춘 기본 위치는 `(0, -90, 124)`cm다. 도착하면 그 상자가 열리고, 수레가 파괴되면 상자를 제거한다. 별도의 `Reward Spawn Marker`를 지정한 경우에만 도착 시 해당 위치로 상자를 옮긴다. 보상은 수레 `Escort` 컴포넌트의 `Reward Loot Profile`을 사용하며, 기본값은 실제 `DT_WHTreasureChest`의 `Test_TreasureChest` 행이다. 기존 `BP_WHTreasureChest`의 직접 입력 보상 `Potion_Health_Small`은 현재 아이템 정의표에 없어 수레 보상에서는 사용하지 않는다.
7. 마지막 `CartPathPoint_` 위치에 도착 마법진을 표시한다. 기본 표시 자산은 `SM_Free_Spells_Plane`과 `M_Free_Spells_Circle`이다. `Destination Circle Scale`, `Destination Circle Height Offset`, `Destination Circle Offset`으로 조정한다. Niagara는 선택 사항이며 충돌은 없다.
8. `BP_WHCart`에 추가된 `SM_WagonWheel02` 메시를 자동으로 찾아 회전한다. 복제 위치의 끊김을 바퀴에 반영하지 않도록 밀기 중에는 `Move Speed`와 경과 시간으로 회전량을 계산한다. 기본 반지름은 60cm, 메시의 차축은 로컬 X축이다. 다른 바퀴 메시를 추가할 때는 컴포넌트 태그 `CartWheel`을 붙이고, 반대 회전이 필요하면 `CartWheelReverse`도 붙인다. `Wheel Radius Cm`, `Wheel Local Axis`, `Wheel Rotation Sign`으로 조정한다. 바퀴는 수레가 멈추면 회전하지 않는다.

서버가 이동, 체력, 웨이브, 클리어를 판정하고 위치·상태·체력을 복제한다. 호위 중 살아 있는 방 몬스터가 `Monster Damage Radius` 안에 있으면 `Damage Per Monster Per Second`만큼 수레 체력을 깎는다. 직접 공격을 구현한 BP/능력은 `Apply Cart Damage`를 호출하거나 수레 액터에 Unreal `Apply Damage`를 호출할 수 있다. 수레 체력이 0이 되면 미발동 웨이브를 한꺼번에 시작하고, 남은 적을 모두 처치한 뒤 `GiveUp` 결과로 방을 끝낸다. 성공 시 남은 소환을 멈추고 보물상자를 생성한다.

`OnEscortStateChanged`, `OnPushChanged`, `OnCartHealthChanged` 이벤트로 수레 메시, 밀기 연출, 체력바, 파괴 연출을 BP에서 연결할 수 있다. 이동 인식 반경과 디버그 원형 선은 제거했다.

## 방향과 마법진 조정

`BP_WHCart`를 열고 왼쪽 **Escort** 컴포넌트를 선택한다. Details의 `Escort > Route > Facing Yaw Offset`은 스플라인 진행 방향에 더할 수레 각도다. `SM_Wagon02`의 끌채가 로컬 `-Y`를 향하므로 기본값은 **90도**다. 수레가 거꾸로 달리면 `-90`도로 바꾸고, 옆으로 달리면 90도 단위로 조정한다. 이동 중에는 스플라인 접선 방향으로 매 프레임 회전하며 경사 때문에 수레가 기울지 않도록 Yaw만 적용한다. `CartMesh`가 루트이므로 BP 뷰포트의 메시 자체를 돌리는 대신 이 값을 사용한다.

도착 마법진은 별도 배치가 필요 없다. 수레가 실제로 따라가는 스플라인의 끝점이 중심이며, `BP_Village_Cart`에서는 마지막 `CartPathPoint_05`가 그 위치를 결정한다. 경로가 런타임에 갱신되면 마법진도 갱신된 끝점으로 이동한다. **마법진만 옮기려면** `BP_WHCart > Escort > Destination > Destination Circle Offset`의 X/Y/Z를 바꾼다. 이 값은 경로 끝점의 방향을 기준으로 하는 cm이며, `Height Offset`은 바닥에서 살짝 띄우는 높이다. 바닥 충돌 감지에 실패하면 경로 끝점의 높이를 그대로 기준으로 사용한다. 마법진은 런타임에 생성되므로 BP 편집 뷰포트에는 보이지 않고 **PIE 실행 중** 확인한다.

## 마법 이펙트 연결

- 도착 마법진: `BP_WHCart`의 **Escort → Destination**에서 `Destination Circle Mesh=SM_Free_Spells_Plane`, `Destination Circle Material=M_Free_Spells_Circle`, `Destination Circle Niagara System=None`, `Destination Circle Scale=2`, `Destination Circle Height Offset=6cm`로 지정한다. 이 평면은 원래 200×200cm라 배율 2에서 약 400×400cm가 된다. PIE에서만 보이며, 생성 여부와 최종 월드 위치는 출력 로그의 `[CartEscort] Destination circle`에서 확인할 수 있다.
- Niagara를 덧붙이고 싶을 때만 `Destination Circle Niagara System`을 지정한다. 기존 `SM_MagicCircle_Fire_Plane`은 비어 있으므로 사용하지 않는다.
- 도착 순간에는 `BP_WHCart > Escort > Destination > Arrival`의 `Arrival Effect System`이 마법진 중심에서 한 번 재생된다. 기본값은 `NS_Free_Spells_LevelUp`이다. `Arrival Effect Scale`과 `Arrival Effect Height Offset`으로 크기와 높이를 조절할 수 있으며, 에셋을 `None`으로 두면 도착 이펙트가 비활성화된다. 기존 도착 마법진은 그대로 유지된다.
- 수레 밀기 이펙트: `BP_WHCart`에서 `PushMagicEffect` 컴포넌트를 선택하고 Details의 **Niagara System Asset**에 원하는 반복형 이펙트를 지정한다. 컴포넌트의 Relative Location과 Scale로 수레 안쪽 위치를 맞춘다. F를 누르고 실제로 밀고 있을 때 자동 활성화되고, F를 놓거나 호위가 종료되면 꺼진다. `Auto Activate`는 꺼진 상태로 둔다.
- 몬스터 접근 차단: `BP_WHCart > Escort > Interaction > Monster Push Block Radius`(기본 500cm)는 수레 중심에서 살아 있는 몬스터까지의 수평 거리다. 범위 안에 몬스터가 있으면 밀기 시작이 거절되고, 이미 밀고 있었다면 F 홀드가 해제되어 수레와 밀기 이펙트가 멈춘다. 몬스터가 범위를 벗어나면 F를 다시 눌러 밀 수 있다. `0`으로 설정하면 이 기능을 끈다. 다른 층의 몬스터는 `Height Tolerance` 범위 밖이면 무시한다.
- 수레 표면 인챈트: `BP_WHCart > Push Enchant Overlay Material`의 기본값 `MI_WHCartEnchantOverlay`는 F로 수레를 미는 동안 본체와 바퀴의 Overlay Material로 적용된다. 기존 나무 재질을 덮어쓰지 않고 푸른 발광 윤곽과 흐르는 노이즈를 더한다. 손을 떼거나 호위가 종료되면 해제된다. 색·밝기·투명도는 `MI_WHCartEnchantOverlay`의 `EnchantColor`, `EnchantIntensity`, `EnchantOpacity`에서 조정한다. 기존 `PushMagicEffect` Niagara는 주변 입자용으로 함께 사용할 수 있다.
- 잠긴 보상 상자 이펙트: `BP_WHCart`의 `LockedChestShield` Niagara 컴포넌트는 `RewardChestAnchor`에 붙어 있으며 기본 자산은 `N_Shield`다. 상자가 잠긴 대기·호위 상태에서 표시되고 도착 또는 수레 파괴 시 즉시 꺼진다. 상자 크기에 맞게 이 컴포넌트의 Relative Location과 Scale을 BP에서 조절한다. `Auto Activate`는 끈 상태로 둔다.
- 파괴된 수레 외형: `BP_WHCart`의 `DestroyedCartVisual` 컴포넌트에서 파괴된 수레 Static Mesh를 지정하고 Relative Location/Rotation/Scale을 맞춘다. 호위 실패 시 기존 본체 메시를 숨기고 이 메시를 표시한다. `Escort|Destroyed > Hide Intact Wheels When Destroyed`가 켜져 있으면 기존 바퀴도 숨긴다. 파괴 메시를 지정하지 않으면 기존 외형이 유지된다. 기존 `CartMesh`의 충돌은 외형이 바뀌어도 유지된다.

## 높이·충돌·상자 열림

- 수레가 바닥에 박히면 `BP_WHCart > Escort > Route > Cart Height Offset`을 10~30cm 정도 올려 실제 바닥에 맞춘다. 시작 시와 이동 중 모두 적용되며 경로 점과 마법진은 움직이지 않는다.
- 수레 몸체는 Pawn을 막으므로 플레이어와 몬스터 모두 수레를 통과할 수 없다. 장식 바퀴는 충돌이 없다. 현재 수레 이동은 스플라인 위치로 스윕 없이 옮기므로 몬스터가 수레 앞을 점유한 경우 겹침 해소로 밀려날 수 있다. 이 현상은 별도 이동 충돌 처리로 해결해야 한다.
- `BP_WHCart`의 `HealthWidget`은 호위 중 수레 위에 체력바를 표시한다. BP에서 컴포넌트를 선택해 상대 위치를 조정할 수 있다. 체력은 서버 판정값을 복제해 표시하며 도착·파괴 시 체력바를 숨긴다.
- `BP_WHCart`에는 `DefenseTarget` 컴포넌트가 자동으로 추가된다. 방어전 시작 전에는 비활성화되고, F로 호위가 시작되면 활성화되며 도착하거나 파괴되면 해제된다. 기본 `Aggro Radius`는 3000cm이고 `BP_WHCart`의 `DefenseTarget`에서 조정한다. 일반 몬스터의 수레 우선 추적을 시험할 수 있지만, 현재 근접 공격은 캐릭터만 인정하므로 수레에 직접 타격하지 않는다. 수레 체력은 기존 근처 몬스터 초당 피해로 줄어든다. 몬스터가 접근 불가로 판단하면 잠시 수레 추적을 포기할 수 있다.
- `BP_WHTreasureChest`의 기존 `SM_VintageWoodenTreasureChest`는 단일 정적 메시라 뚜껑만 회전시킬 수 없다. 바닥과 뚜껑이 분리된 메시를 사용하고, 뚜껑을 힌지 위치의 Scene 컴포넌트 아래에 붙인다. BP의 `On Chest Opened` 이벤트에서 Timeline(0→1)으로 힌지의 상대 회전을 0→약 100도까지 보간한다. 이벤트는 첫 F 열기 때 서버와 클라이언트에서 한 번 실행된다.
