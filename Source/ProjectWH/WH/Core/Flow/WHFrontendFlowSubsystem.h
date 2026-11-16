#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "UObject/PrimaryAssetId.h"
#include "WHFrontendPhaseTypes.h"
#include "WHFrontendFlowSubsystem.generated.h"

class UWHLocalProgressSaveGame;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FWHOnFrontendPhaseChangedDelegate, EWHFrontendPhaseType, NewPhase, EWHFrontendPhaseType, PreviousPhase);

/**
 * UWHFrontendFlowSubsystem
 * Client-local flow controller for MainMenu -> TutorialVideo -> CharacterSelect
 * -> TutorialPractice -> Hub. Lives on UGameInstance so it survives the level
 * travels between these screens (unlike AWHGameState, which is recreated per
 * level). No replication: everything here happens before the player connects
 * to a dedicated server, so there is nothing to authorize server-side.
 *
 * Skip logic (intro video / practice level) is driven by UWHLocalProgressSaveGame,
 * which persists across game relaunches (this subsystem itself does not).
 */
UCLASS()
class PROJECTWH_API UWHFrontendFlowSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	// MainMenu "게임시작" 버튼에서 호출. 항상 CharacterSelect로 이동 (직업 선택은 매번 함).
	UFUNCTION(BlueprintCallable, Category = "Frontend")
	void StartGameFlow();

	// CharacterSelect 확정 시 호출. 인트로를 본 적 없고 인트로 영상이 지정돼 있으면 TutorialVideo로, 아니면 조작연습/Hub 판단으로 넘어감.
	UFUNCTION(BlueprintCallable, Category = "Frontend")
	void ConfirmCharacterSelect();

	// 직업 선택 화면에서 ESC(뒤로). 레벨 이동 없이 MainMenu 단계로 돌아감.
	UFUNCTION(BlueprintCallable, Category = "Frontend")
	void CancelCharacterSelect();

	// 튜토리얼 영상 위젯의 재생 종료/스킵 시 호출. 조작연습을 완료한 적 없으면 그 레벨로, 있으면 Hub로 이동.
	UFUNCTION(BlueprintCallable, Category = "Frontend")
	void CompleteTutorialVideo();

	// 조작연습 레벨의 완료 트리거에서 호출.
	UFUNCTION(BlueprintCallable, Category = "Frontend")
	void CompleteTutorialPractice();

	// 런 종료(결과창) 후 Hub(마을)로 복귀할 때 호출.
	UFUNCTION(BlueprintCallable, Category = "Frontend")
	void ReturnToHub();

	// 인게임 일시정지 메뉴 또는 Hub에서 타이틀(메인메뉴)로 나갈 때 호출.
	UFUNCTION(BlueprintCallable, Category = "Frontend")
	void ReturnToMainMenu();

	// 캐릭터 선택 화면에서 호출. UWHLocalPlayer가 이후 모든 접속에 ?Hero=로 붙인다. 출시 안 된 직업이면 거부(false).
	UFUNCTION(BlueprintCallable, Category = "Frontend")
	bool SetSelectedHero(FPrimaryAssetId HeroId);

	// 고른 영웅. 아직 안 골랐으면 기본 영웅 (WH Hero 설정).
	UFUNCTION(BlueprintPure, Category = "Frontend")
	FPrimaryAssetId GetSelectedHeroId() const;

	UFUNCTION(BlueprintPure, Category = "Frontend")
	EWHFrontendPhaseType GetCurrentPhase() const { return CurrentPhase; }

	UPROPERTY(BlueprintAssignable, Category = "Frontend")
	FWHOnFrontendPhaseChangedDelegate OnFrontendPhaseChanged;

protected:
	// TODO: 실제 레벨 에셋이 생기면 이 경로를 맞는 값으로 교체할 것 (Content/WH/Maps/ 하위 예정).
	static const FName MainMenuLevelName;
	static const FName TutorialPracticeLevelName;
	static const FName HubLevelName;

private:
	void SetPhase(EWHFrontendPhaseType NewPhase);
	void TravelToLevel(FName LevelName, EWHFrontendPhaseType NewPhase);

	// TutorialVideo를 볼 필요가 없거나 방금 다 본 뒤, 조작연습/Hub 중 어디로 갈지 판단.
	void ProceedPastIntro();

	UPROPERTY()
	TObjectPtr<UWHLocalProgressSaveGame> LocalProgress;

	EWHFrontendPhaseType CurrentPhase = EWHFrontendPhaseType::None;

	FPrimaryAssetId SelectedHeroId;
};
