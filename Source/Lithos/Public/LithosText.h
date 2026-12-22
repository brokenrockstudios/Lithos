// Copyright Broken Rock Studios LLC. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

namespace Lithos
{
	/**
	 * The implicit text key of a record field: type `Weapon`, ID `M16` and field `Name` give `Weapon.M16.Name`.
	 * The type is part of it because an ID is unique per type only (T-229).
	 */
	LITHOS_API FName TextKey(FName TypeName, FName RecordID, FName Field);

	/** String table id and namespace of the game-wide registry's text (T-1188). */
	inline constexpr const TCHAR* EngineTextTable = TEXT("Lithos");

	/**
	 * The localized text for a key, from the game-wide registry. The result is string-table text (T-1188): it may be kept, in a
	 * definition, an item or a widget, and follows a language change and a reload of the text files.
	 *
	 * Order: the current language (user override, then mods, then the game's own files), then the default language the same
	 * way, then the key itself in brackets (`[Weapon.M16.Name]`) so a missing string is visible on screen. In the editor and PIE
	 * the default language shows unless Preview Game Language is on (Epic's rule for game text, T-1189). A key that is in no text
	 * file gives a culture-invariant `[Key]`, which a later reload that adds the key does not reach: ask again.
	 */
	LITHOS_API FText Text(FName Key);

	/** Text(FLithosRegistry::Get().GetTextKey(Type, RecordID, Field)): the key the record names in `TextKeys`, else the implicit one. */
	LITHOS_API FText FieldText(FName TypeName, FName RecordID, FName Field);
}
