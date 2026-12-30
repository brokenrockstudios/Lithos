// Copyright Broken Rock Studios LLC. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class FLithosRegistry;

namespace LithosEditor
{
	/**
	 * The packages the built definitions of Registry name with an FRockAssetRef, sorted, each once (T-785). The cooker follows references
	 * between assets and cannot see one in a text file, so the module adds these to every cook; without it an asset only a record names is
	 * missing from the packaged game. Looks inside nested structs, arrays, maps and FInstancedStruct entries. Leaves out native classes
	 * (`/Script/`) and `/Game/RAW` (experiments, never shipped). A record with errors has no definition and so adds nothing.
	 */
	LITHOSEDITOR_API TArray<FName> CollectCookPackages(const FLithosRegistry& Registry);
}
