// Copyright Broken Rock Studios LLC. All Rights Reserved.

#include "LithosRegistry.h"
#include "LithosTestTypes.h"

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
#include "CQTest.h"
#include "LithosCook.h"

/** Which packages the records add to a cook (T-785), over a hand-built asset index. */
TEST_CLASS(LithosCookTests, "BRS.Lithos.Cook")
{
	FLithosRegistry Registry;
	TSharedRef<Lithos::FAssetIndex> Index = MakeShared<Lithos::FAssetIndex>();

	BEFORE_EACH()
	{
		for (const TCHAR* Name : { TEXT("A"), TEXT("B"), TEXT("C"), TEXT("D"), TEXT("E") })
		{
			Index->AddAsset(FString(TEXT("/Game/Cook/SM_")) + Name, TEXT("StaticMesh"));
		}
		Index->AddAsset(TEXT("/Game/RAW/Pack/SM_Raw"), TEXT("StaticMesh"));
		Index->AddAsset(TEXT("/Game/Cook/BP_Thing"), TEXT("Blueprint"), TEXT("Actor"));
		Index->AddAlias(TEXT("Cook.B"), TEXT("/Game/Cook/SM_B"));

		FLithosTypeDesc Desc;
		Desc.TypeName = TEXT("Cook");
		Desc.Struct = FLithosTestCookDef::StaticStruct();
		Desc.Folder = TEXT("Cooks");
		FString Error;
		ASSERT_THAT(IsTrue(Registry.RegisterType(Desc, Error)));
		Registry.AddRoot(TEXT("Game"), 0);
		Registry.SetAssetResolver(Index);
	}

	void Add(const TCHAR* ID, const TCHAR* Text)
	{
		Registry.AddSource(TEXT("Game"), FString::Printf(TEXT("Cooks/%s.jsonc"), ID), Text);
	}

	FString Packages() const
	{
		return FString::JoinBy(LithosEditor::CollectCookPackages(Registry), TEXT(" "), [](FName Name) { return Name.ToString(); });
	}

	TEST_METHOD(References_AreFoundWhereverARecordCanHoldOne)
	{
		Add(TEXT("One"), TEXT(R"({
			"Assets": { "Mesh": "/Game/Cook/SM_A", "Extras": ["@Cook.B"], "ActorClass": "/Game/Cook/BP_Thing" },
			"ByName": { "Left": "/Game/Cook/SM_C" },
			"Entries": [ { "Type": "Asset", "Asset": "/Game/Cook/SM_D" } ]
		})"));
		ASSERT_THAT(IsTrue(Registry.Build()));
		ASSERT_THAT(AreEqual(FString(TEXT("/Game/Cook/BP_Thing /Game/Cook/SM_A /Game/Cook/SM_B /Game/Cook/SM_C /Game/Cook/SM_D")), Packages()));
	}

	TEST_METHOD(SamePackageInTwoRecords_IsListedOnce)
	{
		Add(TEXT("One"), TEXT(R"({ "Assets": { "Mesh": "/Game/Cook/SM_A" } })"));
		Add(TEXT("Two"), TEXT(R"({ "Assets": { "Mesh": "/Game/Cook/SM_E", "Any": "/Game/Cook/SM_A" } })"));
		ASSERT_THAT(IsTrue(Registry.Build()));
		ASSERT_THAT(AreEqual(FString(TEXT("/Game/Cook/SM_A /Game/Cook/SM_E")), Packages()));
	}

	TEST_METHOD(RawAssetsNativeClassesAndEmptyReferences_AreLeftOut)
	{
		TestRunner->AddExpectedMessagePlain(TEXT("experiment, promote before release"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
		Add(TEXT("One"), TEXT(R"({ "Assets": { "Mesh": "/Game/RAW/Pack/SM_Raw", "ActorClass": "/Script/Engine.StaticMeshActor" } })"));
		ASSERT_THAT(IsTrue(Registry.Build()));
		ASSERT_THAT(AreEqual(FString(), Packages()));
	}

	TEST_METHOD(BrokenRecord_AddsNothingAndLeavesTheOthers)
	{
		Add(TEXT("Bad"), TEXT(R"({ "Assets": { "Mesh": "/Game/Cook/SM_A", "Any": "/Game/Cook/SM_Gone" } })"));
		Add(TEXT("Good"), TEXT(R"({ "Assets": { "Mesh": "/Game/Cook/SM_B" } })"));
		ASSERT_THAT(IsFalse(Registry.Build()));
		ASSERT_THAT(AreEqual(FString(TEXT("/Game/Cook/SM_B")), Packages()));
	}
};

#endif
