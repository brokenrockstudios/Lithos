// Copyright Broken Rock Studios LLC. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "LithosKey.h"

class FLithosRegistry;

namespace Lithos
{
	/** Reloads the registry, logs the load errors and a one-line summary, and returns the changed records. Listeners bind FLithosRegistry::OnReloaded(), which fires when records changed. */
	LITHOS_API TArray<FLithosKey> ReloadAndLog(FLithosRegistry& Registry);
}
