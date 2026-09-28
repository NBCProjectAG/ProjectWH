#pragma once

#include "Modules/ModuleManager.h"

PCGDUNGEON_API DECLARE_LOG_CATEGORY_EXTERN(LogDungeonGeneration, Log, All);

class FPCGDungeonModule : public IModuleInterface
{
public:
	virtual void StartupModule() override;
	virtual void ShutdownModule() override;
};
