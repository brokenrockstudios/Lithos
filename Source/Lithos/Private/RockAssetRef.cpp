// Copyright Broken Rock Studios LLC. All Rights Reserved.

#include "RockAssetRef.h"

#include "AssetRegistry/AssetData.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Blueprint/BlueprintSupport.h"
#include "Engine/Blueprint.h"
#include "Misc/PackageName.h"
#include "UObject/UObjectGlobals.h"

namespace Lithos
{
	const TCHAR* const RawAssetPrefix = TEXT("/Game/RAW/");

	namespace RockAssetRefPrivate
	{
		bool IsNameChar(TCHAR C, bool bAllowDash)
		{
			return FChar::IsAlnum(C) || C == TEXT('_') || (bAllowDash && C == TEXT('-'));
		}

		bool IsName(const FString& Name, bool bAllowDash)
		{
			if (Name.IsEmpty())
			{
				return false;
			}
			for (const TCHAR C : Name)
			{
				if (!IsNameChar(C, bAllowDash))
				{
					return false;
				}
			}
			return true;
		}

		bool IsAlias(const FString& Text)
		{
			return Text.StartsWith(TEXT("@"));
		}

		/** Splits `/Game/A/B.Obj` into package `/Game/A/B` and object `Obj` (empty when the suffix is absent). Assumes IsWellFormedAssetRef. */
		void SplitPath(const FString& Path, FString& OutPackage, FString& OutObject)
		{
			int32 Dot = INDEX_NONE;
			if (Path.FindLastChar(TEXT('.'), Dot))
			{
				OutPackage = Path.Left(Dot);
				OutObject = Path.Mid(Dot + 1);
			}
			else
			{
				OutPackage = Path;
				OutObject.Reset();
			}
		}

		FString TrailingName(const FString& Value)
		{
			FString Name = Value;
			Name.TrimStartAndEndInline();
			while (Name.EndsWith(TEXT("'")) || Name.EndsWith(TEXT("\"")))
			{
				Name.LeftChopInline(1);
			}
			int32 Dot = INDEX_NONE;
			if (Name.FindLastChar(TEXT('.'), Dot))
			{
				Name = Name.Mid(Dot + 1);
			}
			return Name;
		}

		class FAssetRegistryResolver : public IAssetResolver
		{
		public:
			virtual bool FindAsset(const FString& PackagePath, FAssetInfo& OutInfo) const override
			{
				IAssetRegistry* Registry = IAssetRegistry::Get();
				if (!Registry)
				{
					return false;
				}
				TArray<FAssetData> Found;
				Registry->GetAssetsByPackageName(FName(*PackagePath), Found, false, true);
				if (Found.IsEmpty() && Registry->IsGathering())
				{
					// The editor scans the disk in the background while the records load (T-1433), so not found may only mean not read yet.
					Registry->WaitForPackage(PackagePath);
					Registry->GetAssetsByPackageName(FName(*PackagePath), Found, false, true);
				}
#if WITH_EDITOR
				if (Found.IsEmpty() && !Registry->IsSearchAllAssets())
				{
					// With -game or -server the editor binaries scan the disk after the records have loaded, and nothing is gathering until then (hq HQ-163).
					Registry->ScanSynchronous({}, { PackagePath }, UE::AssetRegistry::EScanFlags::IgnoreInvalidPathWarning);
					Registry->GetAssetsByPackageName(FName(*PackagePath), Found, false, true);
				}
#endif
				for (const FAssetData& Asset : Found)
				{
					const FString ClassName = Asset.AssetClassPath.GetAssetName().ToString();
					if (ClassName == TEXT("ObjectRedirector"))
					{
						continue;
					}
					OutInfo.Class = ClassName;
					OutInfo.bGeneratesClass = Asset.TagsAndValues.Contains(FBlueprintTags::GeneratedClassPath);
					FString Parent;
					if (Asset.GetTagValue(FName(TEXT("NativeParentClass")), Parent))
					{
						OutInfo.ParentClass = TrailingName(Parent);
					}
					return true;
				}
				return false;
			}

			virtual bool FindAlias(const FString& SetAndAlias, FString& OutTarget) const override
			{
				return false;
			}
		};
	}
	using namespace RockAssetRefPrivate;

	const UClass* FindAssetClass(const FString& Name)
	{
		if (Name.IsEmpty())
		{
			return nullptr;
		}
		if (Name.Contains(TEXT("/")))
		{
			return FindObject<UClass>(nullptr, *Name);
		}
		return FindFirstObject<UClass>(*Name, EFindFirstObjectOptions::NativeFirst);
	}

	void FAssetIndex::AddAsset(const FString& PackagePath, const FString& ClassName, const FString& ParentClass, bool bGeneratesClass)
	{
		FAssetInfo& Info = Assets.FindOrAdd(PackagePath);
		Info.Class = ClassName;
		Info.ParentClass = ParentClass;
		Info.bGeneratesClass = bGeneratesClass;
	}

	void FAssetIndex::AddAlias(const FString& SetAndAlias, const FString& Target)
	{
		Aliases.Add(SetAndAlias, Target);
	}

	bool FAssetIndex::FindAsset(const FString& PackagePath, FAssetInfo& OutInfo) const
	{
		if (const FAssetInfo* Found = Assets.Find(PackagePath))
		{
			OutInfo = *Found;
			return true;
		}
		return false;
	}

	bool FAssetIndex::FindAlias(const FString& SetAndAlias, FString& OutTarget) const
	{
		if (const FString* Found = Aliases.Find(SetAndAlias))
		{
			OutTarget = *Found;
			return true;
		}
		return false;
	}

	TSharedRef<const IAssetResolver> MakeAssetRegistryResolver()
	{
		return MakeShared<FAssetRegistryResolver>();
	}

	bool IsWellFormedAssetRef(const FString& Text, FString& OutError)
	{
		static const TCHAR* const Forms = TEXT("expected a full package path (\"/Game/Folder/Asset\") or an alias (\"@Set.Alias\"); bare names and partial paths are not accepted");
		if (IsAlias(Text))
		{
			FString Set, Alias;
			if (!Text.Mid(1).Split(TEXT("."), &Set, &Alias) || !IsName(Set, false) || !IsName(Alias, false))
			{
				OutError = FString::Printf(TEXT("\"%s\" is not an alias; an alias is \"@Set.Alias\" (letters, digits and underscores)"), *Text);
				return false;
			}
			return true;
		}
		if (!Text.StartsWith(TEXT("/")))
		{
			OutError = FString::Printf(TEXT("\"%s\": %s"), *Text, Forms);
			return false;
		}
		FString Package, Object;
		SplitPath(Text, Package, Object);
		TArray<FString> Segments;
		Package.ParseIntoArray(Segments, TEXT("/"), false);
		// Segments[0] is empty (the leading slash); a path needs a mount point and an asset name.
		if (Segments.Num() < 3)
		{
			OutError = FString::Printf(TEXT("\"%s\": a path needs a mount point and an asset, like \"/Game/Asset\""), *Text);
			return false;
		}
		for (int32 i = 1; i < Segments.Num(); ++i)
		{
			if (!IsName(Segments[i], true))
			{
				OutError = FString::Printf(TEXT("\"%s\": \"%s\" is not a valid folder or asset name (letters, digits, underscores and dashes, no empty parts or trailing slash)"), *Text, *Segments[i]);
				return false;
			}
		}
		if (Text.Contains(TEXT("."), ESearchCase::CaseSensitive) )
		{
			if (Object.IsEmpty() || !IsName(Object, true))
			{
				OutError = FString::Printf(TEXT("\"%s\": the part after the dot must be an object name"), *Text);
				return false;
			}
			// A native class always names its object (`/Script/Engine.Engine` is the class Engine in the module Engine).
			if (Object == Segments.Last() && !Package.StartsWith(TEXT("/Script/")))
			{
				OutError = FString::Printf(TEXT("\"%s\": drop \".%s\"; the object name is written only when it differs from the package name"), *Text, *Object);
				return false;
			}
		}
		return true;
	}

	bool ResolveAssetRef(const IAssetResolver* Resolver, const FString& Text, const FAssetRefConstraint& Constraint, FRockAssetRef& OutRef, FAssetRefResult& OutResult, FString& OutError)
	{
		OutResult = FAssetRefResult();
		FString Current = Text;
		if (!IsWellFormedAssetRef(Current, OutError))
		{
			return false;
		}
		TArray<FString> Chain;
		while (IsAlias(Current))
		{
			const FString Key = Current.Mid(1);
			if (Chain.Contains(Key))
			{
				FString Path;
				for (const FString& Step : Chain)
				{
					Path += TEXT("@") + Step + TEXT(" -> ");
				}
				OutError = FString::Printf(TEXT("alias cycle: %s@%s"), *Path, *Key);
				return false;
			}
			Chain.Add(Key);
			if (!Resolver)
			{
				OutError = FString::Printf(TEXT("\"%s\" is an alias, but no asset index is available to look it up"), *Current);
				return false;
			}
			FString Target;
			if (!Resolver->FindAlias(Key, Target))
			{
				OutError = FString::Printf(TEXT("unknown alias \"%s\""), *Current);
				return false;
			}
			FString TargetError;
			if (!IsWellFormedAssetRef(Target, TargetError))
			{
				OutError = FString::Printf(TEXT("alias \"%s\" points at a bad reference: %s"), *Current, *TargetError);
				return false;
			}
			Current = Target;
		}

		FString Package, Object;
		SplitPath(Current, Package, Object);

		// A native class (T-1235): "/Script/Module.Class", only where the field takes a class. It is no asset, so the resolver is not asked;
		// the class is looked up in memory (native classes exist from module load on) whenever a resolver is given, like an asset's existence.
		if (Package.StartsWith(TEXT("/Script/")))
		{
			if (!Constraint.bAsClass && !Constraint.bInferKind)
			{
				OutError = FString::Printf(TEXT("\"%s\" names a native class; this field takes an asset"), *Current);
				return false;
			}
			if (Object.IsEmpty())
			{
				OutError = FString::Printf(TEXT("\"%s\": a native class is written \"/Script/Module.Class\""), *Current);
				return false;
			}
			if (Resolver)
			{
				const UClass* NativeClass = FindObject<UClass>(nullptr, *Current);
				if (!NativeClass)
				{
					OutError = FString::Printf(TEXT("no native class \"%s\""), *Current);
					return false;
				}
				if (Constraint.RequiredClass && !NativeClass->IsChildOf(Constraint.RequiredClass))
				{
					OutError = FString::Printf(TEXT("native class \"%s\" does not derive from %s"), *Current, *Constraint.RequiredClass->GetName());
					return false;
				}
			}
			OutRef.Path = FSoftObjectPath(Current);
			OutRef.Source = Text;
			return true;
		}

		bool bAsClass = Constraint.bAsClass;
		FAssetInfo Info;
		if (Resolver)
		{
			if (!Resolver->FindAsset(Package, Info))
			{
				OutError = FString::Printf(TEXT("no asset at \"%s\"%s"), *Package, IsAlias(Text) ? *FString::Printf(TEXT(" (named by \"%s\")"), *Text) : TEXT(""));
				return false;
			}
			if (Constraint.bInferKind)
			{
				// The cooked registry lists a Blueprint as its generated class (a UClass type) or, for a widget, as the Blueprint itself.
				const UClass* AssetClass = FindAssetClass(Info.Class);
				bAsClass |= Info.bGeneratesClass || (AssetClass && AssetClass->IsChildOf(UClass::StaticClass()));
			}
			if (Constraint.RequiredClass)
			{
				const UClass* AssetClass = FindAssetClass(Info.Class);
				if (!AssetClass)
				{
					OutError = FString::Printf(TEXT("\"%s\" is a %s, which is not a class known to the engine, so it cannot be checked against %s"), *Package, *Info.Class, *Constraint.RequiredClass->GetName());
					return false;
				}
				if (Constraint.bAsClass)
				{
					if (!AssetClass->IsChildOf(UBlueprint::StaticClass()))
					{
						OutError = FString::Printf(TEXT("\"%s\" is a %s, expected a Blueprint whose class derives from %s"), *Package, *Info.Class, *Constraint.RequiredClass->GetName());
						return false;
					}
					const UClass* Parent = FindAssetClass(Info.ParentClass);
					if (Parent && !Parent->IsChildOf(Constraint.RequiredClass))
					{
						OutError = FString::Printf(TEXT("Blueprint \"%s\" derives from %s, expected a class deriving from %s"), *Package, *Info.ParentClass, *Constraint.RequiredClass->GetName());
						return false;
					}
				}
				else if (!AssetClass->IsChildOf(Constraint.RequiredClass))
				{
					OutError = FString::Printf(TEXT("\"%s\" is a %s, expected a %s"), *Package, *Info.Class, *Constraint.RequiredClass->GetName());
					return false;
				}
			}
		}

		if (Object.IsEmpty())
		{
			Object = FPackageName::GetShortName(Package);
		}
		if (bAsClass)
		{
			Object += TEXT("_C");
		}
		OutRef.Path = FSoftObjectPath(Package + TEXT(".") + Object);
		OutRef.Source = Text;
		OutResult.bRaw = Package.StartsWith(RawAssetPrefix);
		return true;
	}
}
