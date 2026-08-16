// Copyright (c) Jared Taylor

#pragma once

#include "CoreMinimal.h"
#include "Modules/ModuleManager.h"

STYLIZEDDYNAMICS_API DECLARE_LOG_CATEGORY_EXTERN(LogStylizedDynamics, Log, All);

class FStylizedDynamicsModule : public IModuleInterface
{
public:

	/** IModuleInterface implementation */
	virtual void StartupModule() override;
	virtual void ShutdownModule() override;
};
