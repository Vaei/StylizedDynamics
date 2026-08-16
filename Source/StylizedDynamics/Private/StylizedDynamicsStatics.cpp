// Copyright (c) Jared Taylor

#include "StylizedDynamicsStatics.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(StylizedDynamicsStatics)

void UStylizedDynamicsStatics::UpdateStylizedDynamicsStates(FStylizedDynamicsStateMachine& StateMachine,
	FGameplayTag RequestedState, float DeltaTime)
{
	StateMachine.Update(RequestedState, DeltaTime);
}

const FStylizedDynamicsSlotResult& UStylizedDynamicsStatics::GetStylizedDynamicsSlot(const FStylizedDynamicsStateMachine& StateMachine,
	EStylizedDynamicsSlot Slot)
{
	return StateMachine.GetSlotResult(Slot);
}

bool UStylizedDynamicsStatics::IsStylizedDynamicsActive(const FStylizedDynamicsStateMachine& StateMachine)
{
	return StateMachine.IsActive();
}
