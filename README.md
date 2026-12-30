# Lithos

Text records (`Content/Data/<TypeFolder>/<ID>.jsonc`) merged with `Extends` and built into typed, validated definitions. Per-plugin notes and open items: `Docs/Lithos/DevNotes.md`, `Docs/Lithos/TODO.md`.

## Editing a record in the editor

Double-click a record in the Content Browser (or Edit in its menu). The window shows the definition with the values of the record merged over its parents. A reset arrow means the value differs from the parent's; click it to inherit the parent's value again. Save writes only the changed values into the file, keeps its comments and layout, and checks it out in source control; a value reset to the parent's is removed from the file. Open in VS Code is a button in the window.

## Naming an asset: `FRockAssetRef`

`FRockAssetRef` is the only soft reference a definition may hold. In a record it is a string in one of two forms, nothing else:

| Form | Example |
|---|---|
| Full package path (`.ObjectName` only when it differs from the package name) | `"/Game/Weapons/IronCrossbow/SK_IronCrossbow"` |
| Alias of an asset set | `"@Spectating.Timer"` |

Bare names (`"SK_IronCrossbow"`) and partial paths (`"Weapons/IronCrossbow/SK_IronCrossbow"`) are refused: a reference means one thing, grep finds every user, and a rename rewrites one exact string. Agents find paths in the asset index (`game/AssetIndex/`, T-782).

Declare the class the asset must have in the struct:

```cpp
UPROPERTY(EditAnywhere, meta=(RockAssetClass="StaticMesh")) FRockAssetRef Mesh;
UPROPERTY(EditAnywhere, meta=(RockAssetClass="Actor", RockAssetAsClass=true)) FRockAssetRef ProjectileClass; // a Blueprint deriving from Actor; the path gets _C
```

The ref is resolved and class-checked when the definition is built (against the Asset Registry; `FLithosRegistry::SetAssetResolver` swaps it). An error names the file and line. An alias cycle, an unknown alias, a missing asset and a wrong class are errors. A path under `/Game/RAW` resolves with a warning ("experiment, promote before release"). The class check needs editor-only data (the meta); a cooked build checks the form and that the asset exists, and takes a Blueprint as its class (`_C`). An asset only a record names is added to the cook.

### Convention: `Assets` last

A definition keeps its asset references in one nested `Assets` object, written last in the record, so a reviewer reads the numbers and skips the paths:

```jsonc
{
  "Damage": 40,
  "FireRate": 1.5,
  "Assets": {
    "Mesh": "/Game/Weapons/IronCrossbow/SK_IronCrossbow",
    "FireSound": "@Crossbow.Fire"
  }
}
```

(struct `FMyWeaponAssets { FRockAssetRef Mesh; FRockAssetRef FireSound; }` as the `Assets` member of the definition.)

## Map members

A definition may hold a string-keyed map, `TMap<FName, T>` or `TMap<FString, T>`, where `T` is anything a member can be (a number, string, enum, tag, `FLithosValue`, `FRockAssetRef`, `FLithosId`, a plain struct, an array). In the file it is a JSON object (T-360):

```jsonc
{ "Extends": "Predator",
  "Values": { "FenHealthSet.MaxHealth": { "Curve": [[1, 80], [10, 400]], "Input": "Level" },
              "FenCombatSet.BaseDamage": 12,
              "FenCombatSet.Armor": null } }
```

- `Extends` merges per key: the child adds keys and overrides the parent's (a struct value field by field, as a struct member merges). `"Key": null` removes a key the parent has; a null with nothing to remove is an error.
- Keys compare without case (as `FName` and `FString` map keys do), so `MaxHealth` and `maxhealth` in one map, or in a parent and a child, are an error. An empty key is an error.
- A struct value whose struct is a registered record type may carry `"Base"`, like any struct member.
- Other key types (`int32`, enums, structs), `TSet` and object or class pointers anywhere inside the value are refused by `RegisterType`.
- A map of `FLithosValue` declares its inputs once for every key: `LITHOS_VALUE_INPUTS(FMyDef, Values, "Level")`.

## Localized text

Text fields are not struct members: a record's `DisplayName` is the key `<Type>.<ID>.DisplayName` (or the key its `TextKeys` names) in `Text/<culture>.jsonc` files, one flat object of key to string per language and root. Get it with `Lithos::FieldText(Type, ID, Field)` or `Lithos::Text(Key)`.

- The result is string-table text (T-1188): it may be kept in a definition, an item or a widget, and it follows a language change (`FInternationalization::SetCurrentLanguage`, the Lyra language setting) and a reload of the text files. A key in no text file shows as a culture-invariant `[Key]`.
- Order: the current language chain (`pt-BR`, then `pt`), the highest-priority root first (user over mod over plugin over game), then the default language, then `[Key]`.
- A language is any culture with a text file in any root; the engine lists it for the game's language picker with no `.locres`, cook or build step (not yet seen in the menu: T-1263).
- In the editor and PIE record text shows the default language unless Preview Game Language is on, like all game text. A standalone or packaged game follows the chosen language.
- A registry of your own (tests) serves table text only after `EnableEngineText(TableId)` with its own table id; `FindText(Key, Cultures)` always gives culture-invariant text for the languages named.

## Asset sets

An asset set names assets for aliases (`@Spectating.Timer`). One record per set in `Content/Data/AssetSets/<Set>.jsonc` (the file name is the set name):

```jsonc
{
  "bPreload": true,
  "Assets": [
    { "Alias": "Timer", "Asset": "/Game/UI/Respawn/W_SpectatingTimer" },
    { "Alias": "Notice", "Asset": "/Game/UI/Respawn/W_SpectatingNotice" }
  ]
}
```

`bPreload` loads and holds every asset of the set when the game starts; `bLoadWholeGroup` makes a request for one alias load the whole set.

### Using asset sets (the bridge you write)

Lithos only holds the `AssetSet` records; it depends on no other BRS plugin. To load the sets through RockCore's `URockAssetCatalogSubsystem`, the game adds a small bridge. A game that wants this needs `Lithos` and `RockCore` in its `Build.cs` and this:

```cpp
#include "RockAssetCatalogSubsystem.h"
#include "RockAssetSet.h"
#include "LithosAssetSet.h"
#include "LithosRegistry.h"

// Record -> RockCore form. Records with errors have no definition and are skipped.
int32 RegisterAssetSets(const FLithosRegistry& Registry, URockAssetCatalogSubsystem& Subsystem)
{
	int32 Accepted = 0;
	for (const FName ID : Registry.GetIDs(Lithos::AssetSetTypeName))
	{
		const FRockAssetSetDefinition* Definition = Registry.FindDefinition<FRockAssetSetDefinition>(Lithos::AssetSetTypeName, ID);
		if (!Definition)
		{
			continue;
		}
		FRockAssetSet Set;
		Set.Name = ID;
		Set.bPreload = Definition->bPreload;
		Set.bLoadWholeGroup = Definition->bLoadWholeGroup;
		for (const FRockAssetSetEntryDefinition& Entry : Definition->Assets)
		{
			if (!Entry.Asset.IsNull())
			{
				Set.Entries.Add({Entry.Alias, Entry.Asset.Path});
			}
		}
		Accepted += Subsystem.RegisterAssetSet(Set) ? 1 : 0;
	}
	return Accepted;
}

// In your game module's StartupModule: register the sets with every catalog subsystem as it starts.
Handle = URockAssetCatalogSubsystem::OnInitialized().AddLambda([](URockAssetCatalogSubsystem& Subsystem)
{
	RegisterAssetSets(FLithosRegistry::Get(), Subsystem);
});
// In ShutdownModule: URockAssetCatalogSubsystem::OnInitialized().Remove(Handle);
```

Without the bridge the records still load and validate, but nothing registers them with the catalog, so `@Set.Alias` requests find nothing. Then code loads by alias through `URockAssetCatalogSubsystem::RequestAsset(TEXT("@Spectating.Timer"))`.
