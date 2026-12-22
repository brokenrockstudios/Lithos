// Copyright Broken Rock Studios LLC. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Internationalization/StringTableCoreFwd.h"

/**
 * Record text through the engine's localization (T-1188). A registry that called EnableEngineText owns one FState: a runtime string
 * table (its id is also the namespace of every entry) with each key's default-language string as the source, and a snapshot that
 * the one Lithos ILocalizedTextSource reads to hand the localization manager the current language's strings. FText made from the
 * table follows a language change and a reload, cached copies included. See "T-1141 engine localization for record text" in
 * Docs/Lithos/DevNotes.md for why this route.
 */
namespace Lithos::EngineText
{
	/** Every key one registry serves, its strings resolved by root priority. Immutable once published, so the source reads it from any thread. */
	struct FSnapshot
	{
		/** The string table id, also the namespace of every entry. */
		FString Namespace;
		/**
		 * Every key the registry ever served, to its source string: the default-language string, else `[Key]`. A key that went away
		 * on a reload stays with `[Key]`: removing it would make held FText show <MISSING STRING TABLE ENTRY>, and dropping its live
		 * entry would keep the previous language's string if it came back.
		 */
		TMap<FString, FString> SourceStrings;
		/** Culture (lower case, as the text files name it) to key to the string of the highest-priority root that has it. */
		TMap<FString, TMap<FString, FString>> Cultures;
	};

	/** Registers the Lithos text source with the localization manager, once per process (the engine cannot unregister one). */
	void RegisterSource();

	/** One registry's table and published snapshot. Destroying it unregisters the table and puts its live entries back to the source strings. */
	class FState
	{
	public:
		explicit FState(FName InTableId);
		~FState();
		UE_NONCOPYABLE(FState);

		FName GetTableId() const { return TableId; }

		/**
		 * Replaces the table's source strings and the source's snapshot with Next (keys of the previous snapshot that Next lacks are
		 * kept as `[Key]`), then pushes this table's entries for the language game text is loaded in, with UpdateFromLocalizationResource
		 * rather than a full RefreshResources. Returns the push time in ms; OutKeys is the number of keys published.
		 */
		double Publish(TSharedRef<FSnapshot> Next, int32& OutKeys);

	private:
		FName TableId;
		FStringTablePtr Table;
		TSharedPtr<const FSnapshot> Current;
	};
}
