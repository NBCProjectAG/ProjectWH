# 아이템 2D 이펙트

작업 브랜치: `feat/Item_Update`. 구현과 에셋 변경은 `Source/ProjectWH/WH/Item` 및 `Content/WH/Item` 안에 있습니다.

## 현재 게임 표시 방식

게임에서는 `300034 균열의 표식`, `300032 침묵의 억제 코어`, `300033 잿빛 역병 향로`의 바닥 장판 세 종류만 표시합니다. 좀비의 비약, 사이코 억제제, 봉진부, 봉인된 마도서의 캐릭터 오오라와 억제 코어·역병 향로의 캐릭터 옆 오오라는 표시하지 않습니다. 물약·처치 효과의 게임플레이 지속 시간과 수치는 유지됩니다. 오오라 머티리얼, HLSL, 렌더링 코드, 기존 미리보기 PNG는 보관합니다. 아래 오오라별 설명과 과거 검증 기록은 처음 제작한 연출에 대한 기록입니다.

기본 경로에서 서버는 바닥 장판이 필요할 때만 시각 액터를 만들고, 클라이언트는 Billboard를 생성하거나 오오라 머티리얼을 로딩하지 않습니다. 테스트에서는 기존 연출 코드를 선택적으로 켜서 회귀 검사를 계속할 수 있습니다.

## 만들어진 효과

- **균열의 표식 (300034)**: 착용 중 방어력 감소 범위를 보라색 원형 장판으로 표시합니다. 두 겹의 외곽선, 조각 형태의 룬, 흐르는 균열 무늬가 있습니다. 기존 런타임의 `AuraRadius=400`을 읽습니다. 같은 종류의 범위 효과가 여러 개이면 가장 넓은 범위를 표시합니다.
- **좀비의 비약 (100020)**: 섭취에 성공하면 핏빛 무늬가 몸 주변으로 퍼지고 일렁입니다. 실제 `GE_WHBuffHealthLock`의 활성 핸들을 추적하므로 기존 8초 지속 시간, 재섭취 동작, 조기 해제에 맞춰 표시됩니다. 다른 물약에는 기본적으로 표시되지 않습니다.
- **침묵의 억제 코어 (300032)**: 착용하고 생존 중이면 반경 5m의 청록색 분절 장판과 은은한 간섭 오오라를 표시합니다. 장판의 파형은 안쪽으로 흐릅니다. 실제 런타임의 `AuraAttackPowerReductionPercent>0`과 `AuraRadius=500`을 읽어 연결하며 별도의 아이템 사용 이벤트가 필요하지 않습니다. 해제·사망 시 꺼집니다.
- **잿빛 역병 향로 (300033)**: 반경 4m의 검붉은 균열 장판과 위로 흐르는 잿가루·향 연기를 표시합니다. 외곽선은 거칠게 끊어져 있어 같은 4m의 보라색 방어력 감소 장판과 구분됩니다. 무늬는 1초 간격으로 맥동합니다. 적별 주기 피해는 각각 진입 후 시작하므로 이 맥동이 개별 피해 발생 시각을 뜻하지는 않습니다.
- **사이코 억제제 (100007)**: 실제 흡혈 GE가 활성화된 30초 동안 청백색 고리와 신경망을 표시합니다. 기존 피해 처리에서 소비아이템 흡혈에 인정된 적중이 발생하면 붉은 맥박이 중심으로 돌아옵니다. 기존의 장판·대시·반동 피해 제외 규칙을 따르며, 재사용 갱신과 GE 조기 제거·만료에 맞춰 표시됩니다.
- **봉진부 (300017)**: 착용만으로 표시하지 않습니다. 처치 버프의 `KillStacks>0` 및 `KillExpiresAt`를 확인해 8초 동안 황금 부적과 봉인 문자를 표시합니다. 최초 발동 시 원형 봉인이 열리며, 유지 중 추가 처치는 시간만 갱신합니다. 만료 후 다시 발동하면 봉인이 다시 열립니다.
- **봉인된 마도서 (300011)**: 처치 버프가 활성화된 동안 남청·보라색 페이지와 문자를 표시합니다. 1~5중첩을 복제하고 동적 머티리얼의 `Stacks`에 전달합니다. 중첩 하나당 페이지 조각 두 개가 추가되고 밝기도 약간 높아집니다. 8초 만료, 재처치 갱신 및 착용 해제를 따릅니다.

추천 후보 다섯 개와 최초 두 아이템, 총 일곱 아이템 모두 3D 모델이나 캐릭터 애니메이션 변경 없이 생성했습니다. 별도 PNG나 플립북 대신 UV 좌표와 시간으로 무늬를 그리는 2D 머티리얼입니다. 저장된 `.uasset`에 셰이더 코드가 들어 있으므로 실행 중 `.hlsl`이나 Python 파일을 읽지 않습니다.

## 연결 구조

`WHItemUseEffectFragment.bZombieAura`를 좀비 아이템의 Use Effects 조각에만 켰습니다. `WHItemUseComponent`가 지속형 GE 적용 성공 후 핸들을 기존 `WHRelicRuntimeComponent`로 넘깁니다.

서버의 아이템 런타임이 실제 장착된 렐릭을 보고 바닥 효과가 있을 때 `WHItemEffectVisualActor` 하나를 생성합니다. 액터는 대상 Pawn과 방어·억제·역병 장판의 반경을 하나의 RepNotify 상태로 전달합니다. 각 범위는 독립적으로 복제되어 4m와 5m 장판이 동시에 표시될 수 있습니다. PlayerController나 소유자에게만 전달되는 렐릭 목록을 시각 효과 전달 수단으로 사용하지 않습니다.

제작한 오오라 상태 필드인 `bPsychoAura`, `bSealAura`, `GrimoireStacks`와 맥동 시각은 구조체에 남아 있습니다. 현재 아이템 런타임은 이를 채우지 않습니다. 장판에는 `PlagueRadius`를 사용합니다. 기존 네 인자를 사용하는 `SetEffectState`도 유지했고, 전체 상태 설정은 `SetVisualState`를 사용합니다.

각 클라이언트는 필요한 바닥용 `DecalComponent`만 로컬로 생성합니다. 보관한 Billboard 렌더링 코드는 회귀 테스트에서 확인합니다. 액터는 Pawn의 네트워크 관련성 범위를 따르므로 그 캐릭터가 복제되는 클라이언트에 표시됩니다. 데디케이티드 서버에는 렌더링 컴포넌트를 만들지 않습니다.

머티리얼은 소프트 참조로 저장하고 렌더링이 필요한 클라이언트에서 비동기로 불러옵니다. 이미 메모리에 있는 머티리얼은 즉시 사용하고, 최초 로딩 중인 효과는 로딩 완료 후 최신 활성 상태에 따라 생성합니다. 로딩 중 만료된 효과는 다시 켜지지 않으며 액터 종료 시 해당 로딩 콜백을 취소합니다. 데디케이티드 서버는 시각용 머티리얼을 로드하지 않습니다.

효과가 모두 끝나면 액터를 파괴합니다. 사망, Pawn 교체, 런타임 종료 시 정리합니다. 캐릭터를 따라가는 위치는 클라이언트에서 계산하고 장판은 발밑의 바닥을 짧게 탐색해 투영합니다. 가까운 바닥을 찾지 못한 공중 상태에서는 장판을 숨깁니다.

장판은 범위 안내입니다. 실제 적 적용 여부는 기존 구형 범위 판정, 생존 여부, 시야 차단 판정이 결정합니다. 기존 피해량·방어력·체력 고정 규칙은 바꾸지 않았습니다.

## 런타임 최적화

- 장판의 최종 가시성만 적용합니다. 바닥이 계속 있는 동안 매 프레임 숨겼다가 표시해 렌더 상태를 재생성하지 않습니다.
- Billboard의 요소는 최초 생성 때 설정하고 실제 크기가 달라질 때만 교체합니다. 장판 크기도 반경이 달라질 때만 갱신합니다. 공격 맥동이나 중첩 변경으로 다른 레이어를 재구성하지 않습니다.
- 맥동과 중첩 머티리얼 파라미터는 값이 변경될 때만 설정합니다. 맥동 종료 후 같은 0 값을 계속 전달하지 않습니다.
- 효과 시작·종료·반경·중첩 변경은 `ForceNetUpdate()`로 신속하게 전달합니다. 사이코 적중 시각만 바뀌는 연속 공격은 일반 5Hz 복제 일정으로 최신 시각을 전달합니다. 모든 공격마다 별도 RPC를 보내지 않으며, 시각적 맥동에만 이 정책을 적용합니다.
- 장판 세 개는 바닥 탐색 한 번을 공유합니다. 발 위치가 0.1cm 넘게 바뀌거나 대상 Pawn이 바뀌면 즉시 다시 탐색합니다. 정지 상태에서는 0.1초 간격으로 갱신하여 이동·제거되는 바닥도 감지합니다. 모든 장판이 꺼지면 탐색을 중지하고 캐시를 무효화합니다.
- 로딩 완료 콜백은 당시 요청이 아닌 최신 `VisualState`를 읽습니다. 로딩 중 다른 효과로 교체되면 추가로 필요한 재질을 요청합니다.

모양, 범위, 투명 레이어 수와 셰이더는 유지했습니다. GPU 오버드로 및 거리별 표현 축소는 목표 동시 인원과 대상 하드웨어에서 별도 측정이 필요합니다. 이 변경은 CPU 갱신·바닥 질의·로딩 대기·적중 갱신 요청을 줄이며 FPS 개선율을 의미하지 않습니다.

## 모양 조정

머티리얼 위치: `/Game/WH/Item/VFX/Materials`.

| 머티리얼 | 용도 |
| --- | --- |
| `M_WHRelicDefenseGround` | 바닥 장판, Deferred Decal |
| `M_WHZombieAura` | 핏빛 오오라, 투명 Unlit 빌보드 |
| `M_WHSuppressionGround` | 청록색 분절 장판과 안쪽으로 이동하는 파형, Deferred Decal |
| `M_WHSuppressionAura` | 은은한 청록색 간섭 고리, 투명 Unlit 빌보드 |
| `M_WHPlagueGround` | 검붉은 균열과 잿빛 독무 테두리, Deferred Decal |
| `M_WHPlagueAura` | 위로 흐르는 잿가루와 향 연기, 투명 Unlit 빌보드 |
| `M_WHPsychoAura` | 청백색 고리와 적중 시 붉은 맥박, `Pulse` 동적 제어 |
| `M_WHSealAura` | 황금 부적과 발동 시 펼쳐지는 봉인, `Pulse` 동적 제어 |
| `M_WHGrimoireAura` | 남청·보라색 봉인 페이지, `Stacks` 동적 제어 |

`Tint`는 색상, `Intensity`는 밝기, `Speed`는 무늬 이동 속도입니다. 오오라 중앙을 비우고, 각 카메라에서 몸보다 뒤쪽으로 45cm 밀어 캐릭터의 가독성을 유지합니다. 캐릭터 크기에 따른 표시 크기는 캡슐 높이로 계산합니다.

`Source` 폴더의 아홉 HLSL 파일은 제작 원본입니다. `Scripts/build_item_vfx.py`는 머티리얼이 없을 때 생성하며, 이미 있는 머티리얼의 수동 편집은 보존합니다. 원본 HLSL을 수정한 후 기존 머티리얼에 적용하려면 Material Editor의 Custom 노드 코드도 갱신하거나, 제작 명령에 `-ItemVFXRefresh=M_WHPlagueGround,M_WHPlagueAura`처럼 해당 이름을 명시하세요. 명시한 머티리얼의 그래프와 파라미터는 제작 원본으로 재구성합니다. 미리보기는 `-ItemVFXShots=PlagueGround,PlagueAura`처럼 선택해서 캡처할 수 있습니다.

## 검증 및 미리보기

- C++ 빌드: `ProjectWHEditor Win64 Development`.
- 자동화 테스트: `ProjectWH.Item.Visuals.Assets`, `ProjectWH.Item.Visuals.Lifecycle`, `ProjectWH.Item.Visuals.Candidates`. 실제 후보 DataTable·사이코 아이템 GE와 재질 연결, 처치 이전 미표시, 1~5중첩 변화, 재처치 연장, 8초 및 30초 만료, 재사용 연장·조기 제거, 컴포넌트 재사용, 공격 적중 맥박 및 패시브 피해 예외, 렐릭 해제·사망·액터 정리를 확인합니다.
- 최적화 회귀 테스트: `ProjectWH.Item.Visuals.Optimization`은 일곱 효과·120프레임·120회 적중 갱신에서 렌더 상태 재생성과 바닥 탐색 횟수를 확인하고, 이동·점프·착지·바닥 제거 및 장판 해제를 검사합니다. 실제 렌더 상태를 검사하므로 `-NullRHI` 대신 `-RenderOffscreen`으로 실행합니다.
- 로딩 회귀 테스트: `ProjectWH.Item.Visuals.Streaming`은 로딩 중 효과 교체·만료·초기화 전 액터 파괴를 검사합니다. 최초 로딩 경로 검증 시 새 에디터 프로세스에서 이 테스트만 실행합니다. 전체 테스트와 같이 실행하면 앞 테스트에서 재질이 이미 로딩되어 있을 수 있습니다.
- `Scripts/preview_item_vfx.py`: 기존 BattleMage Blueprint를 미리보기 맵에 배치해 실제 Unreal 렌더러로 캡처합니다. 캐릭터 Blueprint 원본은 수정하지 않습니다.
- `Scripts/test_item_vfx_network.py`: 프로젝트의 Play As Client 설정에서 데디케이티드 서버와 클라이언트 두 개를 실행해 장판 상태 변경·숨김·재활성화·액터 파괴를 확인합니다. 두 클라이언트 모두 세 장판을 필요한 경우 표시하고 캐릭터 Billboard 컴포넌트는 만들지 않는지 검사합니다. 테스트 후 조정한 PIE 설정을 복원합니다.

네트워크 검사에는 지속 상태를 그대로 둔 채 사이코 적중 시각만 갱신하는 단계도 포함합니다. `ForceNetUpdate()`를 호출하지 않는 경로에서도 두 클라이언트가 최신 적중 시각을 받는지 비교합니다.

실제 아이템 동작은 테스트 아레나에서 범위 유물을 착용해 장판으로 확인할 수 있습니다. 봉진부와 마도서, 물약의 캐릭터 오오라는 현재 표시되지 않습니다. 기존 오오라 모양을 기록한 미리보기 PNG와 테스트용 맵은 `Preview` 폴더에 있습니다.

2026-10-14 검증 결과: Editor Development 빌드 성공, 자동화 테스트 2개 성공, 데디케이티드 서버 1개와 클라이언트 2개를 사용한 PIE 복제 검사 성공, 실제 렌더러 미리보기 캡처 성공. 로그는 프로젝트의 `Saved/Logs/ItemVFXBuild.log`, `ItemVFXTests.log`, `ItemVFXNetwork.log`, `ItemVFXPreview.log`에 있습니다. 패키징한 게임 실행 검증은 포함하지 않았습니다.

같은 날 300032 확장 검증: Editor Development 빌드, 확장한 자동화 테스트 2개, 데디케이티드 서버 1개와 클라이언트 2개의 상태·컴포넌트 표시 및 파괴 검사, 실제 렌더링 캡처를 모두 통과했습니다. 로그는 `Saved/Logs/SuppressionVFXBuild.log`, `SuppressionVFXAssets.log`, `SuppressionVFXTests.log`, `SuppressionVFXNetwork.log`, `SuppressionVFXPreview.log`입니다. 사용자가 열어 둔 에디터의 DLL 잠금을 피하기 위해 Unreal의 `-ModuleWithSuffix=ProjectWH,3241` 빌드 옵션으로 별도 DLL을 만들고 신규 검증 프로세스에서 로드했습니다. 현재 열려 있는 에디터에서는 재시작 후 확인하세요. 미리보기는 `Preview/SuppressionGround.png`, `SuppressionAura.png`, `AllEffects.png`입니다. 장판은 최대 반경을 표시하며 벽 뒤의 실제 적용 여부는 기존 시야 판정이 결정합니다.

나머지 네 후보까지 확장한 검증: Editor Development 빌드(`-ModuleWithSuffix=ProjectWH,3242`), 자동화 테스트 3개, 데디케이티드 서버 1개와 클라이언트 2개에서 일곱 효과의 상태·중첩·표시·숨김·재사용·파괴 검사를 통과했습니다. 로그는 `Saved/Logs/ItemCandidatesVFXBuild.log`, `ItemCandidatesVFXAssets.log`, `ItemCandidatesVFXTests.log`, `ItemCandidatesVFXNetwork.log`, `ItemCandidatesVFXPreview.log`입니다. 기존 두 효과를 포함한 일곱 아이템 전체를 검증했으며, 현재 열려 있는 에디터는 재시작 후 확인하세요. 개별 미리보기: `PlagueGround.png`, `PlagueAura.png`, `PsychoAura.png`, `PsychoHit.png`, `SealAura.png`, `GrimoireOneStack.png`, `GrimoireFiveStacks.png`. 전체 동시 표시: `AllSevenEffects.png`.

재실행 예시(프로젝트 경로와 엔진 버전은 현재 환경 기준):

```powershell
& 'C:/Program Files/Epic Games/UE_5.7/Engine/Binaries/Win64/UnrealEditor-Cmd.exe' `
  'C:/UnrealProject/CH7/ProjectWH/ProjectWH.uproject' `
  -run=pythonscript `
  '-script=C:/UnrealProject/CH7/ProjectWH/Content/WH/Item/VFX/Scripts/build_item_vfx.py' `
  -unattended -NullRHI -nosound
```

외부 이미지 생성 도구를 사용하지 않고, 이펙트 무늬를 절차적 셰이더로 제작했습니다.

2026-10-14 최적화 검증: Editor Development 빌드와 자동화 테스트 5개가 성공했습니다. 최초 비동기 로딩 검사는 별도의 새 프로세스에서도 성공했습니다. 정지 상태에서 일곱 효과를 활성화하고 120프레임 동안 120회 적중 갱신한 테스트의 렌더 상태 재생성은 0회, 추가 바닥 탐색은 18회였습니다. 이동·점프·착지·바닥 제거 검사도 통과했습니다. 이는 해당 테스트의 작업 횟수이며 실게임 FPS나 GPU 개선율 측정은 아닙니다. 로그: `Saved/Logs/ItemVFXOptimizationBuild.log`, `ItemVFXOptimizationTests.log`, `ItemVFXStreamingTests.log`. 패키징 실행과 다수 플레이어 GPU 부하 검증은 포함하지 않았습니다.

최종 네트워크 검사도 데디케이티드 서버 1개와 클라이언트 2개에서 성공했습니다. 적중 시각만 변경하는 마지막 단계를 포함한 상태 검사 5단계와 액터 파괴를 확인했습니다. 로그: `Saved/Logs/ItemVFXOptimizationNetwork.log` (`ITEM_VFX_NETWORK_SUCCESS dedicated_server=1 clients=2 effects=7`). 이 검사는 같은 프로세스의 PIE이며 패킷 손실·지연 또는 실기기 간 통신 검증은 아닙니다.

2026-10-14 장판 전용 변경 검증: Editor Development 빌드와 VFX 자동화 테스트 6개가 통과했습니다. 새 `DisabledAuras` 테스트는 물약만 활성일 때 시각 액터가 생성되지 않고, 범위 유물 세 종류의 장판은 남으며, 캐릭터 Billboard는 하나도 생성되지 않는지 검사합니다. 보관한 오오라 렌더링 경로는 기존 테스트에서 별도로 검증합니다. 데디케이티드 서버 1개·클라이언트 2개의 PIE 네트워크 검사도 5단계 모두 성공했고 각 클라이언트에서 `ground=3 character_auras=0`을 확인했습니다. 로그: `Saved/Logs/ItemVFXGroundOnlyBuild.log`, `ItemVFXGroundOnlyTests.log`, `ItemVFXGroundOnlyNetwork.log`. 패키징 실행 검증은 포함하지 않았습니다.
