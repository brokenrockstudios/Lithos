// Copyright Broken Rock Studios LLC. All Rights Reserved.

#include "RockAssetRef.h"
#include "LithosRegistry.h"
#include "LithosSchema.h"
#include "LithosTestTypes.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "CQTest.h"
#include "Engine/StaticMeshActor.h"

namespace RockAssetRefTestsPrivate
{
	const FName AssetGameRoot(TEXT("Game"));
	const FName AssetType(TEXT("Visual"));
}
using namespace RockAssetRefTestsPrivate;

/** FRockAssetRef (T-783): full path or `@Set.Alias`, resolved and class-checked over a hand-built index. */
TEST_CLASS(RockAssetRefTests, "BRS.Lithos.AssetRef")
{
	FLithosRegistry Registry;
	TSharedRef<Lithos::FAssetIndex> Index = MakeShared<Lithos::FAssetIndex>();

	BEFORE_EACH()
	{
		Index->AddAsset(TEXT("/Game/Weapons/Crossbow/SM_Bolt"), TEXT("StaticMesh"));
		Index->AddAsset(TEXT("/Game/Weapons/Crossbow/SK_Crossbow"), TEXT("SkeletalMesh"));
		Index->AddAsset(TEXT("/Game/RAW/Pack/SM_Raw"), TEXT("StaticMesh"));
		Index->AddAsset(TEXT("/Game/Proj/BP_Bolt"), TEXT("Blueprint"), TEXT("Actor"));
		Index->AddAsset(TEXT("/Game/Proj/BP_Comp"), TEXT("Blueprint"), TEXT("ActorComponent"));
		Index->AddAlias(TEXT("Crossbow.Bolt"), TEXT("/Game/Weapons/Crossbow/SM_Bolt"));
		Index->AddAlias(TEXT("Crossbow.Alias"), TEXT("@Crossbow.Bolt"));
		Index->AddAlias(TEXT("Loop.A"), TEXT("@Loop.B"));
		Index->AddAlias(TEXT("Loop.B"), TEXT("@Loop.A"));
		Index->AddAlias(TEXT("Bad.Short"), TEXT("SM_Bolt"));

		FLithosTypeDesc Desc;
		Desc.TypeName = AssetType;
		Desc.Struct = FLithosTestAssetDef::StaticStruct();
		Desc.Folder = TEXT("Visuals");
		FString Error;
		ASSERT_THAT(IsTrue(Registry.RegisterType(Desc, Error)));
		Registry.AddRoot(AssetGameRoot, 0);
		Registry.SetAssetResolver(Index);
	}

	void Add(const TCHAR* Text)
	{
		Registry.AddSource(AssetGameRoot, TEXT("Visuals/A.jsonc"), Text);
	}

	const FLithosTestAssetDef* Find() const
	{
		return Registry.FindDefinition<FLithosTestAssetDef>(FName(TEXT("A")));
	}

	bool HasError(const TCHAR* Substring) const
	{
		return Registry.GetErrors().ContainsByPredicate([Substring](const FLithosError& E) { return E.ToString().Contains(Substring); });
	}

	TEST_METHOD(FullPath_ResolvesAndAddsTheObjectName)
	{
		Add(TEXT(R"({ "Mesh": "/Game/Weapons/Crossbow/SM_Bolt", "Extras": ["/Game/Weapons/Crossbow/SM_Bolt"] })"));
		ASSERT_THAT(IsTrue(Registry.Build()));
		const FLithosTestAssetDef* A = Find();
		ASSERT_THAT(IsTrue(A != nullptr));
		ASSERT_THAT(IsTrue(A->Mesh.Path.ToString() == TEXT("/Game/Weapons/Crossbow/SM_Bolt.SM_Bolt")));
		ASSERT_THAT(IsTrue(A->Mesh.Source == TEXT("/Game/Weapons/Crossbow/SM_Bolt")));
		ASSERT_THAT(IsTrue(A->Extras.Num() == 1 && A->Extras[0].Path == A->Mesh.Path));
		ASSERT_THAT(IsTrue(A->Any.IsNull()));
	}

	TEST_METHOD(Alias_ResolvesAndFollowsAliasesOfAliases)
	{
		Add(TEXT(R"({ "Mesh": "@Crossbow.Bolt", "Extras": ["@Crossbow.Alias"] })"));
		ASSERT_THAT(IsTrue(Registry.Build()));
		const FLithosTestAssetDef* A = Find();
		ASSERT_THAT(IsTrue(A != nullptr));
		ASSERT_THAT(IsTrue(A->Mesh.Path.ToString() == TEXT("/Game/Weapons/Crossbow/SM_Bolt.SM_Bolt")));
		ASSERT_THAT(IsTrue(A->Extras[0].Path == A->Mesh.Path));
		ASSERT_THAT(IsTrue(A->Extras[0].Source == TEXT("@Crossbow.Alias")));
	}

	TEST_METHOD(ShortForms_AreRefused)
	{
		Add(TEXT(R"({ "Mesh": "SM_Bolt", "Extras": ["Weapons/Crossbow/SM_Bolt", "/Game", "/Game/Weapons/", "@Nope", "@A.b.c"], "Any": "" })"));
		ASSERT_THAT(IsFalse(Registry.Build()));
		ASSERT_THAT(IsTrue(HasError(TEXT("Mesh: \"SM_Bolt\": expected a full package path"))));
		ASSERT_THAT(IsTrue(HasError(TEXT("Extras[0]: \"Weapons/Crossbow/SM_Bolt\": expected a full package path"))));
		ASSERT_THAT(IsTrue(HasError(TEXT("Extras[1]: \"/Game\": a path needs a mount point and an asset"))));
		ASSERT_THAT(IsTrue(HasError(TEXT("Extras[2]"))));
		ASSERT_THAT(IsTrue(HasError(TEXT("Extras[3]: \"@Nope\" is not an alias"))));
		ASSERT_THAT(IsTrue(HasError(TEXT("Extras[4]: \"@A.b.c\" is not an alias"))));
		ASSERT_THAT(IsTrue(HasError(TEXT("Any: \"\""))));
		ASSERT_THAT(IsTrue(Find() == nullptr));
	}

	TEST_METHOD(RedundantObjectName_IsRefusedAndADifferentOneIsKept)
	{
		Add(TEXT(R"({ "Mesh": "/Game/Weapons/Crossbow/SM_Bolt.SM_Bolt" })"));
		ASSERT_THAT(IsFalse(Registry.Build()));
		ASSERT_THAT(IsTrue(HasError(TEXT("drop \".SM_Bolt\""))));

		FLithosRegistry Other;
		FLithosTypeDesc Desc;
		Desc.TypeName = AssetType;
		Desc.Struct = FLithosTestAssetDef::StaticStruct();
		Desc.Folder = TEXT("Visuals");
		FString Error;
		ASSERT_THAT(IsTrue(Other.RegisterType(Desc, Error)));
		Other.AddRoot(AssetGameRoot, 0);
		Other.SetAssetResolver(Index);
		Other.AddSource(AssetGameRoot, TEXT("Visuals/A.jsonc"), TEXT(R"({ "Any": "/Game/Weapons/Crossbow/SM_Bolt.Inner" })"));
		ASSERT_THAT(IsTrue(Other.Build()));
		ASSERT_THAT(IsTrue(Other.FindDefinition<FLithosTestAssetDef>(FName(TEXT("A")))->Any.Path.ToString() == TEXT("/Game/Weapons/Crossbow/SM_Bolt.Inner")));
	}

	TEST_METHOD(RawPath_ResolvesWithAWarning)
	{
		TestRunner->AddExpectedMessagePlain(TEXT("experiment, promote before release"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
		Add(TEXT(R"({ "Mesh": "/Game/RAW/Pack/SM_Raw" })"));
		ASSERT_THAT(IsTrue(Registry.Build()));
		ASSERT_THAT(IsTrue(Find()->Mesh.Path.ToString() == TEXT("/Game/RAW/Pack/SM_Raw.SM_Raw")));
	}

	TEST_METHOD(MissingAsset_NamesThePathFileAndLine)
	{
		Add(TEXT("{\n  \"Extras\": [\n    \"/Game/Weapons/Crossbow/SM_Gone\"\n  ]\n}"));
		ASSERT_THAT(IsFalse(Registry.Build()));
		ASSERT_THAT(IsTrue(HasError(TEXT("no asset at \"/Game/Weapons/Crossbow/SM_Gone\""))));
		const FLithosError* Error = Registry.GetErrors().FindByPredicate([](const FLithosError& E) { return E.Message.Contains(TEXT("SM_Gone")); });
		ASSERT_THAT(IsTrue(Error != nullptr));
		ASSERT_THAT(IsTrue(Error->Line == 3));
		ASSERT_THAT(IsTrue(Error->Message.StartsWith(TEXT("Extras[0]"))));
	}

	TEST_METHOD(UnknownAlias_IsAnError)
	{
		Add(TEXT(R"({ "Mesh": "@Crossbow.Missing" })"));
		ASSERT_THAT(IsFalse(Registry.Build()));
		ASSERT_THAT(IsTrue(HasError(TEXT("unknown alias \"@Crossbow.Missing\""))));
	}

	TEST_METHOD(AliasPointingAtAShortForm_IsRefused)
	{
		Add(TEXT(R"({ "Mesh": "@Bad.Short" })"));
		ASSERT_THAT(IsFalse(Registry.Build()));
		ASSERT_THAT(IsTrue(HasError(TEXT("alias \"@Bad.Short\" points at a bad reference"))));
	}

	TEST_METHOD(WrongClass_IsRefusedNamingBothClasses)
	{
		Add(TEXT(R"({ "Mesh": "/Game/Weapons/Crossbow/SK_Crossbow" })"));
		ASSERT_THAT(IsFalse(Registry.Build()));
		ASSERT_THAT(IsTrue(HasError(TEXT("\"/Game/Weapons/Crossbow/SK_Crossbow\" is a SkeletalMesh, expected a StaticMesh"))));
	}

	TEST_METHOD(AnyClass_AcceptsEveryAsset)
	{
		Add(TEXT(R"({ "Any": "/Game/Weapons/Crossbow/SK_Crossbow" })"));
		ASSERT_THAT(IsTrue(Registry.Build()));
	}

	TEST_METHOD(BlueprintClass_AddsTheGeneratedClassSuffix)
	{
		Add(TEXT(R"({ "ActorClass": "/Game/Proj/BP_Bolt" })"));
		ASSERT_THAT(IsTrue(Registry.Build()));
		ASSERT_THAT(IsTrue(Find()->ActorClass.Path.ToString() == TEXT("/Game/Proj/BP_Bolt.BP_Bolt_C")));
	}

	TEST_METHOD(BlueprintClass_RefusesAPlainAssetAndAWrongParent)
	{
		Add(TEXT(R"({ "ActorClass": "/Game/Weapons/Crossbow/SM_Bolt" })"));
		ASSERT_THAT(IsFalse(Registry.Build()));
		ASSERT_THAT(IsTrue(HasError(TEXT("is a StaticMesh, expected a Blueprint whose class derives from Actor"))));

		Registry.Clear();
		Add(TEXT(R"({ "ActorClass": "/Game/Proj/BP_Comp" })"));
		ASSERT_THAT(IsFalse(Registry.Build()));
		ASSERT_THAT(IsTrue(HasError(TEXT("derives from ActorComponent, expected a class deriving from Actor"))));
	}

	TEST_METHOD(NativeClass_ResolvesToTheClassWithoutTheSuffix)
	{
		Add(TEXT(R"({ "ActorClass": "/Script/Engine.StaticMeshActor" })"));
		ASSERT_THAT(IsTrue(Registry.Build()));
		ASSERT_THAT(IsTrue(Find()->ActorClass.Path.ToString() == TEXT("/Script/Engine.StaticMeshActor")));
		ASSERT_THAT(IsTrue(Find()->ActorClass.Source == TEXT("/Script/Engine.StaticMeshActor")));
		ASSERT_THAT(IsTrue(Find()->ActorClass.ToSoftClassPtr<AActor>().Get() == AStaticMeshActor::StaticClass()));
	}

	TEST_METHOD(NativeClass_UnknownOrWrongBase_IsRefused)
	{
		Add(TEXT(R"({ "ActorClass": "/Script/Engine.NoSuchClassAnywhere" })"));
		ASSERT_THAT(IsFalse(Registry.Build()));
		ASSERT_THAT(IsTrue(HasError(TEXT("no native class \"/Script/Engine.NoSuchClassAnywhere\""))));

		Registry.Clear();
		Add(TEXT(R"({ "ActorClass": "/Script/Engine.ActorComponent" })"));
		ASSERT_THAT(IsFalse(Registry.Build()));
		ASSERT_THAT(IsTrue(HasError(TEXT("native class \"/Script/Engine.ActorComponent\" does not derive from Actor"))));

		// A class named like its module is not refused as a redundant object name; it fails on its base instead.
		Registry.Clear();
		Add(TEXT(R"({ "ActorClass": "/Script/Engine.Engine" })"));
		ASSERT_THAT(IsFalse(Registry.Build()));
		ASSERT_THAT(IsTrue(HasError(TEXT("native class \"/Script/Engine.Engine\" does not derive from Actor"))));
	}

	TEST_METHOD(NativeClass_InAnAssetFieldOrWithoutAClassName_IsRefused)
	{
		Add(TEXT(R"({ "Mesh": "/Script/Engine.StaticMesh" })"));
		ASSERT_THAT(IsFalse(Registry.Build()));
		ASSERT_THAT(IsTrue(HasError(TEXT("\"/Script/Engine.StaticMesh\" names a native class; this field takes an asset"))));

		Registry.Clear();
		Add(TEXT(R"({ "ActorClass": "/Script/Engine" })"));
		ASSERT_THAT(IsFalse(Registry.Build()));
		ASSERT_THAT(IsTrue(HasError(TEXT("a native class is written \"/Script/Module.Class\""))));
	}

	/** A game build has no field metadata, so the asset itself says whether the ref is a class (T-1390). */
	TEST_METHOD(InferKind_TakesClassesFromWhatTheRegistryLists)
	{
		// As the packaged game of 2026-12-23 listed them: the generated class, but a widget as its Blueprint, a class only the editor has.
		Index->AddAsset(TEXT("/Game/Proj/BP_Cooked"), TEXT("BlueprintGeneratedClass"));
		Index->AddAsset(TEXT("/Game/UI/W_Cooked"), TEXT("NoSuchBlueprintClassInAGame"), FString(), true);
		Lithos::FAssetRefConstraint Infer;
		Infer.bInferKind = true;
		FString Error;
		auto Resolve = [&](const TCHAR* Text, const Lithos::FAssetRefConstraint& Constraint)
		{
			FRockAssetRef Ref;
			Lithos::FAssetRefResult Result;
			Error.Reset();
			return Lithos::ResolveAssetRef(&*Index, Text, Constraint, Ref, Result, Error) ? Ref.Path.ToString() : FString(TEXT("refused"));
		};
		ASSERT_THAT(AreEqual(FString(TEXT("/Script/Engine.StaticMeshActor")), Resolve(TEXT("/Script/Engine.StaticMeshActor"), Infer)));
		ASSERT_THAT(AreEqual(FString(TEXT("/Game/Proj/BP_Cooked.BP_Cooked_C")), Resolve(TEXT("/Game/Proj/BP_Cooked"), Infer)));
		ASSERT_THAT(AreEqual(FString(TEXT("/Game/UI/W_Cooked.W_Cooked_C")), Resolve(TEXT("/Game/UI/W_Cooked"), Infer)));
		ASSERT_THAT(AreEqual(FString(TEXT("/Game/Weapons/Crossbow/SM_Bolt.SM_Bolt")), Resolve(TEXT("/Game/Weapons/Crossbow/SM_Bolt"), Infer)));

		ASSERT_THAT(AreEqual(FString(TEXT("refused")), Resolve(TEXT("/Script/Engine.NoSuchClassAnywhere"), Infer)));
		ASSERT_THAT(IsTrue(Error.Contains(TEXT("no native class"))));
		// Without the flag (the editor) nothing changes.
		ASSERT_THAT(AreEqual(FString(TEXT("refused")), Resolve(TEXT("/Script/Engine.StaticMeshActor"), Lithos::FAssetRefConstraint())));
		ASSERT_THAT(AreEqual(FString(TEXT("/Game/Proj/BP_Cooked.BP_Cooked")), Resolve(TEXT("/Game/Proj/BP_Cooked"), Lithos::FAssetRefConstraint())));
	}

	TEST_METHOD(AliasCycle_IsRefused)
	{
		Add(TEXT(R"({ "Mesh": "@Loop.A" })"));
		ASSERT_THAT(IsFalse(Registry.Build()));
		ASSERT_THAT(IsTrue(HasError(TEXT("alias cycle: @Loop.A -> @Loop.B -> @Loop.A"))));
	}

	TEST_METHOD(WithoutAResolver_FormIsCheckedAndAliasesAreRefused)
	{
		Registry.SetAssetResolver(nullptr);
		Add(TEXT(R"({ "Mesh": "/Game/Anywhere/SM_Nothing" })"));
		ASSERT_THAT(IsTrue(Registry.Build()));
		Registry.Clear();
		Add(TEXT(R"({ "Mesh": "@Crossbow.Bolt" })"));
		ASSERT_THAT(IsFalse(Registry.Build()));
		ASSERT_THAT(IsTrue(HasError(TEXT("no asset index is available"))));
	}

	TEST_METHOD(WrongJsonType_IsAnError)
	{
		Add(TEXT(R"({ "Mesh": 5 })"));
		ASSERT_THAT(IsFalse(Registry.Build()));
		ASSERT_THAT(IsTrue(HasError(TEXT("Mesh: expected string"))));
	}

	TEST_METHOD(Schema_DescribesTheFieldAndRejectsShortForms)
	{
		const FLithosTypeDesc& Desc = *Registry.FindType(AssetType);
		FRockJsonNode Schema;
		TArray<FLithosError> Errors;
		ASSERT_THAT(IsTrue(Lithos::ParseJsonc(Lithos::BuildSchemaText(Desc), TEXT("schema"), Schema, Errors)));
		const FString Text = Lithos::BuildSchemaText(Desc);
		ASSERT_THAT(IsTrue(Text.Contains(TEXT("The mesh to show."))));
		ASSERT_THAT(IsTrue(Text.Contains(TEXT("Must be a StaticMesh."))));
		ASSERT_THAT(IsTrue(Text.Contains(TEXT("Must be a Blueprint deriving from Actor."))));
		ASSERT_THAT(IsTrue(Text.Contains(TEXT("A native class works too: \\\"/Script/Module.Class\\\"."))));

		auto Problems = [&Schema](const TCHAR* Json)
		{
			FRockJsonNode Value;
			TArray<FLithosError> ParseErrors;
			ensure(Lithos::ParseJsonc(Json, TEXT("record"), Value, ParseErrors));
			TArray<FLithosError> Found;
			Lithos::ValidateAgainstSchema(Schema, Value, Found);
			return Found.Num();
		};
		ASSERT_THAT(IsTrue(Problems(TEXT(R"({ "Mesh": "/Game/A/B", "Extras": ["@Set.Alias", "/Game/A/B.Inner"] })")) == 0));
		ASSERT_THAT(IsTrue(Problems(TEXT(R"({ "ActorClass": "/Script/Engine.StaticMeshActor" })")) == 0));
		ASSERT_THAT(IsTrue(Problems(TEXT(R"({ "Mesh": "SM_Bolt" })")) == 1));
		ASSERT_THAT(IsTrue(Problems(TEXT(R"({ "Extras": ["Weapons/SM_Bolt"] })")) == 1));
	}
};

#endif
