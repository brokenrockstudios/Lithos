// Copyright Broken Rock Studios LLC. All Rights Reserved.

#include "LithosCook.h"

#include "LithosRegistry.h"
#include "Misc/PackageName.h"
#include "RockAssetRef.h"
#include "StructUtils/InstancedStruct.h"
#include "UObject/StructOnScope.h"
#include "UObject/UnrealType.h"

namespace LithosCookPrivate
{
	void CollectStruct(const UStruct* Struct, const void* Data, TSet<FName>& Out);

	void CollectValue(const FProperty* Property, const void* Value, TSet<FName>& Out)
	{
		if (const FArrayProperty* Array = CastField<FArrayProperty>(Property))
		{
			FScriptArrayHelper Helper(Array, Value);
			for (int32 i = 0; i < Helper.Num(); ++i)
			{
				CollectValue(Array->Inner, Helper.GetRawPtr(i), Out);
			}
		}
		else if (const FMapProperty* Map = CastField<FMapProperty>(Property))
		{
			// A record's map keys are names or strings, never references.
			FScriptMapHelper Helper(Map, Value);
			for (FScriptMapHelper::FIterator Pair(Helper); Pair; ++Pair)
			{
				CollectValue(Map->ValueProp, Helper.GetValuePtr(Pair), Out);
			}
		}
		else if (const FStructProperty* StructProperty = CastField<FStructProperty>(Property))
		{
			if (StructProperty->Struct == FRockAssetRef::StaticStruct())
			{
				const FString Package = static_cast<const FRockAssetRef*>(Value)->Path.GetLongPackageName();
				if (!Package.IsEmpty() && !FPackageName::IsScriptPackage(Package) && !Package.StartsWith(Lithos::RawAssetPrefix))
				{
					Out.Add(FName(*Package));
				}
			}
			else if (StructProperty->Struct == FInstancedStruct::StaticStruct())
			{
				const FInstancedStruct& Entry = *static_cast<const FInstancedStruct*>(Value);
				if (Entry.IsValid())
				{
					CollectStruct(Entry.GetScriptStruct(), Entry.GetMemory(), Out);
				}
			}
			else
			{
				CollectStruct(StructProperty->Struct, Value, Out);
			}
		}
	}

	void CollectStruct(const UStruct* Struct, const void* Data, TSet<FName>& Out)
	{
		for (TFieldIterator<FProperty> It(Struct); It; ++It)
		{
			CollectValue(*It, It->ContainerPtrToValuePtr<void>(Data), Out);
		}
	}
}

TArray<FName> LithosEditor::CollectCookPackages(const FLithosRegistry& Registry)
{
	TSet<FName> Packages;
	for (const FLithosKey& Key : Registry.GetRecordKeys())
	{
		if (const FStructOnScope* Definition = Registry.FindDefinitionScope(Key))
		{
			LithosCookPrivate::CollectStruct(Definition->GetStruct(), Definition->GetStructMemory(), Packages);
		}
	}
	TArray<FName> Out = Packages.Array();
	Out.Sort(FNameLexicalLess());
	return Out;
}
