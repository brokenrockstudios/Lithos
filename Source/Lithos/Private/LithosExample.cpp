// Copyright Broken Rock Studios LLC. All Rights Reserved.

#include "LithosExample.h"

#include "LithosAssetSet.h"
#include "LithosRegistry.h"
#include "LithosTypeRegistrar.h"

UE_DEFINE_GAMEPLAY_TAG_COMMENT(TAG_Lithos_Example_Kind_Plain, "Lithos.Example.Kind.Plain", "Example record kind: the plain one");
UE_DEFINE_GAMEPLAY_TAG_COMMENT(TAG_Lithos_Example_Kind_Fancy, "Lithos.Example.Kind.Fancy", "Example record kind: the fancy one");

namespace Lithos
{
	const FName ExampleTypeName(TEXT("Example"));

	namespace LithosExamplePrivate
	{
		void DescribeExample(const void* Definition, FString& OutName, FString& OutDetail)
		{
			const FLithosExampleDefinition& Example = *static_cast<const FLithosExampleDefinition*>(Definition);
			OutDetail = FString::Printf(TEXT("Speed %g, %s, %d entries"), Example.Speed, *StaticEnum<ELithosExampleMode>()->GetNameStringByValue(static_cast<int64>(Example.Mode)), Example.Entries.Num());
		}

		void DescribeAssetSet(const void* Definition, FString& OutName, FString& OutDetail)
		{
			const FRockAssetSetDefinition& Set = *static_cast<const FRockAssetSetDefinition*>(Definition);
			OutDetail = FString::Printf(TEXT("%d assets%s%s"), Set.Assets.Num(), Set.bPreload ? TEXT(", preload") : TEXT(""), Set.bLoadWholeGroup ? TEXT(", whole group") : TEXT(""));
		}
	}

	bool RegisterBuiltInTypes(FLithosRegistry& Registry, FString& OutError)
	{
		FLithosTypeDesc Desc;
		Desc.TypeName = ExampleTypeName;
		Desc.Struct = FLithosExampleDefinition::StaticStruct();
		Desc.Folder = TEXT("Examples");
		Desc.TextFields = { FName("DisplayName"), FName("Description"), FName("Tooltip") };
		Desc.Describe = &LithosExamplePrivate::DescribeExample;
		if (!Registry.RegisterType(Desc, OutError))
		{
			return false;
		}

		FLithosTypeDesc AssetSet;
		AssetSet.TypeName = AssetSetTypeName;
		AssetSet.Struct = FRockAssetSetDefinition::StaticStruct();
		AssetSet.Folder = TEXT("AssetSets");
		AssetSet.Describe = &LithosExamplePrivate::DescribeAssetSet;
		return Registry.RegisterType(AssetSet, OutError);
	}

	// The game registry gets these through FLithosModule's sync; RegisterBuiltInTypes stays for tests that build their own registry.
	LITHOS_DEFINE_TYPE(FLithosExampleDefinition, "Example", "Examples", "DisplayName,Description,Tooltip", nullptr, &LithosExamplePrivate::DescribeExample)
	LITHOS_DEFINE_TYPE(FRockAssetSetDefinition, "AssetSet", "AssetSets", "", nullptr, &LithosExamplePrivate::DescribeAssetSet)
}
