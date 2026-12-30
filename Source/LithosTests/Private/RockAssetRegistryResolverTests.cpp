// Copyright Broken Rock Studios LLC. All Rights Reserved.

#include "RockAssetRef.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "CQTest.h"
#include "HAL/FileManager.h"
#include "Misc/Guid.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"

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

	TEST_METHOD(Blueprint_IsMarkedAsGeneratingAClass)
	{
		Lithos::FAssetInfo Info;
		ASSERT_THAT(IsTrue(Resolver->FindAsset(TEXT("/Engine/EngineSky/BP_Sky_Sphere"), Info)));
		ASSERT_THAT(IsTrue(Info.bGeneratesClass));
		ASSERT_THAT(IsTrue(Resolver->FindAsset(TEXT("/Engine/BasicShapes/Cube"), Info)));
		ASSERT_THAT(IsFalse(Info.bGeneratesClass));
	}

	TEST_METHOD(MissingPath_DoesNotResolve)
	{
		Lithos::FAssetInfo Info;
		ASSERT_THAT(IsFalse(Resolver->FindAsset(TEXT("/Engine/BasicShapes/DoesNotExist_T840"), Info)));
		ASSERT_THAT(IsFalse(Resolver->FindAsset(TEXT("/Game/DoesNotExist_T840/SM_Nothing"), Info)));
	}

#if WITH_EDITOR
	/**
	 * The records load while the editor is still scanning the disk (T-1433). A folder mounted a moment ago is in the same state: its asset
	 * is on disk and the registry hasn't read it yet.
	 */
	TEST_METHOD(AssetTheScanHasNotReachedYet_Resolves)
	{
		const FString Name = TEXT("LithosScan") + FGuid::NewGuid().ToString();
		const FString Folder = FPaths::ProjectSavedDir() / TEXT("Automation/LithosTest") / Name / TEXT("");
		const FString Root = TEXT("/") + Name + TEXT("/");
		const FString Original = FPaths::EngineContentDir() / TEXT("BasicShapes/Cube.uasset");
		ASSERT_THAT(AreEqual(static_cast<uint32>(COPY_OK), IFileManager::Get().Copy(*(Folder + TEXT("Cube.uasset")), *Original)));
		FPackageName::RegisterMountPoint(Root, Folder);
		ON_SCOPE_EXIT
		{
			FPackageName::UnRegisterMountPoint(Root, Folder);
			IFileManager::Get().DeleteDirectory(*Folder, false, true);
		};

		Lithos::FAssetInfo Info;
		ASSERT_THAT(IsTrue(Resolver->FindAsset(Root + TEXT("Cube"), Info)));
		ASSERT_THAT(IsTrue(Info.Class == TEXT("StaticMesh")));
		ASSERT_THAT(IsFalse(Resolver->FindAsset(Root + TEXT("DoesNotExist"), Info)));
	}
#endif

	TEST_METHOD(Aliases_AreNeverDefined)
	{
		FString Target;
		ASSERT_THAT(IsFalse(Resolver->FindAlias(TEXT("Set.Alias"), Target)));
	}
};

#endif
