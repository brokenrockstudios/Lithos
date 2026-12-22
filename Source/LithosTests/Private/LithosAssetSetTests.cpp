// Copyright Broken Rock Studios LLC. All Rights Reserved.

#include "LithosAssetSet.h"
#include "LithosExample.h"
#include "LithosRegistry.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "CQTest.h"

/** Asset-set records (T-784): built over a hand-built index and read back as typed definitions. The catalog bridge is tested in Skybrook.Assets.AssetSetBridge (T-1055). */
TEST_CLASS(LithosAssetSetTests, "BRS.Lithos.AssetSet")
{
	FLithosRegistry Registry;
	TSharedRef<Lithos::FAssetIndex> Index = MakeShared<Lithos::FAssetIndex>();

	BEFORE_EACH()
	{
		Index->AddAsset(TEXT("/Engine/BasicShapes/Cube"), TEXT("StaticMesh"));
		Index->AddAsset(TEXT("/Engine/BasicShapes/Sphere"), TEXT("StaticMesh"));
		FString Error;
		ASSERT_THAT(IsTrue(Lithos::RegisterBuiltInTypes(Registry, Error)));
		Registry.AddRoot(TEXT("Game"), 0);
		Registry.SetAssetResolver(Index);
	}

	void Add(const TCHAR* SetName, const TCHAR* Text)
	{
		Registry.AddSource(TEXT("Game"), FString::Printf(TEXT("AssetSets/%s.jsonc"), SetName), Text);
	}

	const FRockAssetSetDefinition* Find(const TCHAR* SetName) const
	{
		return Registry.FindDefinition<FRockAssetSetDefinition>(Lithos::AssetSetTypeName, FName(SetName));
	}

	TEST_METHOD(Record_FlagsAndEntries_ReadBack)
	{
		Add(TEXT("Shapes"), TEXT(R"({ "bPreload": true, "bLoadWholeGroup": true, "Assets": [ { "Alias": "Cube", "Asset": "/Engine/BasicShapes/Cube" }, { "Alias": "Sphere", "Asset": "/Engine/BasicShapes/Sphere" } ] })"));
		ASSERT_THAT(IsTrue(Registry.Build()));

		const FRockAssetSetDefinition* Set = Find(TEXT("Shapes"));

		ASSERT_THAT(IsTrue(Set != nullptr));
		ASSERT_THAT(IsTrue(Set->bPreload && Set->bLoadWholeGroup));
		ASSERT_THAT(AreEqual(2, Set->Assets.Num()));
		ASSERT_THAT(IsTrue(Set->Assets[0].Alias == FName(TEXT("Cube"))));
	}

	TEST_METHOD(Record_AliasOfAnotherSet_IsResolvedToTheFinalPath)
	{
		Index->AddAlias(TEXT("Base.Cube"), TEXT("/Engine/BasicShapes/Cube"));
		Add(TEXT("Mine"), TEXT(R"({ "Assets": [ { "Alias": "Box", "Asset": "@Base.Cube" } ] })"));
		ASSERT_THAT(IsTrue(Registry.Build()));

		const FRockAssetSetDefinition* Set = Find(TEXT("Mine"));

		ASSERT_THAT(IsTrue(Set != nullptr));
		ASSERT_THAT(AreEqual(1, Set->Assets.Num()));
		ASSERT_THAT(IsTrue(Set->Assets[0].Asset.Path == FSoftObjectPath(TEXT("/Engine/BasicShapes/Cube.Cube"))));
	}

	TEST_METHOD(Record_UnknownAsset_IsABuildErrorAndHasNoDefinition)
	{
		Add(TEXT("Shapes"), TEXT(R"({ "Assets": [ { "Alias": "Gone", "Asset": "/Engine/BasicShapes/Missing" } ] })"));

		ASSERT_THAT(IsFalse(Registry.Build()));
		ASSERT_THAT(IsTrue(Find(TEXT("Shapes")) == nullptr));
	}
};

#endif // WITH_DEV_AUTOMATION_TESTS
