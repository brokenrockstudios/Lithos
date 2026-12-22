// Copyright Broken Rock Studios LLC. All Rights Reserved.

#include "LithosReload.h"

#include "LithosRegistry.h"

DEFINE_LOG_CATEGORY_STATIC(LogLithosReload, Log, All);

namespace Lithos
{
	TArray<FLithosKey> ReloadAndLog(FLithosRegistry& Registry)
	{
		const TArray<FLithosKey> Changed = Registry.Reload();
		Registry.LogErrors();
		UE_LOG(LogLithosReload, Log, TEXT("Reloaded: %d records changed. %s"), Changed.Num(), *Registry.GetLoadReport().Summary());
		return Changed;
	}
}
