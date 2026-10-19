#include "WHRockfallSurvivalRule.h"

#include "Engine/World.h"
#include "TimerManager.h"
#include "WH/PCG/WHRoomComponent.h"

void UWHRockfallSurvivalRule::BeginRule_Implementation()
{
	UWHRoomComponent* Room = GetRoom();
	if (!Room || !Room->GetOwner()->HasAuthority() || Room->GetRoomState() != EWHRoomStateType::Active) return;
	SurvivalEndsAt = GetWorld()->GetTimeSeconds() + FMath::Max(1.f, SurvivalDuration);
	GetWorld()->GetTimerManager().SetTimer(SurvivalTimerHandle, this, &ThisClass::CheckSurvival, 0.2f, true);
	UE_LOG(LogTemp, Log, TEXT("[낙석 생존] %s: %.1f초 생존 시작"), *GetNameSafe(Room->GetOwner()), SurvivalDuration);
}

void UWHRockfallSurvivalRule::EndRule_Implementation()
{
	if (UWorld* World = GetWorld()) World->GetTimerManager().ClearTimer(SurvivalTimerHandle);
}

void UWHRockfallSurvivalRule::CheckSurvival()
{
	UWHRoomComponent* Room = GetRoom();
	if (!Room || !Room->GetOwner()->HasAuthority() || Room->GetRoomState() != EWHRoomStateType::Active)
	{
		EndRule_Implementation();
		return;
	}
	// 방 안에 생존자가 있는 경우에만 성공으로 처리한다.
	if (GetWorld()->GetTimeSeconds() >= SurvivalEndsAt && !Room->GetPlayersInRoom().IsEmpty())
	{
		UE_LOG(LogTemp, Log, TEXT("[낙석 생존] %s: 생존 성공"), *GetNameSafe(Room->GetOwner()));
		Room->ClearRoom();
	}
}
