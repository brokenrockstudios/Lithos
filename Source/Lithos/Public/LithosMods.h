// Copyright Broken Rock Studios LLC. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class FLithosRegistry;

namespace Lithos
{
	/** The most mods AddModRoots adds: one priority each from PriorityMod up to below PriorityUser. */
	constexpr int32 MaxModRoots = 500;

	/** What AddModRoots did. Every skipped mod also has a Log line in LogLithos. */
	struct FModRootsReport
	{
		/** Root names added, in load order (the last one wins a replaced record). */
		TArray<FName> Added;
		/** One line per mod that was listed but not added, with the reason (disabled, missing folder, bad name, over the limit). */
		TArray<FString> Skipped;
	};

	/** The root name of a mod: `Mod.<Name>`. */
	LITHOS_API FName ModRootName(const FString& ModName);

	/**
	 * Opt-in mod loading (T-1058): nothing scans mods unless a game calls this, before its first Rebuild().
	 *
	 * EnabledFile is a `Mods.jsonc` object that maps a mod's folder name to true (enabled) or false (disabled). The order of the
	 * entries in the file is the load order: the first listed mod gets PriorityMod, the next one more, and a later mod replaces a record
	 * of an earlier one. A mod on disk that the file does not list is not loaded. Each enabled mod adds the root `Mod.<Name>` for
	 * `<ModsFolder>/<Name>/Data/`; a mod without that folder, with an unsafe name (anything but letters, digits, `_`, `-`), or past
	 * MaxModRoots is skipped. A missing or malformed EnabledFile adds nothing (logged). Dependencies between mods are not handled.
	 *
	 * Records are only read by the next Rebuild()/Build(), as with any root.
	 */
	LITHOS_API FModRootsReport AddModRoots(FLithosRegistry& Registry, const FString& ModsFolder, const FString& EnabledFile);

	/** AddModRoots for the shipped layout: `<Saved>/Mods/` and `<Saved>/Mods.jsonc` beside it. */
	LITHOS_API FModRootsReport AddModRoots(FLithosRegistry& Registry);
}
