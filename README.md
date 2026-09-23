# ProjectWH (Witch Hunter)

3D 멀티플레이어(데디케이티드 서버) 협동 로그라이트 액션 RPG.  
Unreal Engine 5.7, C++ + Blueprint, GAS, GMR

---

## 1. 코드 컨벤션 (Code Conventions)

* **클래스 접두사**: `WH`
  * Actor: `AWH` (예: `AWHGameMode`, `AWHCharacter`, `AWHPlayerController`)
  * UObject / Component: `UWH` (예: `UWHAbilitySystemComponent`, `UWHRunStateBase`)
  * Struct: `FWH` 및 접미사 `Struct` (예: `FWHRunPhaseStateDataStruct`)
  * Enum: `EWH` 및 접미사 `Type` (예: `EWHRunPhaseType`)
* **파일명 규칙**: **`A`나 `U` 접두사를 파일명에 붙이지 않고 `WH`로 시작**
  * 예: `WHGameMode.h / .cpp`, `WHCharacter.h / .cpp`, `WHPlayerController.h / .cpp`
* **헤더 및 파일 분리**:
  * 파스칼 표기법 사용, boolean 변수는 `b` 접두사 (예: `bIsJumping`)
  * 하나의 헤더에 하나의 Struct/Enum 원칙 (공용 타입은 Types 헤더에 모아 관리)
* **데디케이티드 서버 원칙**:
  * `PlayerController(0)` 등 로컬 인덱스 접근 절대 금지
  * `HasAuthority()`, Server RPC, Replicated 프로퍼티로만 상태 접근

---

## 2. 에셋 네이밍 컨벤션 (Asset Naming Conventions)

| 타입 | 프리픽스 | 예시 |
|---|---|---|
| Blueprint | `BP_` | `BP_WHPlayerCharacter` |
| Widget Blueprint | `WBP_` | `WBP_WHHealthBar` |
| Gameplay Ability | `GA_` | `GA_WHDash` |
| Gameplay Effect | `GE_` | `GE_WHDamage` |
| Attribute Set | `AS_` | `AS_WHCharacterAttributes` |
| Gameplay Tag | `Category.Name` | `Character.State.Invincible` |
| Static Mesh | `SM_` | `SM_Rock` |
| Skeletal Mesh | `SK_` | `SK_Wizard01` |
| Material | `M_` | `M_Toon` |
| Material Instance | `MI_` | `MI_Wizard01_Skin` |
| Texture | `T_` | `T_Wizard01_BaseColor` |
| Sound Cue | `S_` | `S_Wizard01_Hit` |
| Sound Class | `SCL_` | `SCL_SFX` |
| Niagara System | `NS_` | `NS_HitEffect` |
| Input Action | `IA_` | `IA_Jump` |
| Input Mapping Context | `IMC_` | `IMC_Default` |
| Animation Sequence | `A_` | `A_Wizard01_Idle` |
| Animation Blueprint | `ABP_` | `ABP_Wizard01` |
| DataTable | `DT_` | `DT_MonsterStats` |
| DataAsset | `DA_` | `DA_HealthPotion` |
| Level/Map | `L_` | `L_MainMenu`, `L_Tutorial`, `L_Hub`, `L_Lobby` |

* **표준 레벨 규약**:
  - `L_MainMenu`: 타이틀 화면 (게임 시작, 옵션, 크레딧)
  - `L_Tutorial`: 신규 유저 필수 조작 실습 솔로 레벨 (이동, 기본 공격, 저스트 회피, 패링)
  - `L_Hub`: 메인 마을/전초기지 (솔로 인스턴스, 정비 및 상점)
  - `L_Lobby`: 1~3인 파티 세션 대기실 (호스트 리슨서버, 전원 레디 시 데디서버 출발)

* **접두사가 겹칠 때**: 접두사가 겹쳐도 실제 쓰이는 프로퍼티 타입(노출 범위)까지 겹치는 경우는 거의 없어서 큰 문제는 안 됨. 다만 두 애셋이 같은 계열(예: 둘 다 3D 메시)이라 혼동 위험이 크면, 풀네임에서 처음 갈라지는 지점을 반영해 한쪽 접두사를 확장한다 (예: `SM_`/`SK_`는 Epic 표준이라 그대로, 새로운 충돌이 생기면 이 방식으로 해결).

---

## 3. 폴더 구조 (Folder Structure)

* `Source`는 `Source/ProjectWH/WH/`로 감싸고 도메인별 ➔ 역할별 순으로 관리합니다.
* `Content`는 `Content/WH/`로 감싸서 관리하며, Fab/마켓플레이스 에셋은 다운로드 즉시 `Content/Fab/`로 격리 이동합니다.
* **분류 기준은 애셋 종류가 아니라 용도(도메인)**: 블루프린트/데이터/메시 등을 타입별로 나누지 않고, 아이템·캐릭터·레벨 등 실제 쓰이는 곳(도메인) 기준으로 함께 배치한다. `Source`의 도메인 폴더 구조와 `Content`의 도메인 폴더 구조가 최대한 유사하게 대응되도록 유지한다 (Epic 공식 권장사항이자 Lyra 샘플 프로젝트 방식과도 일치).

```text
Source/ProjectWH/
├── ProjectWH.Build.cs / .Target.cs / ProjectWHEditor.Target.cs
└── WH/
    ├── Core/             # GameMode(AGameMode 상속), GameState, PlayerController, PlayerState
    ├── AbilitySystem/    # GAS 관련 (ASC, AttributeSet, GameplayAbility)
    ├── Characters/       # Character / Pawn
    ├── Input/            # Enhanced Input 관련
    ├── Lobby/            # 세션 및 매칭
    ├── PCG/              # 절차적 던전 생성
    └── UI/               # UIManagerSubsystem, ViewModels, Widgets

Content/WH/
├── Maps/                 # 레벨 (.umap) — L_MainMenu, L_Tutorial, L_Hub, L_Lobby
│   └── Sandbox/          # 개인별 테스트 샌드박스 맵
├── AbilitySystem/
├── Characters/
├── Input/
├── Lobby/
├── PCG/
└── UI/

Content/Fab/              # 마켓플레이스 / Fab 다운로드 에셋 보관소
```

### 외부(Fab/마켓플레이스) 애셋 가져오기

1. Fab에서 에셋 팩을 임포트하면 대부분 자체 고유 폴더로 포장된 채로 `Content/Fab/`에 들어온다 — 경로 변경 없이 그대로 둬도 됨.
2. 실제로 쓸 애셋만 우리 도메인 폴더로 편입시키려면 **마이그레이트(Migrate)**로 필요한 것만 옮긴다. 딸려오는 연관 애셋(머티리얼 등)도 같이 정리한다.
3. 루트에 폴더가 흩어진 상태로 들어온 경우엔 (a) FBX로 익스포트 후 원하는 위치에 재임포트, 또는 (b) 원하는 최종 경로에 폴더를 먼저 만들어두고 그쪽으로 마이그레이트.
4. 단일 애셋만 가져오는 경우엔 처음부터 우리 자체 애셋과 동일한 기준으로 경로를 정해서 임포트한다.

---

## 4. Git 브랜치 전략 (Git Branching Rules)

```text
main   → 출시 및 시연용 안정 릴리즈 브랜치
dev    → 전체 팀원 통합 및 QA 브랜치 (모든 PR은 dev로 머지)
feat/* → 개인별 기능 개발 브랜치 (dev에서 분기 후 PR 생성)
```
