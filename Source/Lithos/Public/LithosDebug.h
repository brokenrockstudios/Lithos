// Copyright Broken Rock Studios LLC. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class FLithosRegistry;

namespace Lithos
{
	/**
	 * The text of `Lithos.List`: one line per record (ID, type, name and detail from the type's Describe, root and file; abstract and
	 * failed records say so), then every load error. The same lines in every build.
	 */
	LITHOS_API TArray<FString> FormatList(const FLithosRegistry& Registry);

	/**
	 * The text of `Lithos.Show <Type> <ID>`: where the record came from, its layers top first when a mod replaced or patched it
	 * (root, kind, file, Base / Replace / Patch), its merged JSON and the definition built from it.
	 * `FormatList` ends a record's line with "overridden by <root>" when it has more than one layer.
	 */
	LITHOS_API TArray<FString> FormatShow(const FLithosRegistry& Registry, FName TypeName, FName ID);

	/**
	 * `Lithos.Show <ID>` without a type: the one record of that name, or a list of the types that have one when there are several
	 * (an ID is unique per type only).
	 */
	LITHOS_API TArray<FString> FormatShow(const FLithosRegistry& Registry, FName ID);
}
