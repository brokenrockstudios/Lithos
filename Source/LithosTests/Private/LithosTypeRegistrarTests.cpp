// Copyright Broken Rock Studios LLC. All Rights Reserved.

#include "LithosExample.h"
#include "LithosRegistry.h"
#include "LithosTypeRegistrar.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "CQTest.h"

namespace LithosTypeRegistrarTestsPrivate
{
	Lithos::FSelfRegisteredType MakeTestType(const TCHAR* Name, const TCHAR* Folder)
	{
		Lithos::FSelfRegisteredType Type;
		Type.TypeName = Name;
		Type.Folder = Folder;
		Type.GetStruct = &FLithosExampleDefinition::StaticStruct;
		return Type;
	}
}

/** T-248: the static registrar and the sync that moves its types into a registry. */
TEST_CLASS(LithosTypeRegistrarTests, "BRS.Lithos.TypeRegistrar")
{
	FLithosRegistry Registry;
	TSet<FName> Owned;
	FString Error;

	TEST_METHOD(Sync_RegistersLiveTypes_AndIsIdempotent)
	{
		const Lithos::FTypeRegistrar Registrar(LithosTypeRegistrarTestsPrivate::MakeTestType(TEXT("RegistrarA"), TEXT("RegistrarAs")));
		Lithos::SyncSelfRegisteredTypes(Registry, Owned, Error);
		ASSERT_THAT(IsTrue(Registry.IsTypeRegistered(FName("RegistrarA"))));
		ASSERT_THAT(IsFalse(Lithos::SyncSelfRegisteredTypes(Registry, Owned, Error)));
		ASSERT_THAT(IsTrue(Error.IsEmpty()));
	}

	TEST_METHOD(Sync_RemovesTypeWhenItsRegistrarIsGone_AndReregistersOnReload)
	{
		{
			const Lithos::FTypeRegistrar Registrar(LithosTypeRegistrarTestsPrivate::MakeTestType(TEXT("RegistrarB"), TEXT("RegistrarBs")));
			Lithos::SyncSelfRegisteredTypes(Registry, Owned, Error);
			ASSERT_THAT(IsTrue(Registry.IsTypeRegistered(FName("RegistrarB"))));
		}
		ASSERT_THAT(IsTrue(Lithos::SyncSelfRegisteredTypes(Registry, Owned, Error)));
		ASSERT_THAT(IsFalse(Registry.IsTypeRegistered(FName("RegistrarB"))));

		// The module loads again: a second registrar for the same name registers without an "already registered" error.
		const Lithos::FTypeRegistrar Reloaded(LithosTypeRegistrarTestsPrivate::MakeTestType(TEXT("RegistrarB"), TEXT("RegistrarBs")));
		ASSERT_THAT(IsTrue(Lithos::SyncSelfRegisteredTypes(Registry, Owned, Error)));
		ASSERT_THAT(IsTrue(Registry.IsTypeRegistered(FName("RegistrarB"))));
		ASSERT_THAT(IsTrue(Error.IsEmpty()));
	}

	TEST_METHOD(Sync_LeavesHandRegisteredTypesAlone)
	{
		ASSERT_THAT(IsTrue(Lithos::RegisterBuiltInTypes(Registry, Error)));
		// The Example and AssetSet registrars are alive too; the hand-registered copies win and are never removed.
		Lithos::SyncSelfRegisteredTypes(Registry, Owned, Error);
		ASSERT_THAT(IsTrue(Registry.IsTypeRegistered(Lithos::ExampleTypeName)));
		ASSERT_THAT(IsFalse(Owned.Contains(Lithos::ExampleTypeName)));
	}

	TEST_METHOD(ExampleAndAssetSet_SelfRegister)
	{
		Lithos::SyncSelfRegisteredTypes(Registry, Owned, Error);
		ASSERT_THAT(IsTrue(Registry.IsTypeRegistered(Lithos::ExampleTypeName)));
		ASSERT_THAT(IsTrue(Registry.IsTypeRegistered(FName("AssetSet"))));
		const FLithosTypeDesc* Desc = Registry.FindType(Lithos::ExampleTypeName);
		ASSERT_THAT(IsTrue(Desc != nullptr && Desc->Folder == TEXT("Examples") && Desc->TextFields.Num() == 3 && Desc->Describe));
	}
};

#endif
