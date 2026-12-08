#include "WHSpitterAnimationComponent.h"
#include "WH/Monster/Audio/WHMonsterAudioComponent.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Character.h"
#include "Components/CapsuleComponent.h"
#include "AIController.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "Engine/World.h"
#include "WH/Monster/WHMonsterCharacterBase.h"
#if WITH_EDITOR
#include "Animation/BlendSpace.h"
#include "Engine/Blueprint.h"
#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphNode.h"
#include "EdGraph/EdGraphPin.h"
#include "UObject/UnrealType.h"
#include "Serialization/ArchiveReplaceObjectRef.h"
#endif

UWHSpitterAnimationComponent::UWHSpitterAnimationComponent()
{
    PrimaryComponentTick.bCanEverTick = true;
    SetIsReplicatedByDefault(true);
}

void UWHSpitterAnimationComponent::BeginPlay()
{
    Super::BeginPlay();
    BindMeshes();
}

void UWHSpitterAnimationComponent::BindMeshes()
{
    const ACharacter* Character = Cast<ACharacter>(GetOwner());
    if (!Character) return;
    Body = Character->GetMesh();
    if (!Body.IsValid()) return;
    for (USkeletalMeshComponent* Mesh : TInlineComponentArray<USkeletalMeshComponent*>(GetOwner()))
    {
        if (Mesh->ComponentHasTag(FaceComponentTag))
        {
            Face = Mesh;
            Mesh->AddTickPrerequisiteComponent(Body.Get());
        }
        if (Mesh->ComponentHasTag(ClothingComponentTag)) Mesh->SetLeaderPoseComponent(Body.Get());
    }
    UAnimInstance* Anim = Body->GetAnimInstance();
    if (BoundAnim.Get() != Anim)
    {
        if (BoundAnim.IsValid())
        {
            BoundAnim->OnMontageStarted.RemoveDynamic(this, &ThisClass::OnBodyMontageStarted);
            BoundAnim->OnMontageBlendingOut.RemoveDynamic(this, &ThisClass::OnBodyMontageBlendingOut);
        }
        BoundAnim = Anim;
        if (Anim)
        {
            Anim->OnMontageStarted.AddUniqueDynamic(this, &ThisClass::OnBodyMontageStarted);
            Anim->OnMontageBlendingOut.AddUniqueDynamic(this, &ThisClass::OnBodyMontageBlendingOut);
        }
    }
}

bool UWHSpitterAnimationComponent::PlaySpitAnimation()
{
    const auto* Monster = Cast<AWHMonsterCharacterBase>(GetOwner());
    if (!GetOwner() || !GetOwner()->HasAuthority() || (Monster && Monster->IsDead())) return false;
    BindMeshes();
    if (!BoundAnim.IsValid() || !SpitMontage || BoundAnim->Montage_IsPlaying(SpitMontage)) return false;
    Multicast_PlaySpit();
    return true;
}

void UWHSpitterAnimationComponent::Multicast_PlaySpit_Implementation()
{
    BindMeshes();
    if (BoundAnim.IsValid() && SpitMontage) BoundAnim->Montage_Play(SpitMontage);
}

void UWHSpitterAnimationComponent::OnBodyMontageStarted(UAnimMontage* Montage)
{
    if (Montage != SpitMontage || !Face.IsValid() || !BoundAnim.IsValid()) return;
    if (ActiveAcidCast.IsValid()) ActiveAcidCast->FinishEmission();
    ActiveAcidCast.Reset();
    NextAcidEmission = AcidStartTime;
    bAcidCancelled = false;
    if (UAnimInstance* Anim = Face->GetAnimInstance(); Anim && FaceSpitMontage)
    {
        Anim->Montage_Play(FaceSpitMontage, BoundAnim->Montage_GetPlayRate(Montage));
        Anim->Montage_SetPosition(FaceSpitMontage, BoundAnim->Montage_GetPosition(Montage));
    }
}

void UWHSpitterAnimationComponent::OnBodyMontageBlendingOut(UAnimMontage* Montage, bool bInterrupted)
{
    if (Montage != SpitMontage) return;
    bAcidCancelled = true;
    if (ActiveAcidCast.IsValid()) ActiveAcidCast->FinishEmission();
    if (UAnimInstance* Anim = Face.IsValid() ? Face->GetAnimInstance() : nullptr; Anim && FaceSpitMontage && bInterrupted)
        Anim->Montage_Stop(Montage->BlendOut.GetBlendTime(), FaceSpitMontage);
}

void UWHSpitterAnimationComponent::TickComponent(float DeltaTime, ELevelTick TickType,
    FActorComponentTickFunction* TickFunction)
{
    Super::TickComponent(DeltaTime, TickType, TickFunction);
    if (!Body.IsValid() || BoundAnim.Get() != Body->GetAnimInstance()) BindMeshes();
    UpdateAcid();
    if (!BoundAnim.IsValid() || !Face.IsValid() || !SpitMontage || !FaceSpitMontage) return;
    UAnimInstance* FaceAnim = Face->GetAnimInstance();
    if (FaceAnim && BoundAnim->Montage_IsPlaying(SpitMontage))
    {
        if (!FaceAnim->Montage_IsPlaying(FaceSpitMontage)) FaceAnim->Montage_Play(FaceSpitMontage);
        FaceAnim->Montage_SetPlayRate(FaceSpitMontage, BoundAnim->Montage_GetPlayRate(SpitMontage));
        const float Time = BoundAnim->Montage_GetPosition(SpitMontage);
        if (FMath::Abs(Time - FaceAnim->Montage_GetPosition(FaceSpitMontage)) > .04f)
            FaceAnim->Montage_SetPosition(FaceSpitMontage, Time);
    }
}

void UWHSpitterAnimationComponent::EndPlay(const EEndPlayReason::Type Reason)
{
    if (ActiveAcidCast.IsValid()) ActiveAcidCast->FinishEmission();
    if (BoundAnim.IsValid())
    {
        BoundAnim->OnMontageStarted.RemoveDynamic(this, &ThisClass::OnBodyMontageStarted);
        BoundAnim->OnMontageBlendingOut.RemoveDynamic(this, &ThisClass::OnBodyMontageBlendingOut);
    }
    Super::EndPlay(Reason);
}

void UWHSpitterAnimationComponent::UpdateAcid()
{
    if (!GetOwner()->HasAuthority() || !bEnableAcid || bAcidCancelled || !BoundAnim.IsValid() || !Face.IsValid()) return;
    const auto* Monster = Cast<AWHMonsterCharacterBase>(GetOwner());
    if ((Monster && Monster->IsDead()) || !BoundAnim->Montage_IsPlaying(SpitMontage))
    {
        bAcidCancelled = true;
        if (ActiveAcidCast.IsValid()) ActiveAcidCast->FinishEmission();
        return;
    }
    const float Phase = BoundAnim->Montage_GetPosition(SpitMontage);
    if (Phase > AcidEndTime)
    {
        bAcidCancelled = true;
        if (ActiveAcidCast.IsValid()) ActiveAcidCast->FinishEmission();
        return;
    }
    if (Phase < NextAcidEmission) return;
    FVector Mouth = (Face->GetSocketLocation(TEXT("FACIAL_C_LipUpper")) + Face->GetSocketLocation(TEXT("FACIAL_C_LipLower"))) * .5f;
    Mouth += GetOwner()->GetActorForwardVector() * 4.f;
    const APawn* Pawn = Cast<APawn>(GetOwner());
    const auto* AI = Pawn ? Cast<AAIController>(Pawn->GetController()) : nullptr;
    const AActor* Target = AI && AI->GetBlackboardComponent() ? Cast<AActor>(AI->GetBlackboardComponent()->GetValueAsObject(TEXT("TargetActor"))) : nullptr;
    if (!IsValid(Target))
    {
        bAcidCancelled = true;
        if (ActiveAcidCast.IsValid()) ActiveAcidCast->FinishEmission();
        return;
    }
    // Re-aim each emission using the ability's rate-limited body facing.
    // Never steer packets which are already in flight.
    const FVector TargetLocation = Target->GetActorLocation();
    const float Distance = FMath::Clamp(FVector::Dist2D(TargetLocation, Mouth), 50.f, Acid.MaxRange);
    FVector Aim = Mouth + GetOwner()->GetActorForwardVector().GetSafeNormal2D() * Distance;
    Aim.Z = TargetLocation.Z;
    if (!ActiveAcidCast.IsValid())
    {
        FActorSpawnParameters Params;Params.Owner=GetOwner();Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        ActiveAcidCast=GetWorld()->SpawnActor<AWHSpitterAcidCast>(AWHSpitterAcidCast::StaticClass(),Mouth,FRotator::ZeroRotator,Params);
        if (!ActiveAcidCast.IsValid()) return;
        ActiveAcidCast->Initialize(Acid,Aim);
        UWHMonsterAudioComponent::Emit(GetOwner(), TEXT("AcidVomit"), Mouth);
    }
    ActiveAcidCast->AddPacket(Mouth, Aim);
    NextAcidEmission=Phase+FMath::Clamp(Acid.EmissionInterval,.05f,.3f);
}

bool UWHSpitterAnimationComponent::RemapImportedAssets(const TArray<UObject*>& Assets,
    const TArray<UObject*>& From, const TArray<UObject*>& To)
{
#if WITH_EDITOR
    if (From.Num() != To.Num()) return false;
    TMap<UObject*, UObject*> Replacements;
    for (int32 I = 0; I < From.Num(); ++I)
    {
        if (!From[I] || !To[I]) return false;
        Replacements.Add(From[I], To[I]);
    }
    // Never rewrite source packages or engine/plugin objects.
    for (UObject* Asset : Assets)
    {
        if (!Asset || !Asset->GetPathName().StartsWith(TEXT("/Game/WH/Monster/"))) return false;
    }
    for (UObject* Asset : Assets)
    {
        Asset->Modify();
        FArchiveReplaceObjectRef<UObject> Replace(Asset, Replacements);
        if (UBlendSpace* BlendSpace = Cast<UBlendSpace>(Asset))
        {
            BlendSpace->ValidateSampleData();
            BlendSpace->ResampleData();
        }
        Asset->MarkPackageDirty();
    }
    return true;
#else
    return false;
#endif
}

bool UWHSpitterAnimationComponent::ConfigureFacePoseGraph(UObject* FaceBlueprint)
{
#if WITH_EDITOR
    UBlueprint* BP = Cast<UBlueprint>(FaceBlueprint);
    if (!BP || !BP->GetPathName().StartsWith(TEXT("/Game/WH/Monster/BP/Anima/ZombieSpitter/"))) return false;
    UEdGraph* Graph = nullptr;
    for (UEdGraph* Candidate : BP->FunctionGraphs)
        if (Candidate && Candidate->GetFName() == TEXT("AnimGraph")) Graph = Candidate;
    if (!Graph) return false;
    UEdGraphNode* Root = nullptr;
    for (UEdGraphNode* Node : Graph->Nodes)
    {
        if (Node->GetClass()->GetFName() == TEXT("AnimGraphNode_Root")) Root = Node;
        if (Node->NodeComment == TEXT("Spitter: facial bones over body pose")) return true;
    }
    if (!Root) return false;
    UEdGraphPin* Result = Root->FindPin(TEXT("Result"));
    if (!Result || Result->LinkedTo.Num() != 1) return false;
    UEdGraphPin* FacePose = Result->LinkedTo[0];
    UClass* CopyClass = LoadClass<UEdGraphNode>(nullptr, TEXT("/Script/AnimGraph.AnimGraphNode_CopyPoseFromMesh"));
    UClass* BlendClass = LoadClass<UEdGraphNode>(nullptr, TEXT("/Script/AnimGraph.AnimGraphNode_LayeredBoneBlend"));
    if (!CopyClass || !BlendClass) return false;
    BP->Modify(); Graph->Modify();
    auto Add = [Graph](UClass* Class, const TCHAR* Config) -> UEdGraphNode*
    {
        UEdGraphNode* Node = NewObject<UEdGraphNode>(Graph, Class, NAME_None, RF_Transactional);
        FStructProperty* Property = FindFProperty<FStructProperty>(Class, TEXT("Node"));
        if (!Property || !Property->ImportText_Direct(Config, Property->ContainerPtrToValuePtr<void>(Node), Node, PPF_None)) return nullptr;
        Graph->AddNode(Node, false, false); Node->CreateNewGuid(); Node->PostPlacedNewNode(); Node->AllocateDefaultPins();
        return Node;
    };
    UEdGraphNode* Copy = Add(CopyClass, TEXT("(bUseAttachedParent=True,bCopyCurves=False,bUseMeshPose=False)"));
    UEdGraphNode* Blend = Add(BlendClass, TEXT("(BlendPoses=(()),BlendWeights=(1.0),LayerSetup=((BranchFilters=((BoneName=FACIAL_C_FacialRoot,BlendDepth=0)))))"));
    if (!Copy || !Blend) return false;
    UEdGraphPin* CopyOut = Copy->FindPin(TEXT("Pose"));
    UEdGraphPin* Base = Blend->FindPin(TEXT("BasePose"));
    UEdGraphPin* Layer = Blend->FindPin(TEXT("BlendPoses_0"));
    UEdGraphPin* Out = Blend->FindPin(TEXT("Pose"));
    if (!CopyOut || !Base || !Layer || !Out) return false;
    Result->BreakAllPinLinks(); CopyOut->MakeLinkTo(Base); FacePose->MakeLinkTo(Layer); Out->MakeLinkTo(Result);
    if (UEdGraphPin* Weight = Blend->FindPin(TEXT("BlendWeights_0"))) Weight->DefaultValue = TEXT("1.0");
    Copy->NodePosX = Root->NodePosX - 600; Copy->NodePosY = Root->NodePosY - 200;
    Blend->NodePosX = Root->NodePosX - 300; Blend->NodePosY = Root->NodePosY;
    Blend->NodeComment = TEXT("Spitter: facial bones over body pose");
    Graph->NotifyGraphChanged(); BP->MarkPackageDirty();
    return true;
#else
    return false;
#endif
}
