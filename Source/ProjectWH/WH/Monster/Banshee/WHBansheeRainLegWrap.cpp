#include "WHBansheeRainLegWrap.h"
#include "WHBansheePullComponent.h"
#include "WHBansheeCursedRain.h"
#include "Components/SplineMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Character.h"
#include "UObject/ConstructorHelpers.h"

#include "Engine/World.h"
namespace
{
    constexpr int32 TetherSegments=6;
    constexpr int32 CoilSegments=8;
    constexpr int32 Segments=TetherSegments+CoilSegments;
    FName FindBone(const USkeletalMeshComponent* Mesh,std::initializer_list<const TCHAR*> Names)
    {
        for (const TCHAR* Name:Names) if (Mesh->GetBoneIndex(FName(Name))!=INDEX_NONE) return FName(Name);
        return NAME_None;
    }
    void SetupVisual(UStaticMeshComponent* C)
    {
        C->SetMobility(EComponentMobility::Movable);
        C->SetCollisionEnabled(ECollisionEnabled::NoCollision);C->SetGenerateOverlapEvents(false);
        C->SetCanEverAffectNavigation(false);C->SetCastShadow(false);
    }
}
AWHBansheeRainLegWrap::AWHBansheeRainLegWrap()
{
    PrimaryActorTick.bCanEverTick=true;
    // 다리 애니메이션을 계산한 뒤 따라가야 회피할 때 팔이 뒤늦게 따라오지 않는다.
    PrimaryActorTick.TickGroup=TG_PostUpdateWork;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("WrapRoot")));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Tube(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Hand(TEXT("/Game/WH/Monster/VFX/Banshee/CursedRain/SM_CursedRain_GraspHand.SM_CursedRain_GraspHand"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Mat(TEXT("/Game/WH/Monster/VFX/Banshee/CursedRain/M_CursedRain_LegWrap.M_CursedRain_LegWrap"));
    TubeMesh=Tube.Object;HandMesh=Hand.Object;WrapMaterial=Mat.Object;
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Flake(TEXT("/Engine/BasicShapes/Plane.Plane"));
    Ash=CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("ReleaseAsh"));
    Ash->SetupAttachment(GetRootComponent());SetupVisual(Ash);Ash->SetStaticMesh(Flake.Object);Ash->SetMaterial(0,Mat.Object);

}
bool AWHBansheeRainLegWrap::Initialize(AWHBansheeCursedRain* Rain,ACharacter* Character)
{
    if (!IsValid(Rain)||!IsValid(Character)||!Character->GetMesh()||!TubeMesh||!HandMesh||!WrapMaterial) return false;
    Source=Rain;Target=Character;TargetMesh=Character->GetMesh();auto* Mesh=TargetMesh.Get();
    FootBones[0]=FindBone(Mesh,{TEXT("foot_l"),TEXT("J_Bip_L_Foot"),TEXT("mixamorig:LeftFoot"),TEXT("LeftFoot"),TEXT("Ankle_L")});
    FootBones[1]=FindBone(Mesh,{TEXT("foot_r"),TEXT("J_Bip_R_Foot"),TEXT("mixamorig:RightFoot"),TEXT("RightFoot"),TEXT("Ankle_R")});
    KneeBones[0]=FindBone(Mesh,{TEXT("calf_l"),TEXT("LowerLeg_L"),TEXT("J_Bip_L_LowerLeg"),TEXT("mixamorig:LeftLeg"),TEXT("LeftLeg"),TEXT("Knee_L")});
    KneeBones[1]=FindBone(Mesh,{TEXT("calf_r"),TEXT("LowerLeg_R"),TEXT("J_Bip_R_LowerLeg"),TEXT("mixamorig:RightLeg"),TEXT("RightLeg"),TEXT("Knee_R")});
    // 본이 없는 메시를 캡슐 기준으로 억지로 감싸지 않는다.
    if (FootBones[0].IsNone()||FootBones[1].IsNone()||KneeBones[0].IsNone()||KneeBones[1].IsNone()) return false;
    WaistBone=FindBone(Mesh,{TEXT("Hips"),TEXT("pelvis"),TEXT("J_Bip_C_Hips"),TEXT("mixamorig:Hips")});
    ChestBone=FindBone(Mesh,{TEXT("Chest"),TEXT("spine_03"),TEXT("J_Bip_C_Chest"),TEXT("mixamorig:Spine2")});
    WristBones[0]=FindBone(Mesh,{TEXT("Hand_L"),TEXT("hand_l"),TEXT("J_Bip_L_Hand"),TEXT("mixamorig:LeftHand")});
    WristBones[1]=FindBone(Mesh,{TEXT("Hand_R"),TEXT("hand_r"),TEXT("J_Bip_R_Hand"),TEXT("mixamorig:RightHand")});
    ElbowBones[0]=FindBone(Mesh,{TEXT("LowerArm_L"),TEXT("lowerarm_l"),TEXT("J_Bip_L_LowerArm"),TEXT("mixamorig:LeftForeArm")});
    ElbowBones[1]=FindBone(Mesh,{TEXT("LowerArm_R"),TEXT("lowerarm_r"),TEXT("J_Bip_R_LowerArm"),TEXT("mixamorig:RightForeArm")});
    BodyLimit=FMath::Clamp(Rain->ExtraBodyGraspArms,0,4);
    AddTickPrerequisiteComponent(Mesh);
    ArmLimit=FMath::Clamp(Rain->MaxGraspArms,2,16);AddInterval=FMath::Max(.2f,Rain->GraspArmInterval);
    AshMaterial=Ash->CreateDynamicMaterialInstance(0);
    if(AshMaterial){AshMaterial->SetScalarParameterValue(TEXT("AshMode"),1.f);AshMaterial->SetScalarParameterValue(TEXT("WrapOpacity"),1.f);}
    AddArm();AddArm();return true;
}
void AWHBansheeRainLegWrap::AddArm(int32 Region)
{
    // 없는 상체 본에 억지로 붙이지 않는다. 기존 다리 연출은 그대로 유지한다.
    if(Region==1&&(WaistBone.IsNone()||ChestBone.IsNone())) return;
    if(Region>=2&&(WristBones[Region-2].IsNone()||ElbowBones[Region-2].IsNone())) return;
    const int32 Index=Hands.Num(),Ordinal=LegCount,Side=Region==0?Ordinal%2:Index%2;
    BodyRegions.Add(Region);LegOrdinals.Add(Ordinal);
    if(Region==0) ++LegCount;
    FVector Anchor=TargetMesh->GetSocketLocation(FootBones[Side]);
    const float Angle=Index*2.399963f;
    Anchor+=FVector(FMath::Cos(Angle),FMath::Sin(Angle),0.f)*(45.f+Index*5.f);
    // 생성 지점만 바닥에 붙인다. 이후에는 플레이어가 멀어져도 이 좌표를 옮기지 않는다.
    const FVector Center=Source->GetActorLocation();
    FVector Delta=Anchor-Center;Delta.Z=0.f;
    if(Delta.Size()>Source->Radius-10.f) Anchor=Center+Delta.GetSafeNormal()*(Source->Radius-10.f);
    FCollisionQueryParams Params(SCENE_QUERY_STAT(CursedRainArmGround),false);
    Params.AddIgnoredActor(Target.Get());Params.AddIgnoredActor(Source.Get());
    if(Source->GetOwner()) Params.AddIgnoredActor(Source->GetOwner());
    FHitResult Hit;
    if(GetWorld()->LineTraceSingleByObjectType(Hit,Anchor+FVector(0,0,100),Anchor-FVector(0,0,500),FCollisionObjectQueryParams(ECC_WorldStatic),Params)) Anchor=Hit.ImpactPoint;
    else Anchor.Z=Center.Z;
    Anchor.Z-=2.f;
    if (Index == 0 && Source->FirstHandPullSpeed > 0.f)
        if (const auto* Hand = UWHBansheePullComponent::FindHand(Target.Get(), Source.Get())) Anchor = Hand->Anchor;
    GroundAnchors.Add(Anchor);ArmAges.Add(0.f);
    auto* MID=UMaterialInstanceDynamic::Create(WrapMaterial,this);MID->SetScalarParameterValue(TEXT("WrapOpacity"),0.f);ArmMaterials.Add(MID);
    for(int32 I=0;I<Segments;++I)
    {
        auto* C=NewObject<USplineMeshComponent>(this);C->SetupAttachment(GetRootComponent());SetupVisual(C);
        C->SetStaticMesh(TubeMesh);C->SetForwardAxis(ESplineMeshAxis::Z,false);C->SetMaterial(0,MID);
        C->SetVisibility(false);C->RegisterComponent();Arms.Add(C);
    }
    auto* Hand=NewObject<UStaticMeshComponent>(this);Hand->SetupAttachment(GetRootComponent());SetupVisual(Hand);
    Hand->SetStaticMesh(HandMesh);Hand->SetMaterial(0,MID);Hand->SetVisibility(false);Hand->RegisterComponent();Hands.Add(Hand);
}
void AWHBansheeRainLegWrap::Tick(float Dt)
{
    Super::Tick(Dt);
    if(!Target.IsValid()||!TargetMesh.IsValid()){Destroy();return;}
    const bool RainAlive=Source.IsValid()&&Source->IsWrapLifetimeActive();
    const bool Inside=RainAlive&&Source->IsLegWrapActiveFor(Target.Get());
    // 한번 풀리기 시작한 팔은 재진입해도 되감지 않는다. 정리 후 새로운 체류 시간으로 시작한다.
    bReleasing|=!Inside;
    if(bReleasing)
    {
        ReleaseBlend=FMath::Max(0.f,ReleaseBlend-Dt/(RainAlive?.45f:.1f));
    }
    else
    {
        InsideTime+=Dt;
        const int32 Desired=FMath::Min(ArmLimit,2+FMath::FloorToInt(InsideTime/AddInterval));
        while(LegCount<Desired) AddArm();
        // 기존 다리 누적에 덧붙인다. 첫 추가 때 허리·왼팔, 다음 추가 때 허리·오른팔이다.
        const int32 DesiredBody=FMath::Min(BodyLimit,2*FMath::FloorToInt(InsideTime/AddInterval));
        const int32 Order[]={1,2,1,3};
        while(BodyAttempts<DesiredBody){const int32 Region=Order[BodyAttempts++];AddArm(Region);}
    }
    VisualAge+=Dt;
    for(int32 I=0;I<Hands.Num();++I)
    {
        ArmAges[I]+=Dt;UpdateArm(I);

    }
    if(bReleasing) EmitAsh();
    UpdateAsh(Dt);
    if(bReleasing&&ReleaseBlend<=0.f)
    {
        for(const auto& C:Arms) C->SetVisibility(false);
        for(const auto& C:Hands) C->SetVisibility(false);
        AshTailTime+=Dt;if(AshTailTime>.75f) Destroy();
    }
}
void AWHBansheeRainLegWrap::UpdateArm(int32 Index)
{
    const int32 Region=BodyRegions[Index];
    const int32 Side=Region==0?LegOrdinals[Index]%2:(Region>=2?Region-2:Index%2);
    auto* Mesh=TargetMesh.Get();
    const FName StartBone=Region==0?FootBones[Side]:(Region==1?WaistBone:WristBones[Side]);
    const FName EndBone=Region==0?KneeBones[Side]:(Region==1?ChestBone:ElbowBones[Side]);
    const FVector Foot=Mesh->GetSocketLocation(StartBone),Knee=Mesh->GetSocketLocation(EndBone);
    const float Length=FVector::Distance(Foot,Knee);
    if(Length<5.f) return;
    const FVector Up=(Knee-Foot)/Length;
    // 상체는 본의 회전도 따라간다. 회피로 몸이 누워도 허리 고리가 수직으로 남지 않는다.
    const FVector ReferenceRight=Region==0?Target->GetActorRightVector():Mesh->GetSocketQuaternion(StartBone).GetRightVector();
    FVector Right=FVector::VectorPlaneProject(ReferenceRight,Up).GetSafeNormal();
    if(Right.IsNearlyZero()) Right=FVector::VectorPlaneProject(Target->GetActorForwardVector(),Up).GetSafeNormal();
    const FVector Front=FVector::CrossProduct(Up,Right).GetSafeNormal();
    const float Grow=FMath::SmoothStep(0.f,1.f,FMath::Clamp(ArmAges[Index]/.5f,0.f,1.f));
    const float Hold=1.f; // 디졸브 중 형태를 유지한다. 몸체를 통째로 흐리게 만들지 않는다.
    const FVector Anchor=GroundAnchors[Index];
    const float Layer=Region==0?LegOrdinals[Index]/2:0.f;
    auto Coil=[&](float T)
    {
        const float Angle=(Side? -1.f:1.f)*(T*2.f*PI*.85f*Hold+Index*1.7f+.06f*FMath::Sin(VisualAge*2.f+Index));
        const float BaseRadius=Region==0?(5.5f+T*2.f+Layer*.45f)*(Length/42.f):(Region==1?15.f:4.5f);
        const float Radius=BaseRadius+(1.f-Hold)*16.f;
        const float Height=Region==0?(.06f+Layer*.07f+.42f*T):(Region==1?(.2f+.2f*T):(.15f+.5f*T));
        return Foot+Up*(Length*Height)+(Right*FMath::Cos(Angle)+Front*FMath::Sin(Angle))*Radius;
    };
    const FVector Join=Coil(0.f),CoilTangent=(Coil(.002f)-Coil(-.002f))/.004f;
    const float Span=FVector::Distance(Anchor,Join);
    // 바닥 시작점부터 늘어난 팔과 종아리를 감는 부분까지 한 곡선으로 이어준다.
    const FVector C1=Anchor+FVector(0,0,FMath::Clamp(Span*.28f,20.f,100.f));
    const FVector C2=Join-CoilTangent.GetSafeNormal()*FMath::Clamp(Span*.12f,10.f,40.f);
    auto Point=[&](float T)
    {
        FVector P;
        if(T<=1.f)
        {
            const float V=1.f-T;
            P=V*V*V*Anchor+3.f*V*V*T*C1+3.f*V*T*T*C2+T*T*T*Join;
            P+=Right*(FMath::Sin(T*PI)*FMath::Sin(T*2.f*PI+VisualAge*2.f+Index)*FMath::Min(Span*.03f,9.f));
        }
        else P=Coil(T-1.f);
        // 처음에는 바닥에서 뻗어 올라온다. 풀릴 때는 아래로 처지면서 사라진다.
        P=FMath::Lerp(Anchor,P,Grow);
        P.Z-=FMath::Sin(FMath::Clamp(T/2.f,0.f,1.f)*PI*.5f)*(1.f-Hold)*18.f;
        return P-Anchor;
    };
    auto Tangent=[&](float T){return (Point(T+.001f)-Point(T-.001f))/.002f;};
    for(int32 I=0;I<Segments;++I)
    {
        const float A=I<TetherSegments?float(I)/TetherSegments:1.f+float(I-TetherSegments)/CoilSegments;
        const float B=I<TetherSegments?float(I+1)/TetherSegments:1.f+float(I+1-TetherSegments)/CoilSegments;
        auto* C=Arms[Index*Segments+I].Get();C->SetWorldLocationAndRotation(Anchor,FRotator::ZeroRotator);
        C->SetStartScale(FVector2D(FMath::Lerp(.045f,.023f,A/2.f)),false);
        C->SetEndScale(FVector2D(FMath::Lerp(.045f,.023f,B/2.f)),false);
        C->SetStartAndEnd(Point(A),Tangent(A)*(B-A),Point(B),Tangent(B)*(B-A),true);C->SetVisibility(true);
    }
    auto* Hand=Hands[Index].Get();const FVector End=Point(2.f);const FVector Along=Tangent(2.f).GetSafeNormal();
    Hand->SetWorldLocationAndRotation(Anchor+End,FRotationMatrix::MakeFromZY(Along,-Right).Rotator());
    Hand->SetWorldScale3D(FVector(Region==0?.65f*Length/42.f:.65f));Hand->SetVisibility(true);
    ArmMaterials[Index]->SetScalarParameterValue(TEXT("WrapOpacity"),FMath::Clamp(ArmAges[Index]/.15f,0.f,1.f));
    ArmMaterials[Index]->SetScalarParameterValue(TEXT("DissolveAmount"),1.f-ReleaseBlend);
    ArmMaterials[Index]->SetVectorParameterValue(TEXT("AnchorWS"),FLinearColor(Anchor));
    ArmMaterials[Index]->SetVectorParameterValue(TEXT("GraspWS"),FLinearColor(Anchor+End));
}

void AWHBansheeRainLegWrap::EmitAsh()
{
    const float Progress=1.f-ReleaseBlend;
    for(int32 I=0;I<Arms.Num();++I)
    {
        if(CrumbledSegments.Contains(I)) continue;
        auto* C=Arms[I].Get();const int32 ArmIndex=I/Segments;
        const FVector P=C->GetComponentTransform().TransformPosition((C->GetStartPosition()+C->GetEndPosition())*.5f);
        const FVector End=Hands[ArmIndex]->GetComponentLocation(),Axis=End-GroundAnchors[ArmIndex];
        const float Along=FMath::Clamp(FVector::DotProduct(P-GroundAnchors[ArmIndex],Axis)/FMath::Max(1.f,Axis.SizeSquared()),0.f,1.f);
        // 재질과 같은 중간→양끝 순서로 파편을 만든다. 한 조각에서 반복 생성하지 않는다.
        const float BreakAt=FMath::Abs(Along-.5f)*1.55f+.12f;
        if(Progress<BreakAt) continue;
        CrumbledSegments.Add(I);
        for(int32 K=0;K<2;++K)
        {
            const FVector Origin=P+FMath::VRand()*2.f;
            const FVector Velocity=FVector(FMath::FRandRange(-24.f,24.f),FMath::FRandRange(-24.f,24.f),FMath::FRandRange(18.f,48.f));
            const FQuat Rotation=FRotator(FMath::FRandRange(0.f,360.f),FMath::FRandRange(0.f,360.f),FMath::FRandRange(0.f,360.f)).Quaternion();
            const float Size=FMath::FRandRange(.008f,.019f);
            AshOrigins.Add(Origin);AshVelocities.Add(Velocity);AshRotations.Add(Rotation);AshBirthTimes.Add(VisualAge);AshSizes.Add(Size);
            Ash->AddInstance(FTransform(Rotation,Origin,FVector(Size)),true);
        }
    }
}
void AWHBansheeRainLegWrap::UpdateAsh(float Dt)
{
    for(int32 I=0;I<AshOrigins.Num();++I)
    {
        const float Age=VisualAge-AshBirthTimes[I],Fade=FMath::Clamp(1.f-Age/.7f,0.f,1.f);
        const FVector Drift=AshVelocities[I]*Age+FVector(FMath::Sin(Age*7.f+I)*Age*5.f,Age*Age*12.f,-Age*Age*12.f);
        const FQuat Spin=FQuat(FVector::UpVector,Age*2.f)*AshRotations[I];
        Ash->UpdateInstanceTransform(I,FTransform(Spin,AshOrigins[I]+Drift,FVector(AshSizes[I]*Fade)),true,false,true);
    }
    if(AshOrigins.Num()) Ash->MarkRenderStateDirty();
}
