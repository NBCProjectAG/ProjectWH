#include "WHFloatingOrbComponent.h"
#include "Components/PointLightComponent.h"
#include "Materials/MaterialInterface.h"

UWHFloatingOrbComponent::UWHFloatingOrbComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	// 캐릭터가 이동을 마친 뒤 쫓아야 한 프레임 밀리지 않는다
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
	// 붙어 있어도 캐릭터에 끌려가지 않고 직접 월드 위치를 정한다
	SetUsingAbsoluteLocation(true);
	SetUsingAbsoluteRotation(true);
	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetGenerateOverlapEvents(false);
	SetCanEverAffectNavigation(false);
}

void UWHFloatingOrbComponent::OnRegister()
{
	Super::OnRegister();

	// 원소 머티리얼로 바뀌기 전, BP에 넣은 머티리얼을 기억해 둔다
	if (!DefaultMaterial)
	{
		DefaultMaterial = GetMaterial(0);
	}
}

void UWHFloatingOrbComponent::BeginPlay()
{
	Super::BeginPlay();

	if (GetNetMode() == NM_DedicatedServer)
	{
		SetComponentTickEnabled(false);
		return;
	}
	IdleTime = FMath::FRandRange(0.f, BobPeriod);
	SmoothYaw = GetOwner()->GetActorRotation().Yaw;
	SetWorldLocation(GetOwner()->GetActorLocation() + GetRelativeOffset());

	OrbLight = NewObject<UPointLightComponent>(GetOwner(), TEXT("OrbLight"));
	OrbLight->SetupAttachment(this);
	OrbLight->SetIntensityUnits(ELightUnits::Candelas);
	OrbLight->SetIntensity(LightIntensity);
	OrbLight->SetAttenuationRadius(LightRadius);
	OrbLight->SetCastShadows(false);
	OrbLight->RegisterComponent();
	UpdateLightColor();
}

void UWHFloatingOrbComponent::SetOrbMaterial(UMaterialInterface* NewMaterial)
{
	SetMaterial(0, NewMaterial ? NewMaterial : DefaultMaterial.Get());
	UpdateLightColor();
}

void UWHFloatingOrbComponent::PlayAbsorbPulse()
{
	if (PulseTime < 0.f)
	{
		PulseBaseScale = GetRelativeScale3D();
	}
	PulseTime = 0.f;
}

void UWHFloatingOrbComponent::UpdateLightColor()
{
	UMaterialInterface* Material = GetMaterial(0);
	FLinearColor Color = FLinearColor::White;
	if (OrbLight && Material && Material->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("Color")), Color))
	{
		OrbLight->SetLightColor(Color, false);
	}
}

FVector UWHFloatingOrbComponent::GetRelativeOffset() const
{
	const float Phase = IdleTime * UE_TWO_PI / BobPeriod;
	// 위아래 + 그보다 느린 8자 흐름이라 같은 궤적을 반복하는 티가 덜 난다
	const FVector Idle(FMath::Sin(Phase * 0.37f) * DriftRadius, FMath::Sin(Phase * 0.74f) * DriftRadius * 0.6f, FMath::Sin(Phase) * BobHeight);
	const FVector Trail = (-SmoothVelocity * TrailTime).GetClampedToMaxSize(MaxLag);
	return FRotator(0.f, SmoothYaw, 0.f).RotateVector(Offset + Idle) + Trail;
}

void UWHFloatingOrbComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	const AActor* Owner = GetOwner();
	IdleTime += DeltaTime;
	// 캐릭터가 확 돌아도 오브 자리는 천천히 돌아온다
	const float YawDelta = FMath::FindDeltaAngleDegrees(SmoothYaw, Owner->GetActorRotation().Yaw);
	SmoothYaw = FRotator::NormalizeAxis(SmoothYaw + YawDelta * (1.f - FMath::Exp(-YawFollowSpeed * DeltaTime)));
	// 처짐은 속도 자체를 부드럽게 만든 값으로 정해서, 갑자기 꺾거나 멈춰도 튀지 않는다
	SmoothVelocity = FMath::Lerp(SmoothVelocity, Owner->GetVelocity(), 1.f - FMath::Exp(-TrailSmoothing * DeltaTime));

	SetWorldLocation(Owner->GetActorLocation() + GetRelativeOffset());

	// 흡수 반짝임: 빠르게 부풀었다가 천천히 돌아온다
	if (PulseTime >= 0.f)
	{
		constexpr float PulseDuration = 0.45f;
		PulseTime += DeltaTime;
		const float T = FMath::Clamp(PulseTime / PulseDuration, 0.f, 1.f);
		const float Amount = FMath::Sin(FMath::Sqrt(T) * UE_PI);
		SetRelativeScale3D(PulseBaseScale * (1.f + 0.4f * Amount));
		if (OrbLight)
		{
			// 잠깐이라 평소(얼굴이 안 날아가는 세기)보다 훨씬 밝게 번쩍여도 된다
			OrbLight->SetIntensity(LightIntensity * (1.f + 20.f * Amount));
		}
		if (T >= 1.f)
		{
			PulseTime = -1.f;
		}
	}
}
