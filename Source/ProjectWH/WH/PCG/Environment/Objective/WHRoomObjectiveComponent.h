#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Blueprint/UserWidget.h"
#include "WHRoomObjectiveComponent.generated.h"

class APlayerController;
class UTextBlock;
class UWidget;
class UVerticalBox;
class UTexture2D;
class UWHRoomComponent;
class UWHRoomSacrificeComponent;
class UWHRoomInfChallengeComponent;
class UWHBreakableSpawnerLinkComponent;
class UWHCartEscortComponent;
class UWHChoiceRoomComponent;

/** 진행 수치를 어떤 방 규칙에서 읽을지. */
UENUM(BlueprintType)
enum class EWHRoomObjectiveType : uint8 { Sacrifice, InfChallenge, Hut, Bell, Cart, Door };

/** 좌측 상단 방 목표 안내창. 튜토리얼 목표창과 같은 바탕·폰트를 쓴다. */
UCLASS()
class PROJECTWH_API UWHRoomObjectiveWidget : public UUserWidget
{
    GENERATED_BODY()
public:
    UWHRoomObjectiveWidget(const FObjectInitializer& ObjectInitializer);
    /** 제목·설명 줄. 내용이 바뀔 때만 호출한다. */
    void PresentObjective(const FText& Heading, const TArray<FText>& Descriptions);
    /** 아래 진행 줄. Accent는 강조색 문구(빈 문자열이면 숨김). */
    void SetProgress(const FText& Progress, const FText& Accent, const FLinearColor& AccentColor);

    /** 안내창 전체 크기 배율. 저주방 안내창과 같은 0.56 (0.8에서 30% 축소). */
    static constexpr float PanelScale = .56f;
    static constexpr float PanelWidth = 680.f;

    UPROPERTY(EditDefaultsOnly, Category="Objective|Style") TObjectPtr<UTexture2D> FrameTexture;
    UPROPERTY(EditDefaultsOnly, Category="Objective|Style") TObjectPtr<UTexture2D> DividerTexture;
    UPROPERTY(EditDefaultsOnly, Category="Objective|Style") TObjectPtr<UObject> TitleFont;
    UPROPERTY(EditDefaultsOnly, Category="Objective|Style") TObjectPtr<UObject> BodyFont;
protected:
    virtual void NativeOnInitialized() override;
private:
    UTextBlock* MakeText(UObject* Font, float Size, const FLinearColor& Color);
    UPROPERTY(Transient) TObjectPtr<UTextBlock> Title;
    UPROPERTY(Transient) TObjectPtr<UVerticalBox> Lines;
    UPROPERTY(Transient) TArray<TObjectPtr<UTextBlock>> LineTexts;
    UPROPERTY(Transient) TObjectPtr<UWidget> ProgressDivider;
    UPROPERTY(Transient) TObjectPtr<UWidget> ProgressRow;
    UPROPERTY(Transient) TObjectPtr<UTextBlock> ProgressText;
    UPROPERTY(Transient) TObjectPtr<UTextBlock> AccentText;
};

/**
 * 방 BP에 붙여 방이 진행 중인 동안 좌측 상단에 목표와 진행 수치를 계속 띄운다.
 * 서버가 표시 여부·오두막 수치를 복제하고, 각 클라이언트는 방 안에 있는 로컬 플레이어에게만 보여준다.
 */
UCLASS(ClassGroup=(WH), meta=(BlueprintSpawnableComponent))
class PROJECTWH_API UWHRoomObjectiveComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    UWHRoomObjectiveComponent();
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
    virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Objective") EWHRoomObjectiveType ObjectiveType = EWHRoomObjectiveType::Hut;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Objective") FText Heading;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Objective") TArray<FText> Descriptions;
    /** 진행 줄에 쓰는 이름. 오두막방은 "오두막"/"고블린", 2층 거리방은 "집"/"좀비"처럼 방마다 바꾼다. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Objective") FText StructureName;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Objective") FText MonsterName;
    /** 무한도전방(감옥 상호작용 전)·종방(종 울리기 전)에 대신 보여줄 제목·설명. 제목이 비면 무한도전방은 그 단계에 띄우지 않는다. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Objective|Before Start") FText PreStartHeading;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Objective|Before Start") TArray<FText> PreStartDescriptions;
    UPROPERTY(EditAnywhere, Category="Objective") TSubclassOf<UWHRoomObjectiveWidget> WidgetClass;
    /** 희생방 현재 등급 글자색 (등급 이름 → 색). 없는 등급은 흰색. */
    UPROPERTY(EditAnywhere, Category="Objective|Sacrifice") TMap<FName, FLinearColor> GradeColors;

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
    void UpdateServerState();
    void UpdateLocalPresentation();
    bool IsPawnInRoom(const APawn* Pawn) const;
    void BuildProgress(FText& Progress, FText& Accent, FLinearColor& AccentColor) const;

    /** 서버: 방이 진행 중이고 이 방 규칙이 안내를 보여줄 단계인지. */
    UPROPERTY(Replicated) bool bShowPanel = false;
    /** 서버: 시작 전 안내(PreStart 문구)를 보여줄 단계인지. */
    UPROPERTY(Replicated) bool bPreStart = false;
    /** 방 종류별 진행 수치. 오두막: 전체/파괴, 수레: 이동%/체력%, 문: 전체/열린 수. */
    UPROPERTY(Replicated) int32 CountA = 0;
    UPROPERTY(Replicated) int32 CountB = 0;
    UPROPERTY(Replicated) int32 LivingMonsters = 0;
    /** 수레방: 수레가 부서졌는지. */
    UPROPERTY(Replicated) bool bFailed = false;

    TWeakObjectPtr<UWHRoomComponent> Room;
    TWeakObjectPtr<UWHRoomSacrificeComponent> Sacrifice;
    TWeakObjectPtr<UWHRoomInfChallengeComponent> InfChallenge;
    TWeakObjectPtr<UWHBreakableSpawnerLinkComponent> HutLinks;
    TWeakObjectPtr<UWHCartEscortComponent> Cart;
    TWeakObjectPtr<UWHChoiceRoomComponent> ChoiceRoom;
    float ServerUpdateAccumulator = 0.f;
    TMap<TWeakObjectPtr<APlayerController>, TWeakObjectPtr<UWHRoomObjectiveWidget>> LocalWidgets;
    /** 위젯마다 지금 그려진 문구가 시작 전 안내인지 (단계가 바뀌면 다시 그린다). */
    TMap<TWeakObjectPtr<APlayerController>, bool> LocalPreStart;
};
