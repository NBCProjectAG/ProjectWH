# CLAUDE.md — ProjectWH

상위 `C:\UnrealProject\CLAUDE.md`(생각 후 코딩 / 단순함 우선 / 외과적 변경)를 그대로 따름. 여기는 프로젝트 전용 내용만.

## 확정된 기술 환경

- 엔진은 UE 5.7 고정.
- 데디케이티드 서버 전제로 개발.
- 코드에서: `PlayerController(0)` 같은 로컬 플레이어 편의 접근 쓰지 말 것. `HasAuthority()` / Server RPC / Replicated 변수로만 상태 접근 (리슨 서버에선 되는데 데디케이티드에선 터짐).
- GAS + GMR (GameplayMessageRouter) 사용.
- GameMode는 `AGameModeBase`가 아닌 **`AGameMode` 상속**.

## 코드 및 파일 컨벤션

- 클래스 접두사 `WH`: `AWHPlayerController`, `AWHGameMode`, `UWHAbilitySystemComponent`.
- Struct는 `FWH` 접두사 + `Struct` 접미사, Enum은 `EWH` 접두사 + `Type` 접미사.
- **파일명 규칙**: 파일명에는 `A`나 `U` 접두사를 붙이지 않고 `WH`로 시작 (`WHGameMode.h`, `WHCharacter.h` 등).
- Public/Private 분리 없이 직관적인 도메인 폴더 구조 유지.
- 에셋 네이밍은 Epic 프리픽스 준수 (`BP_`, `WBP_`, `GA_`, `GE_`, `AS_`, `SM_`, `SK_`, `M_`, `NS_`, `IA_`, `IMC_`, `A_`, `ABP_`, `DT_`, `DA_`, `L_`).
- 자세한 내용은 [README.md](README.md) 참고.

## 폴더 구조

Content는 `Content/WH/`로 감싸고 도메인별(AbilitySystem/Characters/Input/Lobby/PCG/UI/Core...)로 나눔. Source는 `Source/ProjectWH/WH/` 아래 동일한 도메인으로 구성. 마켓 에셋은 받자마자 `Content/Fab/`로 이동.

## 브랜치

`main`(안정) / `dev`(통합) / `feat/기능명`(개인 작업).
