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
| Niagara System | `NS_` | `NS_HitEffect` |
| Input Action | `IA_` | `IA_Jump` |
| Input Mapping Context | `IMC_` | `IMC_Default` |
| Animation Sequence | `A_` | `A_Wizard01_Idle` |
| Animation Blueprint | `ABP_` | `ABP_Wizard01` |
| DataTable | `DT_` | `DT_MonsterStats` |
| DataAsset | `DA_` | `DA_HealthPotion` |
| Level/Map | `L_` | `L_Floor_Duel` |

---

## 3. 폴더 구조 (Folder Structure)

* `Source`는 `Source/ProjectWH/WH/`로 감싸고 도메인별 ➔ 역할별 순으로 관리합니다.
* `Content`는 `Content/WH/`로 감싸서 관리하며, Fab/마켓플레이스 에셋은 다운로드 즉시 `Content/Fab/`로 격리 이동합니다.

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
├── Maps/                 # 레벨 (.umap) — L_ 프리픽스
│   └── Sandbox/          # 개인별 테스트 샌드박스 맵
├── AbilitySystem/
├── Characters/
├── Input/
├── Lobby/
├── PCG/
└── UI/

Content/Fab/              # 마켓플레이스 / Fab 다운로드 에셋 보관소
```

---

## 4. Git 브랜치 전략 (Git Branching Rules)

```text
main   → 출시 및 시연용 안정 릴리즈 브랜치
dev    → 전체 팀원 통합 및 QA 브랜치 (모든 PR은 dev로 머지)
feat/* → 개인별 기능 개발 브랜치 (dev에서 분기 후 PR 생성)
```
