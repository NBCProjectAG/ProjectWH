#include "GridInventoryItem.h"
#include "GridInventoryComponent.h"
#include "Net/UnrealNetwork.h"
#if UE_WITH_IRIS
#include "Iris/ReplicationSystem/ReplicationFragmentUtil.h"
#endif

void UGridInventoryItem::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(UGridInventoryItem, DefinitionId);
    DOREPLIFETIME(UGridInventoryItem, Quantity);
    DOREPLIFETIME(UGridInventoryItem, MaxStackSize);
}

void UGridInventoryItem::OnRep_State()
{
    if (UGridInventoryComponent* Inventory = GetTypedOuter<UGridInventoryComponent>())
    {
        Inventory->HandleReplicatedChange();
    }
}

#if UE_WITH_IRIS
void UGridInventoryItem::RegisterReplicationFragments(UE::Net::FFragmentRegistrationContext& Context,
    UE::Net::EFragmentRegistrationFlags RegistrationFlags)
{
    UE::Net::FReplicationFragmentUtil::CreateAndRegisterFragmentsForObject(this, Context, RegistrationFlags);
}
#endif
