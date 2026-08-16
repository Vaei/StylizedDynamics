// Copyright (c) Jared Taylor

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "StylizedDynamicsTypes.h"

#include "StylizedDynamicsStatics.generated.h"

UCLASS()
class STYLIZEDDYNAMICS_API UStylizedDynamicsStatics : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:

	/**
	 * Advances the slot cross-fade. Call once per frame from the anim instance's thread safe update, then bind
	 * Blend To Slot B to a Blend Poses by Bool and each slot node's Slot Config pin to the matching slot.
	 */
	UFUNCTION(BlueprintCallable, Category="Stylized Dynamics", meta=(BlueprintThreadSafe))
	static void UpdateStylizedDynamicsStates(UPARAM(ref) FStylizedDynamicsStateMachine& StateMachine,
		FGameplayTag RequestedState, float DeltaTime);

	UFUNCTION(BlueprintPure, Category="Stylized Dynamics", meta=(BlueprintThreadSafe))
	static const FStylizedDynamicsSlotResult& GetStylizedDynamicsSlot(const FStylizedDynamicsStateMachine& StateMachine,
		EStylizedDynamicsSlot Slot);

	/** True while either slot is driving, including through a cross-fade out. */
	UFUNCTION(BlueprintPure, Category="Stylized Dynamics", meta=(BlueprintThreadSafe))
	static bool IsStylizedDynamicsActive(const FStylizedDynamicsStateMachine& StateMachine);
};
