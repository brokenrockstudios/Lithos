// Copyright Broken Rock Studios LLC. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "UObject/NameTypes.h"
#include "LithosNewRecord.generated.h"

/** What the Content Browser's "Create record" asks the user before the file is named (T-158). Carried as the engine's opaque creation config. */
USTRUCT()
struct FLithosNewRecordConfig
{
	GENERATED_BODY()

	/** The record the new one extends (`Extends`), or None for a record that stands alone. */
	UPROPERTY()
	FName Parent;
};
