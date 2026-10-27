# 저주 기믹 재사용 구조

## 재사용: WHGimmickCurseComponent

새로 추가하면 Curse Definitions는 비어 있다. 몬스터/초소/방/정지/클리어를 만들거나 시작하지 않는다.

다른 스테이지 마법사 BP에서 사용할 때:

1. WHGimmickCurseComponent를 추가한다.
2. Curse Definitions에 이름과 GE를 지정한다. Multiplier는 효과 배율, Duration은 음수면 GE 원래 지속시간, 양수면 지정 초로 덮어쓴다.
3. 서버에서 Apply Configured Curse(Target, CurseId)를 호출한다. 또는 Apply Curse에 효과 구조체를 직접 전달한다.
4. Remove Curse(Target, CurseId), Remove Curse From All Targets(CurseId), Remove All Curses로 자신이 부여한 효과만 해제한다.
5. 같은 컴포넌트의 같은 대상·ID를 반복 호출해도 중복 적용하지 않는다. 다른 시전자는 같은 ID를 써도 각자 핸들을 소유한다.
6. 시전자 사망과 연결하려면 사망 이벤트에서 Remove All Curses를 호출하거나 Remove Curses On Owner Death를 켠다(표준 Dead 태그를 사용하는 액터).
7. 컴포넌트 종료 시 자신이 건 효과를 정리한다.

이동 반전 GE를 사용할 때는 Reverse Move Action/Source Context도 지정한다. 현재 입력 에셋은 IA_Move / IMC_Default다. 원본 입력 에셋은 수정하지 않는다.

반전 입력 상태는 대상 Pawn에 생성하는 내부 WHCurseInputReceiverComponent를 통해 복제한다. 대상 Pawn은 복제되는 액터여야 한다. 시전자가 클라이언트 관련성 범위를 벗어나도 대상 입력 처리가 유지된다.

Reverse Skill Targeting Movement는 해제 시 캐릭터 이동만 반전, 체크 시 스킬 조준점 이동까지 반전한다. 여러 반전 출처가 겹치면 하나의 입력 매핑으로 처리하며 조준 반전은 활성 출처 중 하나라도 요청하면 켜진다. 마지막 출처가 해제되면 임시 매핑을 제거한다.

## 선택적 방 진행: WHRoomCurseComponent

새 컴포넌트의 Groups / Spawn Slots / Curse Effects는 비어 있다. 자동 시작·자동 배치·입장 안내·월드 정지·남은 몬스터 사망 처리는 기본으로 실행되지 않는다.

- Groups: 논리 그룹 배열. 물리적인 초소가 필수는 아니다. 고유 Group Id와 필요할 때만 Center Component Name을 지정한다.
- Spawn Slots: 수 제한 없는 배치 배열. 기존 Tower 필드는 호환성을 유지하며 에디터에서는 Group Index로 표시된다.
- Curse Pool: 그룹별 추첨 후보. 빈 목록이면 그 그룹은 저주를 부여하지 않는다. Skill1Seal은 스킬 봉인 후보이며 슬롯 1/2를 추가 추첨한다.
- Auto Start On Party Entry: 파티 입장 시 자동 시작. 끄면 BP의 Start Encounter로 시작한다.
- Spawn Configured Members: 배치 목록에서 생성. 끄면 외부 스포너가 만든 몬스터를 Register Encounter Member로 등록할 수 있다.
- Clear Policy: 수동 Finish Encounter / 지정 그룹의 주술사(저주 출처) 전부 사망 / 등록 몬스터 전부 사망 중 선택한다.
- Required For Clear: 출처 사망 조건에 포함할 그룹을 지정한다. 그룹에 여러 출처가 있으면 그 출처가 모두 죽어야 그룹 사망으로 처리한다.
- Escorts Protect Leader / Damage Reduction Per Escort: 그룹별 호위 보호 사용 여부와 비율. 합계 100% 이상이면 완전 보호 GE를 사용한다.
- Enrage Archers On Leader Death / Archer Attack Multiplier: 그룹별 사망 후 아처 강화 여부와 배율. 한 번만 적용한다.
- Apply Member Policy / Fix Leader Pose / Constrain Members To Bounds: 방 전용 고정·층 내 제한 사용 여부. 끄면 해당 방 정책을 붙이지 않는다.
- Enable Entry Presentation / Pause World For Entry / Intro Seconds / Intro Heading: 안내와 월드 정지를 각각 선택한다. 해제는 실제 시간 기준 자동이다.
- Kill Remaining Monsters On Clear / Cleanup Monster Attacks On Clear: 종료 시 남은 몬스터 사망과 해당 몬스터의 공격 정리를 선택한다. 강제 사망은 항상 드랍을 차단한다.
- Reapply Curses While Active: 진행 중 효과 재적용 여부. 플레이어별 최초 추첨 결과를 유지한다.

## 현재 BP_Cave_Curse에 저장된 개별 설정

현재 방에만 빨강·파랑 두 그룹과 28개 배치 지점이 저장되어 있다. 재사용 클래스의 필수 구성이나 자동 기본 조합이 아니다. 다른 BP에서 컴포넌트를 새로 추가하면 이 배치는 따라가지 않는다. BP_Cave_Curse 자체를 복제하면 그 BP에 저장된 편집 데이터가 복제되며 배열과 옵션을 바꿀 수 있다.

현재 방은 2명의 주술사, 호위병 8, 아처 8, 일반 고블린 10이다. 각 주술사 사망 시 담당 저주만 해제하고 담당 아처만 2배 강화한다. 두 그룹의 주술사 사망으로 클리어하고 남은 몬스터는 드랍 없이 사망한다. 전원 입장 안내와 월드 정지는 2초로 저장되어 있다.

기존 배치 컴포넌트의 메시·위치·충돌과 스폰 위치는 설정 이전 전후로 대조했다. RoomSet / FloorMode에는 자동 등록하지 않는다.

## 현재 남아 있는 별도 사항

- 포션 금지는 아이템 Fragment의 BlockedOwnerTags와 서버 UseItemOnServer에서 처리한다. 공용 HP 처리·흡혈·장비 HP는 변경하지 않는다.
- 현재 BP는 기존에 저장되어 있던 회복 포션 금지 ON / 전체 포션 금지 OFF 설정을 유지한다. 과일의 차단 태그도 이번 재사용 분리 작업에서 임의로 바꾸지 않는다.
- 스킬바 미획득 잠금 표시 연결과 최종 저주 아이콘 제작은 이 재사용 구조 분리 작업에 포함하지 않았다. 기존 임시 텍스처가 남아 있다.
- 공용 캐릭터/GAS/UI/몬스터 원본 코드는 이 분리 작업에서 수정하지 않는다.
- 임시 검증 스크립트와 결과는 Saved/CurseReusableRefactor_20261027에만 둔다. 자동화 테스트 C++를 추가하지 않는다.
- 이번 작업은 commit/push/PR 요청이 아니며 이를 실행하지 않는다.

## 이번 분리 작업의 검증 결과

- ProjectWHEditor Win64 Development 빌드 성공.
- 새 컴포넌트의 빈 설정과 기존 방의 129개 배치 컴포넌트 유지 확인.
- 데디케이티드 서버 + 클라이언트 2명: 기존 28마리, 2초 월드 정지/안내, 보호 100%, 호위 소실 반영, 담당 아처만 2배, 출처별 해제, 강제 사망 드랍 차단 확인.
- 방 밖의 별도 발동자 2개: 같은 ID의 저주 독립 소유, 중복 호출 방지, 기간 만료, 출처별 입력 매핑 유지/최종 제거 확인.
- 런타임에서 3개 그룹·4마리·플레이어당 3개 저주로 변경한 별도 검증 통과. 세 출처가 모두 죽어야 클리어됨.
- 조준 반전 체크박스의 실제 키 입력 방향 검증은 미완료. 입력 매핑 설치/중첩/제거 검증과 구분한다.
- 검증 PIE 종료, 임시 배치 폐기, 에디터 정상 종료 확인.
- 상세 결과: Saved/CurseReusableRefactor_20261027/final_verification.json (로컬 검증 자료).

## 샤먼 연동 추가 소환 (2026-10-27)

최초 28마리는 기존 Spawn Slots 생성 방식을 유지한다. 고정 스포너 전환은 생성 결과 API 검토가 필요한 다음 단계다.

- WHRoomCurseComponent의 Leader Summons 배열은 새 컴포넌트에서 비어 있다.
- 항목별 Leader Slot Name으로 실제 등록된 샤먼을 찾고, Spawner Component Name으로 기존 WHRoomMonsterSpawnerComponent를 연결한다. 색상·개수는 하드코딩하지 않는다.
- Interval과 First Delay는 게임 시간 기준이다. 0 이하 Interval, 음수 First Delay, 중복 연결, 잘못된 스포너/몬스터 세트/존 설정은 시작 전에 검증한다.
- 현재 BP_Cave_Curse에는 빨강·파랑 연결 각각 Interval=3 / First Delay=3이 저장되어 있다. 입장 안내가 끝나고 Combat에 진입한 뒤 3초 후 첫 추가 소환이다.
- 연결된 스포너의 Max Living Monsters는 각각 10이다(추가분만 계산, 0이면 제한 없음). 이 상한은 이번 검토안의 조절 가능한 시험값이다.
- 스포너는 자동 시작 OFF / Source Actor Class=None / Repeat Interval=0으로 두고 SpawnWave만 호출한다. 내부 반복과 중복되지 않는다.
- 기존 단일 일반 고블린 세트 DA_MonsterSet_Totem을 읽기 전용으로 재사용한다. 별도 몬스터 BP나 DA를 추가하지 않는다.
- 소환 존은 CurseSummonZone_Red/Blue이다. Monster 카테고리, 생성 단계 Min/Max=0, Allow Elevated Floor=ON이다. 방의 Spawn Monsters During Generation은 기존대로 OFF다.
- 소환 실패와 생존 상한 도달 시 회차를 건너뛰고 다음 주기를 기다린다. 실패분을 몰아서 생성하지 않는다.
- 샤먼 사망·파괴·소실 시 해당 연결을 영구 중지한다. 이미 생성된 고블린은 남는다.
- 생성된 추가분도 Goblin 역할로 저주방 Members에 등록한다. 보호 호위 수와 아처 강화 대상에 포함되지 않는다.
- 전투 드랍은 기존 Suppress Combat Drops 설정을 따른다. 클리어 강제 사망 시에는 최초분과 추가분 모두 드랍을 차단한다.
- Completing 및 EndPlay에서는 연결을 비활성화한다. 소환은 서버 Combat 중에만 실행된다.
- 공용 스포너·캐릭터·GAS·UI·몬스터 원본·RoomSet/FloorMode는 이번 추가 소환 작업에서 수정하지 않았다.

설정/검증 자료: Saved/CurseLeaderSummon_20261027 (로컬 전용).
