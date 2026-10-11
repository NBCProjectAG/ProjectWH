#include "WHAnimNotifyState_LoadArrow.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Animation/AnimNotifyLibrary.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/Actor.h"

namespace
{
 template<class T> T* FindProp(USkeletalMeshComponent* Mesh, FName Name)
 {
  if (!IsValid(Mesh) || !IsValid(Mesh->GetOwner())) return nullptr;
  TInlineComponentArray<T*> Props(Mesh->GetOwner());
  for (T* Prop : Props)
   if (IsValid(Prop) && Prop->GetFName()==Name && Prop->IsAttachedTo(Mesh)) return Prop;
  return nullptr;
 }
 // Sequence notifies inside a montage carry montage time. Convert it using
 // the matching segment so offsets and per-segment playback rates stay in sync.
 float SourceTime(USkeletalMeshComponent* Mesh, UAnimSequenceBase* Sequence, const FAnimNotifyEventReference& Ref)
 {
  const float TrackTime=Ref.GetCurrentAnimationTime();
  const UAnimMontage* Montage=Cast<UAnimMontage>(Ref.GetSourceObject());
  if (!Montage && Mesh && Mesh->GetAnimInstance())
   Montage=Mesh->GetAnimInstance()->GetCurrentActiveMontage();
  if (Montage)
   for (const FSlotAnimationTrack& Slot : Montage->SlotAnimTracks)
    if (const FAnimSegment* Segment=Slot.AnimTrack.GetSegmentAtTime(TrackTime))
     if (Segment->GetAnimReference()==Sequence)
      return Segment->ConvertTrackPosToAnimPos(TrackTime);
  return TrackTime;
 }
 void Show(USceneComponent* Prop, bool Visible)
 {
  if (Prop) { Prop->SetVisibility(Visible); Prop->SetHiddenInGame(!Visible); }
 }
}
UWHAnimNotifyState_LoadArrow::UWHAnimNotifyState_LoadArrow()
{
#if WITH_EDITORONLY_DATA
 bShouldFireInEditor=true;
 NotifyColor=FColor(80,200,120);
#endif
}
void UWHAnimNotifyState_LoadArrow::Apply(USkeletalMeshComponent* Mesh, float Time) const
{
 auto* Hand=FindProp<UStaticMeshComponent>(Mesh,HandComponentName);
 auto* Nocked=FindProp<UStaticMeshComponent>(Mesh,NockedComponentName);
 auto* Bow=FindProp<USkeletalMeshComponent>(Mesh,BowComponentName);
 // Animation-only editor previews have no equipped props.
 if (!Hand || !Nocked || (!bBowOnly && HandRelativeKeys.IsEmpty())) return;
 if (Bow && BowAnimation)
 {
  auto* Instance=Bow->GetSingleNodeInstance();
  if (!Instance || Instance->GetCurrentAsset()!=BowAnimation)
  {
   Bow->SetAnimationMode(EAnimationMode::AnimationSingleNode);
   Bow->SetAnimation(BowAnimation);
  }
  Bow->SetPlayRate(0.f);
  Bow->SetPosition(FMath::Clamp(Time,0.f,BowAnimation->GetPlayLength()),false);
  Bow->RefreshBoneTransforms();
 }
 if (bBowOnly)
 {
  Show(Hand,false);
  Show(Nocked,ReleaseTime < 0.f || Time < ReleaseTime);
  return;
 }
 const float Frame=FMath::Clamp(Time*FMath::Max(SampleRate,1.f),0.f,float(HandRelativeKeys.Num()-1));
 const int32 A=FMath::FloorToInt(Frame);
 const int32 B=FMath::Min(A+1,HandRelativeKeys.Num()-1);
 FTransform Pose;
 Pose.Blend(HandRelativeKeys[A],HandRelativeKeys[B],Frame-A);
 Hand->SetRelativeTransform(Pose);
 const bool IsNocked=Time>=NockTime;
 if (IsNocked)
 {
  // Match the live socket exactly at handoff, including the bow's inherited scale.
  Hand->SetWorldTransform(Nocked->GetComponentTransform());
 }
 Show(Hand,Time>=RevealTime && !IsNocked);
 Show(Nocked,IsNocked);
}
void UWHAnimNotifyState_LoadArrow::PreviewAtTime(USkeletalMeshComponent* Mesh,float Time) const { Apply(Mesh,Time); }
UWHAnimNotifyState_LoadArrow* UWHAnimNotifyState_LoadArrow::InstallOnSequence(UAnimSequence* Sequence,UAnimSequence* BowSequence,const TArray<FTransform>& Keys)
{
#if WITH_EDITOR
 if (!Sequence || !BowSequence || Keys.Num()<2) return nullptr;
 Sequence->Modify();
 Sequence->Notifies.RemoveAll([](const FAnimNotifyEvent& Event) { return Cast<UWHAnimNotifyState_LoadArrow>(Event.NotifyStateClass)!=nullptr; });
 auto* State=NewObject<UWHAnimNotifyState_LoadArrow>(Sequence,NAME_None,RF_Transactional);
 State->BowAnimation=BowSequence;
 State->HandRelativeKeys=Keys;
 if (Sequence->AnimNotifyTracks.IsEmpty()) Sequence->AnimNotifyTracks.Emplace(TEXT("1"),FLinearColor::White);
 FAnimNotifyEvent& Event=Sequence->Notifies.AddDefaulted_GetRef();
 Event.NotifyStateClass=State;
 Event.NotifyName=TEXT("WH Load Arrow");
 Event.Guid=FGuid::NewGuid();
 Event.TrackIndex=0;
 Event.Link(Sequence,0.f);
 Event.SetDuration(Sequence->GetPlayLength());
 Event.EndLink.Link(Sequence,Sequence->GetPlayLength());
 Sequence->RefreshCacheData();
 Sequence->MarkPackageDirty();
 return State;
#else
 return nullptr;
#endif
}
void UWHAnimNotifyState_LoadArrow::NotifyBegin(USkeletalMeshComponent* Mesh,UAnimSequenceBase* Sequence,float,const FAnimNotifyEventReference& Ref)
{ Apply(Mesh,SourceTime(Mesh,Sequence,Ref)); }
void UWHAnimNotifyState_LoadArrow::NotifyTick(USkeletalMeshComponent* Mesh,UAnimSequenceBase* Sequence,float,const FAnimNotifyEventReference& Ref)
{ Apply(Mesh,SourceTime(Mesh,Sequence,Ref)); }
void UWHAnimNotifyState_LoadArrow::NotifyEnd(USkeletalMeshComponent* Mesh,UAnimSequenceBase*,const FAnimNotifyEventReference& Ref)
{
 Show(FindProp<UStaticMeshComponent>(Mesh,HandComponentName),false);
 if ((bBowOnly && ReleaseTime >= 0.f) || !UAnimNotifyLibrary::NotifyStateReachedEnd(Ref))
  Show(FindProp<UStaticMeshComponent>(Mesh,NockedComponentName),false);
}
