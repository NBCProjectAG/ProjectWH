#include "WHReaperGazeMesh.h"
#include "WH/Monster/Boss/Lich/AI/WHLichCombatAI.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/Pawn.h"

void UWHReaperGazeMesh::FinalizeBoneTransform()
{
    auto& Bones = GetEditableComponentSpaceTransforms();
    if (Combat.IsValid() && bNeedToFlipSpaceBaseBuffers && GetSkeletalMeshAsset())
    {
        if (Neck == INDEX_NONE)
        {
            Neck = GetBoneIndex(TEXT("Bip001-Neck"));
            Head = GetBoneIndex(TEXT("Bip001-Head"));
            const auto& Ref = GetSkeletalMeshAsset()->GetRefSkeleton();
            for (int32 I = 0; Neck != INDEX_NONE && Head != INDEX_NONE && I < Ref.GetNum(); ++I)
            {
                if (I == Neck || Ref.BoneIsChildOf(I, Neck)) NeckBranch.Add(I);
                if (I == Head || Ref.BoneIsChildOf(I, Head)) HeadBranch.Add(I);
            }
        }
        if (Bones.IsValidIndex(Head) && Bones.IsValidIndex(Neck))
        {
            // Face normal measured from the Reaper mesh, expressed in head-bone space.
            static const FVector FaceAxis = FQuat(-.68720579,-.09114274,-.72016691,-.02829872)
                .UnrotateVector(FVector(-.09584575,.99539620,0.)).GetSafeNormal();
            const FVector Face = Bones[Head].GetRotation().RotateVector(FaceAxis);
            const FRotator Facing = Face.Rotation();
            FVector2D Goal = FVector2D::ZeroVector;
            if (const APawn* Victim = Combat->GetCloseGazeTarget())
            {
                const FVector Eye = GetComponentTransform().InverseTransformPosition(Victim->GetPawnViewLocation());
                const FRotator Look = (Eye - Bones[Head].GetLocation()).Rotation();
                Goal.X = FMath::Clamp(FMath::FindDeltaAngleDegrees(Facing.Yaw,Look.Yaw),-125.f,125.f);
                Goal.Y = FMath::Clamp(Look.Pitch - Facing.Pitch,-72.f,72.f);
            }
            const float Step = 480.f * GetWorld()->GetDeltaSeconds();
            AimAngles.X = FMath::FInterpConstantTo(AimAngles.X,Goal.X,1.f,Step);
            AimAngles.Y = FMath::FInterpConstantTo(AimAngles.Y,Goal.Y,1.f,Step);
            if (!AimAngles.IsNearlyZero())
            {
                const FVector Desired = FRotator(Facing.Pitch+AimAngles.Y,Facing.Yaw+AimAngles.X,0.f).Vector();
                const FQuat Turn = FQuat::FindBetweenNormals(Face, Desired);
                const auto Twist = [&](int32 Pivot,const TArray<int32>& Branch,const FQuat& Delta)
                {
                    const FVector Center = Bones[Pivot].GetLocation();
                    for (int32 I : Branch)
                    {
                        Bones[I].SetLocation(Center+Delta.RotateVector(Bones[I].GetLocation()-Center));
                        Bones[I].SetRotation((Delta*Bones[I].GetRotation()).GetNormalized());
                    }
                };
                const FQuat NeckTurn=FQuat::Slerp(FQuat::Identity,Turn,.45);
                Twist(Neck,NeckBranch,NeckTurn);
                Twist(Head,HeadBranch,Turn*NeckTurn.Inverse());
            }
        }
    }
    Super::FinalizeBoneTransform();
}
