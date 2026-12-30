# Changelog

Version format `YYMM.DDRR` (year, month, day, revision of that day). Newest first. Keep entries to one line where possible.

## 2612.2501

- Fixed (T-1470): a start with `-game` or `-server` from the editor binaries refused most records with "no asset at", because the disk is scanned only after they load; the resolver reads the one file. Test: `GameStart.Records` (game, run by name).

## 2612.2402

- Fixed (T-1433): records that load while the editor is still scanning the disk no longer fail with "no asset at" for an asset that exists; the resolver waits for that one asset. Test in `BRS.Lithos.AssetRegistryResolver`.

## 2612.2401

- Tests: the Content Browser rename test also passes with revision control off in the editor, where the engine logs an error (hq HQ-129).

## 2612.2301

- T-785: every asset a record names with an `FRockAssetRef` is added to the cook (`LithosEditor::CollectCookPackages`, bound to `ModifyCook`); before, an asset only a record named was missing from a packaged game. Native classes and `/Game/RAW` are left out.
- Fixed (T-1390): records that build in the editor were refused in a packaged game, which has no property metadata and does not keep the case of names. Class fields take `/Script/...` there and Blueprint classes, widgets included, get their `_C` (`FAssetRefConstraint::bInferKind`, `FAssetInfo::bGeneratesClass`), and a field name is no longer compared by case there.
- **Breaking (T-1390):** a `TArray<FInstancedStruct>` in a record type needs `LITHOS_LIST_BASE(FStruct, Field, FBase)` in the struct's `.cpp` as well as `meta=(BaseStruct=...)`; registering the type fails without it, with the line to add. New `Lithos::GetDeclaredListBase`. The allow-list now holds in a packaged game too. Tests `BRS.Lithos.Cook`, `Instanced`, `AssetRef`, `AssetRegistryResolver`.

## 2612.1901

- T-1063: renamed from RockData to its public name, Lithos (decided in T-1051). Plugin folder, `.uplugin` and modules (`Lithos`, `LithosEditor`, `LithosTests`), `LITHOS_API`/`LITHOSEDITOR_API`, every `FRockData*`/`URockData*`/`ERockData*` type to `FLithos*`/`ULithos*`/`ELithos*`, namespace `RockData::` to `Lithos::`, `ROCKDATA_DEFINE_TYPE`/`ROCKDATA_VALUE_INPUTS` to `LITHOS_*`, log categories `LogLithos*`, console commands `Lithos.List`/`Show`/`WriteSchemas`/`WriteAssetIndex`, the example tags `Lithos.Example.Kind.*`, and tests `BRS.Lithos.*`. No redirects: assets that stored a `/Script/RockData.*` type must be fixed by hand. Types without RockData in their name (`FRockAssetRef`, `FRockJsonNode`, `FRockAssetSet*Definition`) keep their names. Older entries below use the old name.

## 2611.2801

- T-163: doc comment only; the `ROCKDATA_VALUE_INPUTS` example names `FRockWeaponSpreadConfig` (Skybrook renamed `FFenWeaponSpreadDefinition`). No behavior change.

## 2611.2601

- T-1270: record editor (editor only) gains an "Asset refs: <mode>" button that cycles how every `FRockAssetRef` row is drawn: Source or Path on one row with no expand arrow (Path as the usual asset picker), or Both as child rows (the old layout, and the default). The mode is per user (`[RockData.RecordEditor] AssetRefDisplay`, EditorPerProjectUserSettings) and redraws every open record window; the customization is registered on the record editor's view only. Mode logic in `BRS.RockData.AssetRefDisplay`; T-1271 (user check in the editor) filed.

## 2611.2503

- T-1188: record text through the engine's localization. `FindText(Key)` (so `RockData::Text` and `FieldText`) of a registry with `EnableEngineText(TableId)` returns string-table text that follows a language change and a reload, cached copies included; `Get()` enables it (table `RockData`), other registries keep culture-invariant text. Every `Build()` fills the table (default-language string, else `[Key]`; keys gone on a reload stay as `[Key]`) and pushes only RockData's entries (`UpdateFromLocalizationResource`, ~5 ms for 5000 keys). One RockData `ILocalizedTextSource` resolves the language chain and root priority, adds every key in every load and lists every language with a text file for the language picker; game text rules apply (T-1189 decided: native in the editor and PIE unless Preview Game Language). `FRockDataLoadReport` gains `EngineTextMs`, `EngineTextPushMs`, `EngineTextKeys`. `BRS.RockData.EngineText` now tests the real source; T-1263 (user check in editor, PIE and the menu) filed.

## 2611.2502

- T-1235: a `RockAssetAsClass` field also takes a native class, `"/Script/Module.Class"`: looked up in memory (not the asset resolver), checked against `RockAssetClass`, no `_C`; refused in a field that takes an asset. The object-name-equals-package rule skips `/Script` paths. Schema descriptions of class fields gain one sentence ("A native class works too"), so shipped schemas with such a field are regenerated (`BRS.RockData.AssetRef.NativeClass_*`).

## 2611.2501

- T-360: string-keyed map members, `TMap<FName, T>` and `TMap<FString, T>` (T any member type): a JSON object in the record, `Extends` merges per key (struct values field by field, `Base` allowed in them), `"Key": null` removes an inherited key, keys that differ only in case are an error; other key types, sets and object pointers inside values are still refused. The schema writes a map as `additionalProperties` (value or null) and the validator checks it; `ROCKDATA_VALUE_INPUTS` accepts `TMap<..., FRockDataValue>`; the record editor saves maps (removed keys as null or a removed line, `PatchRecordText` takes the struct); rename and delete find IDs in map values (`BRS.RockData.Map`). T-1253 (a value's cleared `Interpolation` stays in the file, found by reading) and T-1254 (user check of maps in the editor window) filed.

## 2611.1401

- T-1013: an object inside a record whose struct is a registered record type (an instanced-list entry or a struct member, at any depth) may carry `"Base": "<record ID>"`, a record of that type merged under the parent record's object and the object's own fields (`BRS.RockData.Base`); the schema accepts `Base` on such objects. T-1249 (a no-network test failure) filed.

## 2610.2403

- T-1141: `BRS.RockData.EngineText` tests no longer leak translations into each other through the process-wide live table (teardown puts every spike entry's source string back with `UpdateFromLocalizationResource`); new `LiveEntryPush_ReachesHeldTableText_WithoutALanguageSwitch` pins that push. T-1195 (the stale failure report) deleted.

## 2610.2402

- T-1141: prototype tests `BRS.RockData.EngineText` pin the engine localization behavior a live language switch of record text relies on (string-table FText follows `SetCurrentLanguage`, the live table never drops entries) and measure it; no runtime change. Route and follow-ups (T-1188..T-1191) in `Docs/RockData/DevNotes.md`.

## 2610.2401

- T-1172: a FRockDataValue field's allowed inputs are declared once with `ROCKDATA_VALUE_INPUTS(FStruct, Field, "Distance,Charge")` in the struct's .cpp (replaces `meta=(ValueInputs=...)`; a wrong struct or field is a compile error). The schema reads it (`RockData::GetValueInputs`, also for an editor dropdown) and `FRockDataRegistry::Build` checks every record against it in every build with `RockData::CheckDeclaredValueInputs` before the type's bake (lists of values, nested structs, lists of structs and inherited fields included), so the two can no longer disagree. Tests: `BRS.RockData.Value`, `BRS.RockData.Schema`.

## 2610.2306

- T-1059: `RockData.Show` lists a record's layers top first (root, kind, file, Base / Replace / Patch), `RockData.List` ends an overridden record's line with `overridden by <root>`. The record editor opens a base file under a mod read-only, says "Overridden by <root>", and refuses Save (new `FindRecordForLayerFile`, `IsOverridden`). Tests: `BRS.RockData.Registry`, `BRS.RockData.RecordEditor`.

## 2610.2305

- T-247: a `FRockDataValue` field declares the inputs it allows with `meta=(ValueInputs="Distance,Charge")` (editor builds); the generated schema gets one `RockDataValue_<Inputs>` definition per distinct list with `Input` as an enum, so a record using another input fails schema validation. Fields without the meta keep accepting any input. The bake-step `CheckValueInput` stays, since the meta is editor-only. Tests: `BRS.RockData.Schema`.

## 2610.2304

- T-232: Rename, Move and Delete of records in the Content Browser. Rename previews the `Extends` and `FRockDataId` references to the old ID, rewrites them in place (comments kept) with every file checked out first, all or none; Move works inside the record's type folder only; Delete is refused while another record names it. New `RockDataRename.h` (`PlanRename`, `ApplyReferenceEdits`, `PlanDelete`, `DeleteRecordFile`), `URockDataFileDataSource::Configure`. Tests: `BRS.RockData.Rename`, `BRS.RockData.ContentSource`.

## 2610.2303

- T-988: an instanced list offers only the children of its `BaseStruct` that a record can hold; a child with a hard object pointer is no longer a reason to refuse the whole record type, and naming it in a record is an error (`Type: <Struct>.<Field>: a ObjectProperty is not allowed`). Tests: `BRS.RockData.Instanced`.

## 2610.2302

- T-1058: opt-in mod roots. `RockData::AddModRoots(Registry[, ModsFolder, EnabledFile])` (`RockDataMods.h`) reads `Mods.jsonc` (mod folder name to true/false; file order is load order) and adds `Mod.<Name>` for `<Saved>/Mods/<Name>/Data/` at `PriorityMod` upward; disabled, missing, unsafe-named or listed-wrong mods are skipped with a Log line and returned in `FModRootsReport`. `FRockDataRegistry::GetRootPriority`. Tests: `BRS.RockData.Mods`.

## 2610.2301

- T-840: tests for `MakeAssetRegistryResolver` against the real Asset Registry (`BRS.RockData.AssetRegistryResolver`); `RockDataTests` depends on `AssetRegistry`.

## 2610.2301

- T-1057: patch records. A Mod or User file with the reserved top-level `"Patch": true` merges onto the record of the layer below through `MergeRecordJson` (instanced lists merge per type and Name, `$remove` works) instead of replacing it; `Extends` children see the result. Errors: Patch with nothing below, in a Core or Plugin root, with a different `Extends`, or not a bool. `FRockDataLayer::bPatch` and `FRockDataRecord::bPatch` mark it; the schema allows `Patch`; `FRockDataRecordEdit::Create` refuses a patched record. Tests: `BRS.RockData.Registry` (`Patch_*`), `Instanced`, `Edit`, `Schema`.

## 2610.2203

- T-1056: mod layer. Roots have a kind (`RockData::ERootKind` Core, Plugin, Mod, User; `AddRoot(Root, Priority)` derives it from the priority, `AddRoot(Root, Priority, Kind)` and `GetRootKind` are explicit). A Mod or User root that defines an existing ID replaces that record (`FRockDataRecord::Layers` keeps root and file per layer); Core/Plugin collisions and two files of one root stay errors; two mods on one ID log a Warning (`GetWarnings()`) and the later root wins; `Extends` resolves against the effective record; `Reload()` counts a new or removed layer as a change. Tests: `BRS.RockData.Registry` (`ModLayer_*`), `BRS.RockData.Reload`.

## 2610.2202

- T-1055: RockData no longer depends on RockCore (`.uplugin`, `Build.cs`): `RockData::CollectAssetSets`/`RegisterAssetSets` and the `URockAssetCatalogSubsystem` hook moved to LyraGame (`FenAssetSetBridge`); the `AssetSet` record type, aliases and `@Set.Alias` resolution stay. Tests: `BRS.RockData.Standalone` (fails when a RockData `.uplugin` or `Build.cs` names another BRS plugin), `BRS.RockData.AssetSet` (record only), `Skybrook.Assets.AssetSetBridge`.

## 2610.2201

- T-1054: removed the `RockData.Reloaded` message (`TAG_RockData_Reloaded`, `FRockDataReloaded`, `BroadcastReloaded`) and the AsyncMessageSystem dependency; `ReloadAndBroadcast` is now `ReloadAndLog` (reload, log, `OnReloaded` delegate). Tests: `BRS.RockData.Reload`.

## 2610.2102

- T-1020: an instanced list may hold several entries of one type when each has a `"Name"`; entries are identified by type plus Name (unnamed ones: one per type, as before), in parsing and in the `Extends` merge. Tests: `BRS.RockData.Instanced`.

## 2610.2101

- T-1018: records may hold `FVector` (`[X, Y, Z]`), `FRotator` (`[Pitch, Yaw, Roll]`, degrees), `FColor` and `FLinearColor` (`"RRGGBB"` or `"RRGGBBAA"`, sRGB hex, no `#`) members, also in arrays and nested structs; schema, `Extends` (the child replaces the whole value) and the editor round trip handle them. Before this a vector was an unsupported nested struct. Tests: `BRS.RockData.Math`.

## 2610.2001

- T-985: records may hold `TArray<FInstancedStruct>` members with `meta=(BaseStruct=...)`: entries are `{ "Type": "Sound", ...fields }` (the struct name, or the name minus `<Base>_`), at most one per type, checked like any member. `Extends` merges a list by type (child edits, adds, or drops with `"$remove": true`); the schema gets a `oneOf` per allowed struct. Text fields and editor round trip: T-1006, T-1007. Tests: `BRS.RockData.Instanced`.

## 2610.1902

- T-956: the module now actually registers `ROCKDATA_DEFINE_TYPE` types (T-248 defined the sync but never called it): once at startup, then on every module load or unload, rebuilding only after engine init. `ROCKDATA_DEFINE_TYPE` uses `UE_JOIN` (`PREPROCESSOR_JOIN` is deprecated). LyraGame's seven record types use the macro; `RegisterRecordTypes` is gone.

## 2610.1901

- Self-registering record types (T-248): `ROCKDATA_DEFINE_TYPE` in `RockDataTypeRegistrar.h` declares a type next to its struct; `FRockDataModule` registers them at startup and on module load/unload (no `already registered` on reload). `Example` and `AssetSet` use it; new `FRockDataRegistry::RemoveType`. Tests: `BRS.RockData.TypeRegistrar`.

## 2610.1802

- No behavior change (T-929, T-932): the `FRockJsonNode` builders (`MakeNumber`, `MakeString`, `MakeObject`, `MakeArray`, `MakeBool`, `AddField`) live once in the private header `RockDataJsonBuild.h`; `RockDataSchema.cpp` and `RockDataEdit.cpp` no longer carry their own copies. File-local helpers in those two files and `RockDataEditTests.cpp` are in `<FileStem>Private` namespaces instead of anonymous ones, which clashed in the module unity build.

## 2610.1801

- Record editor (T-159): Edit on a record in the Content Browser opens a details panel over its resolved definition (`RockDataEditor::OpenRecordEditor`); a value that differs from the parent's shows a reset arrow that restores the parent's value, Save writes only the changed values into the file text (comments, layout, key order and untouched values stay byte for byte; a value reset to its parent is removed; an unchanged save writes nothing) and checks the file out in source control. VS Code stays one button away. New runtime API: `FRockDataRecordEdit`, `RockData::PatchRecordText`, `StructToNode`, `NodesEqual`, `NodeToCompactText`; `FRockJsonNode` now keeps each value's text range (`Begin`/`End`/`KeyBegins`); `FRockDataRegistry::GetAssetResolver`. Tests: `BRS.RockData.Edit`, `BRS.RockData.RecordEditor`.

## 2610.1702

- Asset-set records (T-784): built-in type `AssetSet` (`Content/Data/AssetSets/<Set>.jsonc`, `bPreload`, `bLoadWholeGroup`, `Assets` rows of `Alias` + `Asset`), `RockData::CollectAssetSets` / `RegisterAssetSets`, fed to every `URockAssetCatalogSubsystem` on start. Shipped schema `Content/Data/Schema/AssetSet.schema.jsonc`. Aliases still do not resolve in a live registry (T-853). Tests: `BRS.RockData.AssetSet`.

## 2610.1701

- `FRockAssetRef` (T-783): the one soft reference a record may hold, a full package path or `@Set.Alias` (bare names and partial paths refused), resolved and class-checked (`meta=(RockAssetClass=...,RockAssetAsClass=true)`) when the definition is built, errors with file and line, alias cycles refused, a `/Game/RAW` path warns. New API: `RockData::IAssetResolver`, `FAssetIndex` (hand-built), `MakeAssetRegistryResolver`, `ResolveAssetRef`, `FRockDataRegistry::SetAssetResolver` (`Get()` uses the Asset Registry). Schema: string with a pattern and the class in the description. New `README.md` with the `Assets`-last convention. Tests: `BRS.RockData.AssetRef`.

## 2610.1601

- Asset index (T-782): `RockDataEditor` module generates `game/AssetIndex/Roots/<Root>.g.jsonc` (shipped content, one per top-level `/Game` folder, big roots split by first sub folder) and `RAW/<Pack>.g.jsonc` (marketplace packs) from the Asset Registry: path, class, skeleton, material parent; no textures. `RockData.WriteAssetIndex` console command. Tests: `BRS.RockData.AssetIndex`, `Skybrook.AssetIndex` (staleness).

## 2610.1502

- Content Browser (T-295): the `Data` folder of every mounted plugin content path shows as its own root (`/MyPlugin/Data`), added and removed with the content path (`RockDataEditor::FindDataMount`). `/Game` keeps its own mount. Tests: `BRS.RockData.ContentSource`.

## 2610.1501

- Content Browser New and Duplicate (T-158): in a type folder, "Create Data Record" asks for a parent (`FRockDataNewRecordConfig`, list of the type's records or none), then the name, and writes a record with `$schema` and `Extends` and marks it for add through source control; Duplicate copies a record under a new name. Both check the name (ID rule, unique per type, no file in the folder). New API: `RockDataEditor::NewRecordText`, `CheckNewRecordName`, `CreateRecordFile`, `PickParent`. Rename, Move, Copy and Delete stay refused (T-232). Tests: `BRS.RockData.ContentSource`.

## 2610.1401

- `FRockDataId` (T-222): names one record from a property (`Type`, `ID`; type from `meta=(RockDataType="...")` or the ID's own `Type` for mixed lists), `Get<T>()`, `RockData::GetIdOptions` (concrete records, sorted) and `RockData::ValidateId` (unknown, wrong-type, abstract, failed, unknown-type messages, for `IsDataValid`). `RockDataEditor` draws it as a dropdown with a warning icon and an Open button (VS Code). Tests: `BRS.RockData.Id`.

## 2610.1102

- Content Browser source (T-231, spike): new Editor module `RockDataEditor` mounts `Content/Data` as `/Game/Data` on a `URockDataFileDataSource`; `.jsonc` files show as read-only items typed by their type folder (type name and color per type, "Data File" for `Schema`/`Text`/`NamePools`), and Edit opens VS Code; the module activates the source in the Content Browser itself (no `EnabledDataSources` config). API: `RockDataEditor::MakeFileConfig`, `FindTypeForPath`, `ColorForType`, `OpenInVSCode`. The plugin now depends on the engine plugin `ContentBrowserFileDataSource` (editor only). Tests: `BRS.RockData.ContentSource`.

## 2610.1101

- Plain-name IDs (T-229, breaking): a record's ID is its file name and is unique per type; folders below the type folder are free (`FRockDataRecord::Folder` keeps them) and `FRockDataTypeDesc::TagRoot` is gone. The registry is keyed by `FRockDataKey` (type, ID): `FindRecord(Type, ID)`, `FindDefinition<T>(ID)` (type found from `T`'s struct) or `FindDefinition<T>(Type, ID)`, `GetRecordKeys()` replaces `GetRecordIDs()`, `Reload()`, `OnReloaded` and the `RockData.Reloaded` payload (`FRockDataReloaded::Records`) carry keys. `Extends` names an ID within the type (another type's record of that name is a hint in the error); a duplicate ID inside one type, in any root or folder, is an error naming both files; the same name in two types is two records. The implicit text key is now `<Type>.<ID>.<Field>` (`TextKey`, `FieldText`, `GetTextKey` take the type). `RockData.Show [<Type>] <ID>`. Tests: `BRS.RockData.Registry.Load_*`, `Extends_*`, `Show_*`.

## 2610.1003

- JSON Schema per record type from reflection (T-141): `RockData::BuildSchemaText` (types, enum names, `ClampMin`/`ClampMax`, tooltips, `Categories` as a tag pattern, the `FRockDataValue` forms), `WriteSchemas`, `SchemaReference`, and `ValidateAgainstSchema` (the subset the generator writes). Editor console `RockData.WriteSchemas` writes `Content/Data/Schema/<Type>.schema.jsonc`; records name it in `$schema`. `FRockDataRegistry::GetTypeNames()`. `Schema` is a reserved folder name. Tests: `BRS.RockData.Schema`.

## 2610.1002

- Live reload (T-140): `FRockDataRegistry::Reload()` rebuilds and returns the IDs that changed, appeared or went away (children of a changed parent included) and fires `OnReloaded`; `RockData.Reloaded` message (`FRockDataReloaded`, `RockData::BroadcastReloaded`, `ReloadAndBroadcast` to every world); in the editor a directory watcher on every Data root reloads 0.3 s after the last `.jsonc` change. RockData now depends on RockCore and AsyncMessageSystem. Tests: `BRS.RockData.Reload`.

## 2610.1001

- `FRockDataValue` (T-139): a number that may vary, written as a plain number or `{ "Curve": [[x, y], ...], "Input": "Distance", "Interpolation": "Linear" | "Constant" }`; `Evaluate(X)` clamps outside the keys. Read by a custom rule in `RockDataConvert` (errors with file and line: unknown form, unsorted or malformed keys, bad interpolation). `RockData::CheckValueInput` is the bake-step helper that restricts a field's curve to the inputs it allows. Tests: `BRS.RockData.Value`.

## 2610.0901

- Tests module is `UncookedOnly` instead of `DeveloperTool`, so the staged game target no longer links it (T-220).

## 2610.0806
- Packaging (T-135): `Content/Data` is staged as UFS (`DirectoriesToAlwaysStageAsUFS=(Path="Data")` in `DefaultGame.ini`), so a staged build reads records and text from the pak; the `LogRockData` load line shows the count. No code change.

## 2610.0805
- Load-time report (T-190): every `Build()` measures read, parse, merge and build time with file, record and byte counts and the 5 slowest records (`FRockDataLoadReport`, `GetLoadReport()`), logs the line to `LogRockData` (Log level), and warns when the total or one stage passes `RockData.LoadWarnMs` (default 100; `SetLoadWarnMs` overrides per registry; 0 turns it off). `RockData.List` prints the last load line; one `TRACE_CPUPROFILER_EVENT_SCOPE` per stage. Tests: `BRS.RockData.Registry.LoadReport_*`, `BRS.RockData.Example.List_ShowsTheLastLoadLine`.

## 2610.0804
- Text file lint (T-195): `FRockDataRegistry::GetUnusedText()` (keys in any text file that no built record's text field uses) and `GetUntranslatedText()` (keys of a non-default language that the default language lacks in every root); `RockData.List` prints both. Tests: `BRS.RockData.Text.Lint_*`, `BRS.RockData.Example.List_ReportsUnusedAndUntranslatedTextKeys`.

## 2610.0803
- Explicit text key (T-194): a record may write `"TextKeys": { "DisplayName": "Weapon.Shared.Rifle" }` (reserved key, inherited through `Extends`, checked against the type's `TextFields`); `FRockDataRegistry::GetTextKey`, `FieldText`, `RockData.List`/`Show` and `GetMissingText` (now de-duplicated) use it. Tests: `BRS.RockData.Text.ExplicitKey_*`. The code went into CL 1082 (T-189) with it; this changelist holds the docs.

## 2610.0802
- Localized text (T-189): `Text/<culture>.jsonc` files per root, `RockData::Text(Key)` / `FieldText(ID, Field)` return an `FText` (current language, then default, then `[Key]`; user over mod over plugin over game), `FRockDataTypeDesc::TextFields`, registry `FindText`/`TryFindString`/`GetMissingText`, `RockData.List` reports missing default-language text. `Example` loses its `DisplayName` member (now text). `Text` is a reserved folder. Example has DisplayName, Description and Tooltip text; `RockData::PriorityCore/Plugin/Mod/User` name the root bands. Tests: `BRS.RockData.Text`.

## 2610.0801
- Runnable example (T-162): built-in `Example` record type (`FRockDataExampleDefinition`, native tags `RockData.Example.Kind.*`) registered by the module, `Describe` callback on `FRockDataTypeDesc`, console commands `RockData.List` and `RockData.Show <ID>` in every build (`RockDataDebug.h`), `ToJsonText`, registry `FindType`/`FindDefinitionScope`/`GetRecordIDs`. Tests: `BRS.RockData.Example`.

## 2610.0701
- New plugin. Core registry (T-134): JSONC parser with line positions and duplicate-key errors, roots with priorities, `Extends` deep merge, `Abstract`, record IDs from paths, reflection conversion with strict errors, per-type bake step, const definitions. Tests in `RockDataTests` (`BRS.RockData.*`).
