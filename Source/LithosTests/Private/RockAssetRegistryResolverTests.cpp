// Copyright Broken Rock Studios LLC. All Rights Reserved.

#include "RockAssetRef.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "CQTest.h"

/** Lithos::MakeAssetRegistryResolver (T-840) against the real Asset Registry; T-783 covers resolution over a hand-built index. */
TEST_CLASS(RockAssetRegistryResolverTests, "BRS.Lithos.AssetRegistryResolver")
{
	TSharedPtr<const Lithos::IAssetResolver> Resolver;

	BEFORE_EACH()
	{
		IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
		Registry.SearchAllAssets(true);
		Registry.WaitForCompletion();
		Resolver = Lithos::MakeAssetRegistryResolver();
	}

	TEST_METHOD(KnownEngineAsset_ResolvesWithItsClass)
	{
		Lithos::FAssetInfo Info;
		ASSERT_THAT(IsTrue(Resolver->FindAsset(TEXT("/Engine/BasicShapes/Cube"), Info)));
		ASSERT_THAT(IsTrue(Info.Class == TEXT("StaticMesh")));
	}

	TEST_METHOD(MissingPath_DoesNotResolve)
	{
		Lithos::FAssetInfo Info;
		ASSERT_THAT(IsFalse(Resolver->FindAsset(TEXT("/Engine/BasicShapes/DoesNotExist_T840"), Info)));
		ASSERT_THAT(IsFalse(Resolver->FindAsset(TEXT("/Game/DoesNotExist_T840/SM_Nothing"), Info)));
	}

	TEST_METHOD(Aliases_AreNeverDefined)
	{
		FString Target;
		ASSERT_THAT(IsFalse(Resolver->FindAlias(TEXT("Set.Alias"), Target)));
	}
};

#endif
