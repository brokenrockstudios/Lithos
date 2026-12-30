// Copyright Broken Rock Studios LLC. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "UObject/SoftObjectPath.h"
#include "UObject/SoftObjectPtr.h"

#include "RockAssetRef.generated.h"

class UClass;

/**
 * The one soft reference a record may hold (T-783): an asset named in text.
 *
 *   UPROPERTY(EditAnywhere, meta=(RockAssetClass="StaticMesh")) FRockAssetRef Mesh;
 *   UPROPERTY(EditAnywhere, meta=(RockAssetClass="Actor", RockAssetAsClass=true)) FRockAssetRef ProjectileClass;
 *
 * In the record it is a string in one of two forms, nothing else (bare names and partial paths are refused):
 *   "/Game/Weapons/IronCrossbow/SK_IronCrossbow"   a full package path, with ".ObjectName" only when the object is not named like the package
 *   "@Spectating.Timer"                            an alias, `Alias` of the asset set `Spectating`
 *   "/Script/LyraGame.FenGameplayAbility_Dash"     a native class, only in a `RockAssetAsClass` field (T-1235)
 * The conversion step resolves it, checks that the asset exists and is an instance of `RockAssetClass` (a Blueprint whose class derives
 * from it with `RockAssetAsClass`, which also adds `_C`), and fills Path. A native class is looked up in memory instead of the asset
 * resolver, must derive from `RockAssetClass`, and gets no `_C`. Errors carry the file and line of the value.
 * `RockAssetClass` and the class check need editor-only data (the meta); a cooked build checks existence only, and tells an asset from a
 * class by what the Asset Registry lists (FAssetRefConstraint::bInferKind). LithosEditor adds every referenced asset to the cook (T-785).
 */
USTRUCT()
struct LITHOS_API FRockAssetRef
{
	GENERATED_BODY()

	/** The resolved object path; null for a ref that was never filled. */
	UPROPERTY(VisibleAnywhere, Category = "Data")
	FSoftObjectPath Path;

	/** The string as written in the record (full path or `@Set.Alias`), kept for tools that rewrite or report it. */
	UPROPERTY(VisibleAnywhere, Category = "Data")
	FString Source;

	bool IsNull() const { return Path.IsNull(); }

	TSoftObjectPtr<UObject> ToSoftObjectPtr() const { return TSoftObjectPtr<UObject>(Path); }

	template <typename T>
	TSoftObjectPtr<T> ToSoftObjectPtr() const
	{
		return TSoftObjectPtr<T>(Path);
	}

	/** Same, for a ref made with `RockAssetAsClass` (the path ends in `_C`). */
	template <typename T>
	TSoftClassPtr<T> ToSoftClassPtr() const
	{
		return TSoftClassPtr<T>(Path);
	}
};

namespace Lithos
{
	/** What an asset index knows about one asset without loading it. */
	struct FAssetInfo
	{
		/** Short class name, e.g. "StaticMesh", "Blueprint". */
		FString Class;
		/** For a Blueprint: short name of the native class its generated class derives from, when known. Empty otherwise. */
		FString ParentClass;
		/**
		 * The asset is a Blueprint of some kind (the registry has its GeneratedClass tag). Class alone does not say so in a game build: a
		 * widget Blueprint is listed as `WidgetBlueprint`, an editor class the game does not have (T-1390).
		 */
		bool bGeneratesClass = false;
	};

	/** Folder of experiment content: resolves in the editor and PIE with a warning, never for release (T-790). */
	extern LITHOS_API const TCHAR* const RawAssetPrefix;

	/** Where an asset reference gets its facts: which assets exist and what the aliases mean. */
	class LITHOS_API IAssetResolver
	{
	public:
		virtual ~IAssetResolver() = default;

		/** The asset in the package (`/Game/A/B`, no object name), or false when none exists. */
		virtual bool FindAsset(const FString& PackagePath, FAssetInfo& OutInfo) const = 0;

		/** What `@Set.Alias` stands for: a full path, or another `@Set.Alias`. `SetAndAlias` is `Set.Alias` without the at sign. */
		virtual bool FindAlias(const FString& SetAndAlias, FString& OutTarget) const = 0;
	};

	/** A hand-built index (tests, tools). */
	class LITHOS_API FAssetIndex : public IAssetResolver
	{
	public:
		void AddAsset(const FString& PackagePath, const FString& ClassName, const FString& ParentClass = FString(), bool bGeneratesClass = false);
		void AddAlias(const FString& SetAndAlias, const FString& Target);

		virtual bool FindAsset(const FString& PackagePath, FAssetInfo& OutInfo) const override;
		virtual bool FindAlias(const FString& SetAndAlias, FString& OutTarget) const override;

	private:
		TMap<FString, FAssetInfo> Assets;
		TMap<FString, FString> Aliases;
	};

	/** Resolves assets through the live Asset Registry (editor, PIE and cooked builds). No aliases are defined yet (T-784 feeds them). */
	LITHOS_API TSharedRef<const IAssetResolver> MakeAssetRegistryResolver();

	/** A class by short name ("StaticMesh", "Actor") or class path ("/Script/Engine.StaticMesh"), or null. Used for the `RockAssetClass` meta and index class names. */
	LITHOS_API const UClass* FindAssetClass(const FString& Name);

	/** What the field accepts. */
	struct FAssetRefConstraint
	{
		/** The class the asset must be an instance of, or null for any. */
		const UClass* RequiredClass = nullptr;
		/** The asset is a Blueprint and the ref names its generated class (`_C` is added). */
		bool bAsClass = false;
		/**
		 * The field's meta is not there to say what it takes (a game build has no property metadata, T-1390), so the asset does: a
		 * Blueprint, or a generated class (what the cooked Asset Registry lists for most Blueprints), becomes a class reference with `_C`,
		 * and a native class is accepted. The editor has checked the record against the meta, so nothing is lost here.
		 */
		bool bInferKind = false;
	};

	/** Result of ResolveAssetRef beyond the ref itself. */
	struct FAssetRefResult
	{
		/** The final path is below /Game/RAW: usable now, to be promoted before release. */
		bool bRaw = false;
	};

	/**
	 * Whether Text is a well-formed reference: a full path or `@Set.Alias`. On false OutError says what the two accepted forms are.
	 * No resolver is needed; this is the syntax only.
	 */
	LITHOS_API bool IsWellFormedAssetRef(const FString& Text, FString& OutError);

	/**
	 * Resolves Text to a ref: follows aliases (a cycle is refused), checks the form of every step, that the asset exists in Resolver
	 * and the class constraint. A null Resolver checks the form only and refuses an alias (there is nothing to look it up in).
	 * Returns false with OutError set (no file or line; the caller adds them).
	 */
	LITHOS_API bool ResolveAssetRef(const IAssetResolver* Resolver, const FString& Text, const FAssetRefConstraint& Constraint, FRockAssetRef& OutRef, FAssetRefResult& OutResult, FString& OutError);
}
