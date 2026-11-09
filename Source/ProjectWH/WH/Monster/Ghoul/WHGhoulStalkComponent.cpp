#include "WHGhoulStalkComponent.h"
#include "AIController.h"
#include "NavigationSystem.h"
#include "Navigation/PathFollowingComponent.h"
#include "WH/Monster/WHMonsterCharacterBase.h"
#include "Components/SkeletalMeshComponent.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
UWHGhoulStalkComponent::UWHGhoulStalkComponent(){ SetIsReplicatedByDefault(true); }
void UWHGhoulStalkComponent::MulticastStalk_Implementation(int32 Dir)
{
 auto* M=Cast<AWHMonsterCharacterBase>(GetOwner());
 auto* Anim=M && M->GetMesh()? M->GetMesh()->GetAnimInstance():nullptr;
 if(!Anim)return;
 if(Dir){ if(auto* Clip=(Dir>0?Right:Left).Get()) Anim->Montage_Play(Clip,1.f,EMontagePlayReturnType::MontageLength,0,false); }
 else for(auto* Clip:{Left.Get(),Right.Get()}) if(Clip && Anim->Montage_IsPlaying(Clip)) Anim->Montage_Stop(.12f,Clip);
}
void UWHGhoulStalkComponent::StopStalk(AAIController* AI)
{
 if(!Side)return;
 Side=0; RetryTime=GetWorld()->GetTimeSeconds()+3.; NextCheck=0; ObservedTarget.Reset();
 if(AI){AI->StopMovement();AI->ClearFocus(EAIFocusPriority::Gameplay);}
 MulticastStalk(0);
}
bool UWHGhoulStalkComponent::UpdateStalk(AAIController* AI,AActor* Target)
{
 auto* M=Cast<AWHMonsterCharacterBase>(GetOwner());
 if(!AI||!M||!Target)return false;
 const double Now=GetWorld()->GetTimeSeconds();
 if(Side && ObservedTarget.Get()!=Target)StopStalk(AI);
 if(Now<RetryTime || Now<NextCheck)return Side!=0;
 NextCheck=Now+.20;
 const FVector Center=Target->GetActorLocation(), Here=M->GetActorLocation();
 const FVector Radial=(Here-Center).GetSafeNormal2D();
 if(FVector::Dist2D(Here,Center)>OrbitRadius+100 || FMath::Abs(Here.Z-Center.Z)>150){StopStalk(AI);return false;}
 // 플레이어 주변에 살아 있는 몬스터만 세고, 들어갈 방향을 막는 개체는 별도로 확인한다.
 TArray<FOverlapResult> Hits;
 FCollisionQueryParams Params; Params.AddIgnoredActor(M);
 GetWorld()->OverlapMultiByObjectType(Hits,Center,FQuat::Identity,FCollisionObjectQueryParams(ECC_Pawn),FCollisionShape::MakeSphere(OrbitRadius),Params);
 TSet<AActor*> Seen; bool bClear=true;
 for(const auto& H:Hits)if(auto* Other=Cast<AWHMonsterCharacterBase>(H.GetActor()); Other && !Other->IsDead() && !Seen.Contains(Other)){
 Seen.Add(Other); if(FVector::DotProduct((Other->GetActorLocation()-Center).GetSafeNormal2D(),Radial)>.78)bClear=false;
 }
 const bool bFlank=FVector::DotProduct(Target->GetActorForwardVector().GetSafeNormal2D(),Radial)<.45;
 if(Seen.Num()<CrowdCount || (bClear && bFlank && (!Side || Now-StartTime>.5)) || (Side && Now-StartTime>3.5)){StopStalk(AI);return false;}
 const FVector Tangent=FVector::CrossProduct(FVector::UpVector,Radial);
 // 타깃을 바라볼 때 오른쪽은 반시계 접선의 반대다.
 int32 Dir=Side?Side:(FVector::DotProduct(Tangent,Target->GetActorForwardVector())>0?1:-1);
 auto* Nav=FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
 for(int i=0;Nav && i<2;++i,Dir=-Dir){
 const FVector Goal=Center+(Radial-Tangent*(Dir*.49)).GetSafeNormal2D()*OrbitRadius;
 FNavLocation P;
 if(!Nav->ProjectPointToNavigation(Goal,P,FVector(50,50,150)))continue;
 if(AI->MoveToLocation(P.Location,10,false,true,false,true,nullptr,false)==EPathFollowingRequestResult::Failed)continue;
 if(!Side){StartTime=Now;ObservedTarget=Target;}
 bool bChanged=Dir!=Side; Side=Dir; AI->SetFocus(Target);
 auto* Anim=M->GetMesh()->GetAnimInstance();
 auto* Clip=(Side>0?Right:Left).Get();
 if(bChanged || (Anim && Clip && !Anim->Montage_IsPlaying(Clip)))MulticastStalk(Side);
 return true;
 }
 StopStalk(AI);return false;
}
