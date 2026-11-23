#include "WHLichWalkAnimInstance.h"
#include "WHLichPhaseOneWalk.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Animation/AnimInstanceProxy.h"
#include "Animation/AnimationPoseData.h"
#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
struct FFootPlant
{
    FVector Anchor = FVector::ZeroVector;
    FVector Previous = FVector::ZeroVector;
    FVector ReleaseOffset = FVector::ZeroVector;
    bool bHasPrevious = false;
    bool bPlanted = false;
};

FTransform ComponentBone(const FCompactPose& Pose, FCompactPoseBoneIndex Index)
{
    FTransform Bone = Pose[Index];
    for (auto Parent = Pose.GetParentBoneIndex(Index); Parent.IsValid(); Parent = Pose.GetParentBoneIndex(Parent))
        Bone *= Pose[Parent];
    return Bone;
}

void LockFoot(FCompactPose& Pose, FCompactPoseBoneIndex Foot, FFootPlant& Plant,
              const FTransform& MeshWorld, float Phase, float Strength)
{
    if (!Foot.IsValid()) return;
    const auto Calf = Pose.GetParentBoneIndex(Foot);
    const auto Thigh = Pose.GetParentBoneIndex(Calf);
    const FTransform Parent = ComponentBone(Pose, Pose.GetParentBoneIndex(Thigh));
    FTransform Upper = Pose[Thigh] * Parent;
    FTransform Lower = Pose[Calf] * Upper;
    FTransform End = Pose[Foot] * Lower;
    const FVector Raw = MeshWorld.TransformPosition(End.GetTranslation());
    const bool bSupport = Phase < .5f && Strength > .001f;
    FVector Target = Raw;
    if (bSupport)
    {
        if (!Plant.bPlanted) Plant.Anchor = Plant.bHasPrevious ? Plant.Previous : Raw;
        Target = FMath::Lerp(Raw, Plant.Anchor, Strength);
    }
    else if (Strength > 0.f)
    {
        if (Plant.bPlanted) Plant.ReleaseOffset = Plant.Previous - Raw;
        Target += Plant.ReleaseOffset * (1.f - FMath::SmoothStep(.5f, .79f, Phase)) * Strength;
    }
    Plant.bPlanted = bSupport;
    Target.Z = Raw.Z;
    const FVector Goal = MeshWorld.InverseTransformPosition(Target);
    const FVector H = Upper.GetLocation(), K = Lower.GetLocation(), F = End.GetLocation();
    const double A = (K-H).Size(), B = (F-K).Size();
    const FVector Axis = (Goal-H).GetSafeNormal();
    const double D = FMath::Clamp((Goal-H).Size(), FMath::Abs(A-B)+.001, A+B-.001);
    if (A < .01 || B < .01 || Axis.IsNearlyZero()) return;
    const double Along = (A*A + D*D - B*B)/(2.*D);
    const FVector Bend = FVector::VectorPlaneProject(K-H, Axis).GetSafeNormal();
    const FVector NewK = H + Axis*Along + Bend*FMath::Sqrt(FMath::Max(0., A*A-Along*Along));
    const FVector NewF = H + Axis*D;
    Upper.SetRotation(FQuat::FindBetweenNormals((K-H).GetSafeNormal(), (NewK-H).GetSafeNormal()) * Upper.GetRotation());
    Lower.SetRotation(FQuat::FindBetweenNormals((F-K).GetSafeNormal(), (NewF-NewK).GetSafeNormal()) * Lower.GetRotation());
    Lower.SetLocation(NewK);
    End.SetLocation(NewF);
    Pose[Thigh] = Upper.GetRelativeTransform(Parent);
    Pose[Calf] = Lower.GetRelativeTransform(Upper);
    Pose[Foot] = End.GetRelativeTransform(Lower);
    Plant.Previous = MeshWorld.TransformPosition(NewF);
    Plant.bHasPrevious = true;
}
}

struct FWHLichWalkProxy final : FAnimInstanceProxy
{
    explicit FWHLichWalkProxy(UAnimInstance* Instance) : FAnimInstanceProxy(Instance) {}
    FTransform MeshWorld = FTransform::Identity;
    float Phase = .25f;
    float Carry = 0.f;
    float IdleTime = 0.f;
    float Weights[4] = {};
    float Movement = 0.f;
    bool bReady = false;
    FFootPlant Feet[2];
    UAnimSequence* Idle = nullptr;
    UAnimSequence* Walks[4] = {};

    virtual void PreUpdate(UAnimInstance* Instance, float Dt) override
    {
        FAnimInstanceProxy::PreUpdate(Instance, Dt);
        const auto* Anim = CastChecked<UWHLichWalkAnimInstance>(Instance);
        Idle = Anim->Idle;
        const AActor* Owner = Instance->GetSkelMeshComponent()->GetOwner();
        const auto* Walk = Owner ? Owner->FindComponentByClass<UWHLichPhaseOneWalk>() : nullptr;
        Carry = Walk ? Walk->GetCarryWeight() : 0.f;
        for (int32 I=0; I<4; ++I) Walks[I] = Anim->Walks[I];
        const FTransform Current = Instance->GetSkelMeshComponent()->GetComponentTransform();
        FVector Delta = Current.InverseTransformVector(Current.GetLocation() - MeshWorld.GetLocation());
        Delta.Z = 0.;
        if (const auto* Character=Cast<ACharacter>(Owner); Character && Character->GetCharacterMovement()->IsFlying())
            Delta=FVector::ZeroVector;
        if (!bReady || Delta.SizeSquared() > 150.*150.)
        {
            Delta = FVector::ZeroVector;
            Feet[0] = Feet[1] = {};
            bReady = true;
        }
        MeshWorld = Current;
        // This mesh faces component +Y and its anatomical left is +X.
        const float Dir[4] = {float(FMath::Max(0.,Delta.Y)),float(FMath::Max(0.,-Delta.Y)),
                              float(FMath::Max(0.,Delta.X)),float(FMath::Max(0.,-Delta.X))};
        const float Total = Dir[0]+Dir[1]+Dir[2]+Dir[3];
        const float Blend = 1.f - FMath::Exp(-Dt*16.f);
        const bool bMoving = Total > KINDA_SMALL_NUMBER;
        const float Strides[4] = {76.f,64.f,44.f,44.f};
        if (bMoving)
        {
            float Stride = 0.f;
            for (int I=0; I<4; ++I)
            {
                const float Fraction = Dir[I]/Total;
                Stride += Fraction * Strides[I];
                Weights[I] = FMath::Lerp(Weights[I], Fraction, Movement < .01f ? 1.f : Blend);
            }
            Phase = FMath::Frac(Phase + float(Delta.Size())/Stride);
        }
        Movement = FMath::Lerp(Movement,bMoving ? 1.f : 0.f,Blend);
        if (!bMoving && Movement < .001f) { Movement=0.f; Phase=.25f; }
        IdleTime += Dt;
    }

    virtual bool Evaluate(FPoseContext& Output) override
    {
        if (!Idle) { Output.ResetToRefPose(); return true; }
        FAnimationPoseData Base(Output);
        Idle->GetAnimationPose(Base,FAnimExtractContext(double(FMath::Fmod(IdleTime,Idle->GetPlayLength()))));
        const FBoneContainer& Bones=Output.Pose.GetBoneContainer();
        if (Carry > 0.f && Walks[1])
        {
            FPoseContext CarryPose(Output);
            FAnimationPoseData Data(CarryPose);
            Walks[1]->GetAnimationPose(Data,FAnimExtractContext(double(.25f * Walks[1]->GetPlayLength())));
            static const FName Arms[] = {TEXT("clavicle_l"),TEXT("upperarm_l"),TEXT("lowerarm_l"),TEXT("hand_l"),
                                          TEXT("clavicle_r"),TEXT("upperarm_r"),TEXT("lowerarm_r"),TEXT("hand_r")};
            // Let the keyed walk take over the arms as the distance blend rises.
            const float Overlay = Carry;
            for (const FName Name : Arms)
            {
                const int32 Index = Bones.GetPoseBoneIndexForBoneName(Name);
                if (Index == INDEX_NONE) continue;
                const auto Bone = Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(Index));
                if (Bone.IsValid()) Output.Pose[Bone].BlendWith(CarryPose.Pose[Bone],Overlay);
            }
        }
        float Sum = 1.f - Movement;
        for (int32 I=0; I<4; ++I)
        {
            const float Weight = Movement * Weights[I];
            if (!Walks[I] || Weight < .0001f) continue;
            FPoseContext Sample(Output);
            FAnimationPoseData Data(Sample);
            Walks[I]->GetAnimationPose(Data,FAnimExtractContext(double(Phase * Walks[I]->GetPlayLength())));
            Sum += Weight;
            for (auto Bone : Output.Pose.ForEachBoneIndex())
                Output.Pose[Bone].BlendWith(Sample.Pose[Bone],Weight/Sum);
        }
        static const FName FootNames[]={TEXT("foot_l"),TEXT("foot_r")};
        for (int32 I=0; I<2; ++I)
        {
            const int32 MeshIndex=Bones.GetPoseBoneIndexForBoneName(FootNames[I]);
            if (MeshIndex!=INDEX_NONE)
                LockFoot(Output.Pose,Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(MeshIndex)),Feet[I],
                         MeshWorld,FMath::Frac(Phase+.5f*I),FMath::Clamp(Movement*2.f,0.f,1.f));
        }
        return true;
    }
};

UWHLichWalkAnimInstance::UWHLichWalkAnimInstance()
{
    const FString Folder=TEXT("/Game/WH/Monster/BP/Anima/Lich/Manny/A_Lich_Cane");
    ConstructorHelpers::FObjectFinder<UAnimSequence> IdleAsset(*(Folder+TEXT("Idle")));
    Idle=IdleAsset.Object;
    for (const TCHAR* Suffix : {TEXT("Walk"), TEXT("Walk_B"), TEXT("Walk_LL"), TEXT("Walk_RR")})
    {
        ConstructorHelpers::FObjectFinder<UAnimSequence> Asset(*(Folder+Suffix));
        Walks.Add(Asset.Object);
    }
}

float UWHLichWalkAnimInstance::GetStridePhase() const { return GetProxyOnGameThread<FWHLichWalkProxy>().Phase; }
FAnimInstanceProxy* UWHLichWalkAnimInstance::CreateAnimInstanceProxy() { return new FWHLichWalkProxy(this); }
void UWHLichWalkAnimInstance::DestroyAnimInstanceProxy(FAnimInstanceProxy* Proxy) { delete static_cast<FWHLichWalkProxy*>(Proxy); }
