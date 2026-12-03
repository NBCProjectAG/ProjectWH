#include "WHRelicOrb.h"

#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Net/UnrealNetwork.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"
#include "WH/Characters/WHFloatingOrbComponent.h"
#include "WH/Core/WHPlayerState.h"
#include "WH/Interaction/WHRelicOrbInteractableComponent.h"
#include "WH/Item/Components/WHRelicComponent.h"

AWHRelicOrb::AWHRelicOrb()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	// 개인 몫: 주인한테만 보인다. 주우면 꺼서 모두에게 흡수 연출을 보낸다
	bOnlyRelevantToOwner = true;

	// 상호작용 겹침 검사(WorldDynamic)에 잡히기 위한 충돌체
	Collision = CreateDefaultSubobject<USphereComponent>(TEXT("Collision"));
	Collision->InitSphereRadius(25.f);
	Collision->SetCollisionObjectType(ECC_WorldDynamic);
	Collision->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Collision->SetCollisionResponseToAllChannels(ECR_Ignore);
	SetRootComponent(Collision);

	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(Collision);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetCastShadow(false);
	Mesh->SetRelativeScale3D(FVector(2.5f));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> OrbMesh(TEXT("/Game/WH/Item/Art/CrystalOrb/SM_WHCrystalOrb.SM_WHCrystalOrb"));
	if (OrbMesh.Succeeded())
	{
		Mesh->SetStaticMesh(OrbMesh.Object);
	}
	// 머티리얼은 생성자에서 바로 로드하지 않는다: 엔진 시작 때 로드되면 GC 대상에서 빠져
	// 에디터에서 오브 머티리얼(M_WHFloatingOrb)을 고칠 때 크래시가 난다. BeginPlay에서 넣는다
	OrbMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/WH/Item/Art/CrystalOrb/MI_WHRelicOrb.MI_WHRelicOrb")));

	Interactable = CreateDefaultSubobject<UWHRelicOrbInteractableComponent>(TEXT("Interactable"));

	static ConstructorHelpers::FObjectFinder<UNiagaraSystem> TrailFX(TEXT("/Game/Fab/AstralVFX_SoftTofu/Niagara/Trail/NS_Trail_Astral.NS_Trail_Astral"));
	AbsorbTrailFX = TrailFX.Object;
	static ConstructorHelpers::FObjectFinder<UNiagaraSystem> BurstFX(TEXT("/Game/Fab/AstralVFX_SoftTofu/Niagara/ItemPickup/NS_Get_Item_Astral.NS_Get_Item_Astral"));
	AbsorbBurstFX = BurstFX.Object;

	static ConstructorHelpers::FObjectFinder<USoundBase> FlySound(TEXT("/Game/WH/Audio/SFX/Relic/SW_WH_Relic_AbsorbFly.SW_WH_Relic_AbsorbFly"));
	AbsorbFlySound = FlySound.Object;
	static ConstructorHelpers::FObjectFinder<USoundBase> HitSound(TEXT("/Game/WH/Audio/SFX/Relic/SW_WH_Relic_AbsorbHit.SW_WH_Relic_AbsorbHit"));
	AbsorbHitSound = HitSound.Object;
	static ConstructorHelpers::FObjectFinder<USoundAttenuation> SoundAttenuation(TEXT("/Game/WH/Audio/Environment/ATT_WHChestOpen.ATT_WHChestOpen"));
	AbsorbSoundAttenuation = SoundAttenuation.Object;
}

void AWHRelicOrb::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME_CONDITION(AWHRelicOrb, RelicId, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(AWHRelicOrb, bShared, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(AWHRelicOrb, Icon, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(AWHRelicOrb, LaunchOrigin, COND_InitialOnly);
	DOREPLIFETIME(AWHRelicOrb, AbsorbTarget);
}

AWHRelicOrb* AWHRelicOrb::SpawnForLooter(TSubclassOf<AWHRelicOrb> OrbClass, APawn* Looter, const FVector& Origin,
	FName InRelicId, const TSoftObjectPtr<UTexture2D>& InIcon, int32 Index, bool bPersonal, const FWHRelicEntry* DroppedState)
{
	APlayerController* PC = Looter ? Looter->GetController<APlayerController>() : nullptr;
	UWorld* World = Looter ? Looter->GetWorld() : nullptr;
	if (!OrbClass || !PC || !World)
	{
		return nullptr;
	}

	// 상자에서 플레이어 쪽으로, 여러 개면 0, +35, -35, +70...도로 번갈아 벌린다
	FVector Dir = (Looter->GetActorLocation() - Origin).GetSafeNormal2D();
	if (Dir.IsNearlyZero())
	{
		// 직접 버릴 때: 캐릭터 앞으로
		Dir = Looter->GetActorForwardVector().GetSafeNormal2D();
	}
	const float Angle = ((Index + 1) / 2) * (Index % 2 == 1 ? 35.f : -35.f);
	Dir = Dir.RotateAngleAxis(Angle, FVector::UpVector);

	// 바닥에서 조금 떠 있게
	FVector Rest = Origin + Dir * 110.f;
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(WHRelicOrbSpawn), false, Looter);
	if (World->LineTraceSingleByChannel(Hit, Rest + FVector(0, 0, 150.f), Rest - FVector(0, 0, 400.f), ECC_Visibility, Params))
	{
		Rest = Hit.ImpactPoint + FVector(0, 0, 55.f);
	}

	const FTransform SpawnTransform(Rest);
	AWHRelicOrb* Orb = World->SpawnActorDeferred<AWHRelicOrb>(OrbClass, SpawnTransform, PC, nullptr,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Orb)
	{
		return nullptr;
	}
	Orb->RelicId = InRelicId;
	Orb->Icon = InIcon;
	Orb->LaunchOrigin = Origin + FVector(0, 0, 50.f);
	Orb->bShared = !bPersonal;
	Orb->bOnlyRelevantToOwner = bPersonal;
	if (DroppedState)
	{
		Orb->DroppedRelic = *DroppedState;
		Orb->DroppedRelic.EquippedSlotIndex = INDEX_NONE;
		Orb->bHasDroppedRelic = true;
	}
	Orb->FinishSpawning(SpawnTransform);
	return Orb;
}

void AWHRelicOrb::BeginPlay()
{
	Super::BeginPlay();

	if (GetNetMode() == NM_DedicatedServer)
	{
		SetActorTickEnabled(false);
		return;
	}
	BaseScale = Mesh->GetRelativeScale3D();
	if (UMaterialInterface* Material = OrbMaterial.LoadSynchronous())
	{
		Mesh->SetMaterial(0, Material);
	}
	// OnRep_Icon이 BeginPlay보다 먼저 만든 MID는 기본 머티리얼 기반이라 다시 만든다
	IconMaterial = nullptr;
	OnRep_Icon();
	// 흡수 중에 처음 복제된 다른 플레이어는 튀어나오기 없이 바로 흡수만 본다
	if (AbsorbTarget)
	{
		PopTime = PopDuration;
		OnRep_AbsorbTarget();
	}
}

void AWHRelicOrb::OnRep_Icon()
{
	UTexture2D* IconTexture = Icon.LoadSynchronous();
	if (!IconTexture || GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	if (!IconMaterial)
	{
		IconMaterial = Mesh->CreateAndSetMaterialInstanceDynamic(0);
	}
	if (IconMaterial)
	{
		IconMaterial->SetTextureParameterValue(IconParameterName, IconTexture);
	}
}

void AWHRelicOrb::SetFlash(float Value)
{
	if (!IconMaterial)
	{
		IconMaterial = Mesh->CreateAndSetMaterialInstanceDynamic(0);
	}
	if (IconMaterial)
	{
		IconMaterial->SetScalarParameterValue(FlashParameterName, Value);
	}
}

bool AWHRelicOrb::CanAbsorb(const APawn* Pawn) const
{
	if (!Pawn || AbsorbTarget || !Pawn->IsPlayerControlled())
	{
		return false;
	}
	return bShared || Pawn->GetController() == GetOwner();
}

void AWHRelicOrb::TryAbsorb(APawn* Pawn)
{
	if (!HasAuthority() || !CanAbsorb(Pawn))
	{
		return;
	}
	APlayerState* PS = Pawn->GetPlayerState();
	UWHRelicComponent* Relics = PS ? PS->FindComponentByClass<UWHRelicComponent>() : nullptr;
	// 버린 유물은 원래 상태(남은 발동 횟수 등)로 되돌린다
	const bool bAdded = Relics && (bHasDroppedRelic ? Relics->AddRelicWithState(DroppedRelic) : Relics->AddRelic(RelicId, 1) > 0);
	if (!bAdded)
	{
		// 보관함이 없거나 가득 차면 오브를 그대로 둔다
		UE_LOG(LogTemp, Warning, TEXT("[WHRelicOrb] Add failed; orb kept. Relic=%s"), *RelicId.ToString());
		return;
	}
	if (AWHPlayerState* WHPS = Cast<AWHPlayerState>(PS))
	{
		WHPS->RecordItemAcquired(RelicId, 1);
	}

	AbsorbTarget = Pawn;
	Collision->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	bOnlyRelevantToOwner = false;
	ForceNetUpdate();
	// 다른 플레이어에게 복제돼 연출을 끝낼 시간만큼 남겨 둔다
	SetLifeSpan(AbsorbWindup + AbsorbDuration + 1.5f);

	// 리슨/스탠드얼론 호스트는 OnRep이 안 불린다
	if (GetNetMode() != NM_DedicatedServer)
	{
		OnRep_AbsorbTarget();
	}
}

void AWHRelicOrb::OnRep_AbsorbTarget()
{
	if (!AbsorbTarget || AbsorbTime >= 0.f)
	{
		return;
	}
	Collision->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	AbsorbTime = 0.f;
	AbsorbStart = Mesh->GetComponentLocation();
	if (AbsorbFlySound)
	{
		UGameplayStatics::SpawnSoundAttached(AbsorbFlySound, Mesh, NAME_None, FVector::ZeroVector, EAttachLocation::KeepRelativeOffset,
			true, 1.f, 1.f, 0.f, AbsorbSoundAttenuation);
	}
}

void AWHRelicOrb::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (bAbsorbFinished)
	{
		return;
	}
	if (AbsorbTime >= 0.f)
	{
		TickAbsorb(DeltaSeconds);
		return;
	}

	// 상자에서 튀어나와 자리에 내려앉은 뒤 둥둥 떠 있는다
	PopTime += DeltaSeconds;
	const FVector Rest = GetActorLocation();
	// 내려앉은 순간 0에서 시작해야 튀지 않는다
	const float Bob = FMath::Sin(FMath::Max(PopTime - PopDuration, 0.f) * UE_TWO_PI / BobPeriod) * BobHeight;
	if (PopTime < PopDuration)
	{
		const float T = PopTime / PopDuration;
		const float Ease = 1.f - FMath::Square(1.f - T);
		const FVector Location = FMath::Lerp(FVector(LaunchOrigin), Rest, Ease) + FVector(0, 0, FMath::Sin(T * UE_PI) * PopHeight);
		Mesh->SetWorldLocation(Location);
		Mesh->SetRelativeScale3D(BaseScale * FMath::Lerp(0.3f, 1.f, Ease));
	}
	else
	{
		Mesh->SetWorldLocation(Rest + FVector(0, 0, Bob));
		Mesh->SetRelativeScale3D(BaseScale);
	}
}

void AWHRelicOrb::TickAbsorb(float DeltaSeconds)
{
	AbsorbTime += DeltaSeconds;
	const FVector Lifted = AbsorbStart + FVector(0, 0, 30.f);

	// 1) 떠오르며 부풀고 하얗게 달아오른다 (곧 날아간다는 예고)
	if (AbsorbTime < AbsorbWindup)
	{
		const float T = AbsorbTime / AbsorbWindup;
		const float Ease = 1.f - FMath::Square(1.f - T);
		Mesh->SetWorldLocation(FMath::Lerp(AbsorbStart, Lifted, Ease));
		Mesh->SetRelativeScale3D(BaseScale * FMath::Lerp(1.f, 1.2f, Ease));
		SetFlash(1.5f * Ease);
		return;
	}

	// 2) 꼬리를 남기며 캐릭터 오브로 빨려 들어가고 점점 작아진다
	if (!TrailComponent && AbsorbTrailFX)
	{
		TrailComponent = UNiagaraFunctionLibrary::SpawnSystemAttached(AbsorbTrailFX, Mesh, NAME_None, FVector::ZeroVector,
			FRotator::ZeroRotator, EAttachLocation::KeepRelativeOffset, false);
		if (TrailComponent)
		{
			// 오브가 작아져도 꼬리 굵기는 그대로
			TrailComponent->SetUsingAbsoluteScale(true);
		}
	}
	UWHFloatingOrbComponent* HeroOrb = AbsorbTarget ? AbsorbTarget->FindComponentByClass<UWHFloatingOrbComponent>() : nullptr;
	const FVector Target = HeroOrb ? HeroOrb->GetComponentLocation()
		: AbsorbTarget ? AbsorbTarget->GetActorLocation() + FVector(0, 0, 50.f) : Lifted;
	const float T = FMath::Clamp((AbsorbTime - AbsorbWindup) / AbsorbDuration, 0.f, 1.f);
	const float Ease = T * T * T;
	Mesh->SetWorldLocation(FMath::Lerp(Lifted, Target, Ease) + FVector(0, 0, FMath::Sin(T * UE_PI) * 30.f));
	Mesh->SetRelativeScale3D(BaseScale * FMath::Lerp(1.2f, 0.15f, Ease));
	SetFlash(FMath::Lerp(1.5f, 3.f, T));
	if (T < 1.f)
	{
		return;
	}

	// 3) 도착: 오브를 숨기고 캐릭터 오브에서 획득 이펙트를 터뜨린다
	bAbsorbFinished = true;
	Mesh->SetVisibility(false);
	if (TrailComponent)
	{
		TrailComponent->Deactivate();
	}
	if (HeroOrb)
	{
		if (UNiagaraComponent* Burst = AbsorbBurstFX ? UNiagaraFunctionLibrary::SpawnSystemAttached(AbsorbBurstFX, HeroOrb, NAME_None,
			FVector::ZeroVector, FRotator::ZeroRotator, EAttachLocation::KeepRelativeOffset, true) : nullptr)
		{
			// 캐릭터 오브 크기·반짝임에 끌려가지 않게 크기는 따로 정한다
			Burst->SetUsingAbsoluteScale(true);
			Burst->SetWorldScale3D(FVector(0.25f));
		}
		HeroOrb->PlayAbsorbPulse();
		if (AbsorbHitSound)
		{
			UGameplayStatics::SpawnSoundAttached(AbsorbHitSound, HeroOrb, NAME_None, FVector::ZeroVector, EAttachLocation::KeepRelativeOffset,
				false, 1.f, 1.f, 0.f, AbsorbSoundAttenuation);
		}
	}
	else if (AbsorbBurstFX)
	{
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, AbsorbBurstFX, Target);
	}
	if (!HeroOrb && AbsorbHitSound)
	{
		UGameplayStatics::PlaySoundAtLocation(this, AbsorbHitSound, Target, 1.f, 1.f, 0.f, AbsorbSoundAttenuation);
	}
}
