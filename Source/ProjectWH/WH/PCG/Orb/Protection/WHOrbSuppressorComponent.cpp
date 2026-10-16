#include "WHOrbSuppressorComponent.h"

#include "WHProtectionOrb.h"
#include "Engine/World.h"
#include "EngineUtils.h"

UWHOrbSuppressorComponent::UWHOrbSuppressorComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	bAutoActivate = true;
}

void UWHOrbSuppressorComponent::BeginPlay()
{
	Super::BeginPlay();
	if (GetOwner() && GetOwner()->HasAuthority())
	{
		AddTickPrerequisiteActor(GetOwner());
		SetComponentTickInterval(FMath::Max(0.02f, CheckInterval));
		SetComponentTickEnabled(IsActive());
	}
}

void UWHOrbSuppressorComponent::TickComponent( float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
    Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

    AActor* Owner = GetOwner();

    if (!IsValid(Owner)
        || !Owner->HasAuthority()
        || Owner->IsActorBeingDestroyed()
        || !GetWorld())
    {
        return;
    }

    const AWHRoomLightOrb* OwnerOrb = Cast<AWHRoomLightOrb>(Owner);

    const FVector Origin = OwnerOrb
        ? OwnerOrb->GetOrbWorldLocation()
        : Owner->GetActorLocation();

    TSet<TWeakObjectPtr<AWHProtectionOrb>> Now;

    AWHProtectionOrb* ConsumeTarget = nullptr;
    float BestDistanceSquared = TNumericLimits<float>::Max();

    for (TActorIterator<AWHProtectionOrb> It(GetWorld()); It; ++It)
    {
        AWHProtectionOrb* Orb = *It;

        if (!IsValid(Orb)
            || Orb == Owner
            || Orb->IsActorBeingDestroyed())
        {
            continue;
        }

        const float Radius = FMath::Max(0.f, ContactRadius) + Orb->GetProtectionBodyRadius();

        const float DistanceSquared = FVector::DistSquared(Origin, Orb->GetOrbWorldLocation());

        if (DistanceSquared > FMath::Square(Radius))
        {
            continue;
        }

        if (bConsumeBothOnContact)
        {
            if (DistanceSquared < BestDistanceSquared)
            {
                BestDistanceSquared = DistanceSquared;
                ConsumeTarget = Orb;
            }
        }
        else
        {
            Now.Add(TWeakObjectPtr<AWHProtectionOrb>(Orb));
        }
    }

    if (bConsumeBothOnContact)
    {
        if (IsValid(ConsumeTarget)
            && ConsumeTarget->ConsumeBySuppressor())
        {
            ClearContacts();

            if (IsValid(Owner) && !Owner->IsActorBeingDestroyed())
            {
                Owner->SetActorEnableCollision(false);
                Owner->SetActorHiddenInGame(true);
                Owner->Destroy();
            }
        }

        return;
    }

    for (const TWeakObjectPtr<AWHProtectionOrb>& Previous : Contacts)
    {
        if (Previous.IsValid() && !Now.Contains(Previous))
        {
            Previous->SetSuppressionSource(this, false);
        }
    }

    for (const TWeakObjectPtr<AWHProtectionOrb>& Current : Now)
    {
        if (Current.IsValid())
        {
            Current->SetSuppressionSource(this, true);
        }
    }

    Contacts = MoveTemp(Now);
}

void UWHOrbSuppressorComponent::ClearContacts()
{
	if (GetOwner() && GetOwner()->HasAuthority())
		for (const TWeakObjectPtr<AWHProtectionOrb>& Contact : Contacts)
			if (Contact.IsValid()) Contact->SetSuppressionSource(this, false);
	Contacts.Reset();
}

void UWHOrbSuppressorComponent::Deactivate()
{
	Super::Deactivate();
	ClearContacts();
}

void UWHOrbSuppressorComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	SetComponentTickEnabled(false);
	ClearContacts();
	Super::EndPlay(Reason);
}
