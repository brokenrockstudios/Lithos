// Copyright Broken Rock Studios LLC. All Rights Reserved.

#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"
#include "LithosJson.h"
#include "LithosRegistry.h"
#include "LithosSchema.h"
#include "LithosTestTypes.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "CQTest.h"

namespace LithosInstancedTestsPrivate
{
	const FName InstancedRoot(TEXT("Game"));
	const FName InstancedType(TEXT("Instanced"));

	const FLithosTestEntry_Sound* FindSound(const FLithosTestInstancedDef& Def)
	{
		for (const FInstancedStruct& Entry : Def.Entries)
		{
			if (const FLithosTestEntry_Sound* Sound = Entry.GetPtr<FLithosTestEntry_Sound>())
			{
				return Sound;
			}
		}
		return nullptr;
	}

	const FLithosTestEntry_Light* FindLight(const FLithosTestInstancedDef& Def)
	{
		for (const FInstancedStruct& Entry : Def.Entries)
		{
			if (const FLithosTestEntry_Light* Light = Entry.GetPtr<FLithosTestEntry_Light>())
			{
				return Light;
			}
		}
		return nullptr;
	}
}

/** TArray<FInstancedStruct> members with a BaseStruct allow-list (T-985). */
TEST_CLASS(LithosInstancedTests, "BRS.Lithos.Instanced")
{
	FLithosRegistry Registry;

	BEFORE_EACH()
	{
		FLithosTypeDesc Desc;
		Desc.TypeName = LithosInstancedTestsPrivate::InstancedType;
		Desc.Struct = FLithosTestInstancedDef::StaticStruct();
		Desc.Folder = TEXT("Instanced");
		FString Error;
		check(Registry.RegisterType(Desc, Error));
		Registry.AddRoot(LithosInstancedTestsPrivate::InstancedRoot, 0);
	}

	void Add(const TCHAR* Path, const TCHAR* Text) { Registry.AddSource(LithosInstancedTestsPrivate::InstancedRoot, Path, Text); }

	const FLithosTestInstancedDef* Find(const TCHAR* ID) const { return Registry.FindDefinition<FLithosTestInstancedDef>(FName(ID)); }

	bool HasError(const TCHAR* Substring) const
	{
		return Registry.GetErrors().ContainsByPredicate([Substring](const FLithosError& E) { return E.ToString().Contains(Substring); });
	}

	TEST_METHOD(Parse_ShortAndFullTypeNames_FillTheEntries)
	{
		Add(TEXT("Instanced/A.jsonc"), TEXT(R"({ "Entries": [ { "Type": "Sound", "Volume": 0.5, "Cue": "Boom" }, { "Type": "LithosTestEntry_Light", "Intensity": 3 } ] })"));
		ASSERT_THAT(IsTrue(Registry.Build()));
		const FLithosTestInstancedDef* Def = Find(TEXT("A"));
		ASSERT_THAT(IsTrue(Def != nullptr));
		ASSERT_THAT(AreEqual(2, Def->Entries.Num()));
		const FLithosTestEntry_Sound* Sound = LithosInstancedTestsPrivate::FindSound(*Def);
		const FLithosTestEntry_Light* Light = LithosInstancedTestsPrivate::FindLight(*Def);
		ASSERT_THAT(IsTrue(Sound != nullptr && Light != nullptr));
		ASSERT_THAT(IsTrue(Sound->Volume == 0.5f));
		ASSERT_THAT(AreEqual(FString(TEXT("Boom")), Sound->Cue));
		ASSERT_THAT(IsTrue(Light->Intensity == 3.f));
	}

	TEST_METHOD(Parse_EntryFieldsUseTheSameRules_UnknownFieldAndWrongTypeAreErrors)
	{
		Add(TEXT("Instanced/A.jsonc"), TEXT(R"({ "Entries": [ { "Type": "Sound", "Loudness": 1 } ] })"));
		Add(TEXT("Instanced/B.jsonc"), TEXT(R"({ "Entries": [ { "Type": "Sound", "Volume": "loud" } ] })"));
		ASSERT_THAT(IsFalse(Registry.Build()));
		ASSERT_THAT(IsTrue(HasError(TEXT("Entries[0].Loudness: unknown field"))));
		ASSERT_THAT(IsTrue(HasError(TEXT("Entries[0].Volume: expected number"))));
		ASSERT_THAT(IsTrue(Find(TEXT("A")) == nullptr && Find(TEXT("B")) == nullptr));
	}

	TEST_METHOD(Choice_WithHardObjectPointer_IsNotOffered_OthersStayUsable)
	{
		// The type registered in BEFORE_EACH although a child of the base holds a TObjectPtr.
		Add(TEXT("Instanced/A.jsonc"), TEXT(R"({ "Entries": [ { "Type": "Sound", "Volume": 2 } ] })"));
		Add(TEXT("Instanced/B.jsonc"), TEXT(R"({ "Entries": [ { "Type": "Hard" } ] })"));
		ASSERT_THAT(IsFalse(Registry.Build()));
		ASSERT_THAT(IsTrue(Find(TEXT("A")) != nullptr));
		ASSERT_THAT(IsTrue(Find(TEXT("B")) == nullptr));
		ASSERT_THAT(IsTrue(HasError(TEXT("Entries[0].Type: LithosTestEntry_Hard.Thing: a ObjectProperty is not allowed"))));
	}

	TEST_METHOD(Parse_UnknownType_IsAnError)
	{
		Add(TEXT("Instanced/A.jsonc"), TEXT(R"({ "Entries": [ { "Type": "Nope" } ] })"));
		ASSERT_THAT(IsFalse(Registry.Build()));
		ASSERT_THAT(IsTrue(HasError(TEXT("Entries[0].Type: unknown struct \"Nope\""))));
	}

	TEST_METHOD(Parse_MissingType_IsAnError)
	{
		Add(TEXT("Instanced/A.jsonc"), TEXT(R"({ "Entries": [ { "Volume": 1 } ] })"));
		ASSERT_THAT(IsFalse(Registry.Build()));
		ASSERT_THAT(IsTrue(HasError(TEXT("needs a \"Type\""))));
	}

	TEST_METHOD(Parse_TypeOutsideBaseStruct_IsAnError)
	{
		Add(TEXT("Instanced/A.jsonc"), TEXT(R"({ "Entries": [ { "Type": "LithosTestStray", "Value": 1 } ] })"));
		ASSERT_THAT(IsFalse(Registry.Build()));
		ASSERT_THAT(IsTrue(HasError(TEXT("LithosTestStray is not a LithosTestEntry"))));
	}

	TEST_METHOD(Parse_SecondEntryOfOneType_IsAnError)
	{
		Add(TEXT("Instanced/A.jsonc"), TEXT(R"({ "Entries": [ { "Type": "Sound" }, { "Type": "Sound", "Volume": 2 } ] })"));
		ASSERT_THAT(IsFalse(Registry.Build()));
		ASSERT_THAT(IsTrue(HasError(TEXT("Entries[1].Type: a list holds one Sound at most"))));
	}

	TEST_METHOD(Parse_SameTypeWithDifferentNames_IsAllowed)
	{
		Add(TEXT("Instanced/A.jsonc"), TEXT(R"({ "Entries": [ { "Type": "Light", "Name": "Key", "Intensity": 2 }, { "Type": "Light", "Name": "Fill", "Intensity": 3 } ] })"));
		ASSERT_THAT(IsTrue(Registry.Build()));
		const FLithosTestInstancedDef* Def = Find(TEXT("A"));
		ASSERT_THAT(IsTrue(Def != nullptr));
		ASSERT_THAT(AreEqual(2, Def->Entries.Num()));
		ASSERT_THAT(IsTrue(Def->Entries[1].Get<FLithosTestEntry_Light>().Name == FName(TEXT("Fill"))));
	}

	TEST_METHOD(Parse_SameTypeAndSameName_IsAnError)
	{
		Add(TEXT("Instanced/A.jsonc"), TEXT(R"({ "Entries": [ { "Type": "Light", "Name": "Key" }, { "Type": "Light", "Name": "Key" } ] })"));
		ASSERT_THAT(IsFalse(Registry.Build()));
		ASSERT_THAT(IsTrue(HasError(TEXT("Entries[1].Type: a list holds one Light named \"Key\" at most"))));
	}

	TEST_METHOD(Merge_NamedEntriesMeetByTypeAndName)
	{
		Add(TEXT("Instanced/Base.jsonc"), TEXT(R"({ "Entries": [ { "Type": "Light", "Name": "Key", "Intensity": 2 }, { "Type": "Light", "Name": "Fill", "Intensity": 3 } ] })"));
		Add(TEXT("Instanced/Child.jsonc"), TEXT(R"({ "Extends": "Base", "Entries": [ { "Type": "Light", "Name": "Fill", "Intensity": 9 } ] })"));
		Add(TEXT("Instanced/Gone.jsonc"), TEXT(R"({ "Extends": "Base", "Entries": [ { "Type": "Light", "Name": "Fill", "$remove": true } ] })"));
		ASSERT_THAT(IsTrue(Registry.Build()));
		const FLithosTestInstancedDef* Def = Find(TEXT("Child"));
		ASSERT_THAT(IsTrue(Def != nullptr));
		ASSERT_THAT(AreEqual(2, Def->Entries.Num()));
		ASSERT_THAT(IsTrue(Def->Entries[0].Get<FLithosTestEntry_Light>().Name == FName(TEXT("Key"))));
		ASSERT_THAT(IsTrue(Def->Entries[0].Get<FLithosTestEntry_Light>().Intensity == 2.f));
		ASSERT_THAT(IsTrue(Def->Entries[1].Get<FLithosTestEntry_Light>().Name == FName(TEXT("Fill"))));
		ASSERT_THAT(IsTrue(Def->Entries[1].Get<FLithosTestEntry_Light>().Intensity == 9.f));
		const FLithosTestInstancedDef* Gone = Find(TEXT("Gone"));
		ASSERT_THAT(IsTrue(Gone != nullptr));
		ASSERT_THAT(AreEqual(1, Gone->Entries.Num()));
		ASSERT_THAT(IsTrue(Gone->Entries[0].Get<FLithosTestEntry_Light>().Name == FName(TEXT("Key"))));
	}

	TEST_METHOD(Patch_EditsOneNamedEntry_AndRemovesAnother)
	{
		Registry.AddRoot(TEXT("ModA"), Lithos::PriorityMod);
		Add(TEXT("Instanced/Base.jsonc"), TEXT(R"({ "Entries": [ { "Type": "Light", "Name": "Key", "Intensity": 2 }, { "Type": "Light", "Name": "Fill", "Intensity": 3 } ] })"));
		Registry.AddSource(TEXT("ModA"), TEXT("Instanced/Base.jsonc"), TEXT(R"({ "Patch": true, "Entries": [ { "Type": "Light", "Name": "Fill", "Intensity": 9 }, { "Type": "Light", "Name": "Key", "$remove": true } ] })"));
		ASSERT_THAT(IsTrue(Registry.Build()));
		const FLithosTestInstancedDef* Def = Find(TEXT("Base"));
		ASSERT_THAT(IsTrue(Def != nullptr));
		ASSERT_THAT(AreEqual(1, Def->Entries.Num()));
		ASSERT_THAT(IsTrue(Def->Entries[0].Get<FLithosTestEntry_Light>().Name == FName(TEXT("Fill"))));
		ASSERT_THAT(IsTrue(Def->Entries[0].Get<FLithosTestEntry_Light>().Intensity == 9.f));
	}

	TEST_METHOD(Parse_RemoveWithNothingToRemove_IsAnError)
	{
		Add(TEXT("Instanced/A.jsonc"), TEXT(R"({ "Entries": [ { "Type": "Sound", "$remove": true } ] })"));
		ASSERT_THAT(IsFalse(Registry.Build()));
		ASSERT_THAT(IsTrue(HasError(TEXT("nothing to remove"))));
	}

	/** A game build has no BaseStruct metadata (T-1390); a struct with only the LITHOS_LIST_BASE stands in for it here. */
	TEST_METHOD(DeclaredBaseWithoutMetadata_FindsShortNamesAndKeepsTheAllowList)
	{
		FLithosRegistry Local;
		FString Error;
		FLithosTypeDesc Desc;
		Desc.TypeName = TEXT("Declared");
		Desc.Struct = FLithosTestDeclaredListDef::StaticStruct();
		Desc.Folder = TEXT("Declared");
		ASSERT_THAT(IsTrue(Local.RegisterType(Desc, Error)));
		Local.AddRoot(LithosInstancedTestsPrivate::InstancedRoot, 0);
		Local.AddSource(LithosInstancedTestsPrivate::InstancedRoot, TEXT("Declared/A.jsonc"), TEXT(R"({ "Entries": [ { "Type": "Sound", "Volume": 0.5 } ] })"));
		ASSERT_THAT(IsTrue(Local.Build()));
		const FLithosTestDeclaredListDef* Def = Local.FindDefinition<FLithosTestDeclaredListDef>(FName(TEXT("A")));
		ASSERT_THAT(IsTrue(Def != nullptr && Def->Entries.Num() == 1 && Def->Entries[0].GetPtr<FLithosTestEntry_Sound>() != nullptr));

		Local.AddSource(LithosInstancedTestsPrivate::InstancedRoot, TEXT("Declared/B.jsonc"), TEXT(R"({ "Entries": [ { "Type": "LithosTestStray" } ] })"));
		ASSERT_THAT(IsFalse(Local.Build()));
		ASSERT_THAT(IsTrue(Local.GetErrors().ContainsByPredicate([](const FLithosError& E) { return E.Message.Contains(TEXT("LithosTestStray is not a LithosTestEntry")); })));
	}

	TEST_METHOD(Register_MetadataWithoutDeclaredBase_IsRefusedAndNamesTheLineToAdd)
	{
		FLithosRegistry Local;
		FString Error;
		FLithosTypeDesc Desc;
		Desc.TypeName = TEXT("Undeclared");
		Desc.Struct = FLithosTestUndeclaredListDef::StaticStruct();
		Desc.Folder = TEXT("Undeclared");
		ASSERT_THAT(IsFalse(Local.RegisterType(Desc, Error)));
		ASSERT_THAT(IsTrue(Error.Contains(TEXT("LITHOS_LIST_BASE(FLithosTestUndeclaredListDef, Entries, FLithosTestEntry)"))));
	}

	TEST_METHOD(Register_BareInstancedStructOrListWithoutBase_IsRefused)
	{
		FLithosRegistry Local;
		FString Error;
		FLithosTypeDesc Bare;
		Bare.TypeName = TEXT("Bare");
		Bare.Struct = FLithosTestBareInstancedDef::StaticStruct();
		Bare.Folder = TEXT("Bare");
		ASSERT_THAT(IsFalse(Local.RegisterType(Bare, Error)));
		ASSERT_THAT(IsTrue(Error.Contains(TEXT("only allowed in a TArray"))));
		FLithosTypeDesc NoBase;
		NoBase.TypeName = TEXT("NoBase");
		NoBase.Struct = FLithosTestNoBaseDef::StaticStruct();
		NoBase.Folder = TEXT("NoBase");
		ASSERT_THAT(IsFalse(Local.RegisterType(NoBase, Error)));
		ASSERT_THAT(IsTrue(Error.Contains(TEXT("BaseStruct"))));
	}

	TEST_METHOD(Merge_ChildEditsOneEntry_FieldByField)
	{
		Add(TEXT("Instanced/Base.jsonc"), TEXT(R"({ "Entries": [ { "Type": "Sound", "Volume": 0.5, "Cue": "Boom" }, { "Type": "Light", "Intensity": 3 } ] })"));
		Add(TEXT("Instanced/Child.jsonc"), TEXT(R"({ "Extends": "Base", "Entries": [ { "Type": "Sound", "Volume": 0.9 } ] })"));
		ASSERT_THAT(IsTrue(Registry.Build()));
		const FLithosTestInstancedDef* Def = Find(TEXT("Child"));
		ASSERT_THAT(IsTrue(Def != nullptr));
		ASSERT_THAT(AreEqual(2, Def->Entries.Num()));
		ASSERT_THAT(IsTrue(LithosInstancedTestsPrivate::FindSound(*Def)->Volume == 0.9f));
		ASSERT_THAT(AreEqual(FString(TEXT("Boom")), LithosInstancedTestsPrivate::FindSound(*Def)->Cue));
		ASSERT_THAT(IsTrue(LithosInstancedTestsPrivate::FindLight(*Def)->Intensity == 3.f));
		// The parent is untouched.
		ASSERT_THAT(IsTrue(LithosInstancedTestsPrivate::FindSound(*Find(TEXT("Base")))->Volume == 0.5f));
	}

	TEST_METHOD(Merge_ChildAddsOneEntry_AfterTheParentsOrder)
	{
		Add(TEXT("Instanced/Base.jsonc"), TEXT(R"({ "Entries": [ { "Type": "Sound", "Cue": "Boom" } ] })"));
		Add(TEXT("Instanced/Child.jsonc"), TEXT(R"({ "Extends": "Base", "Entries": [ { "Type": "Light", "Intensity": 2 } ] })"));
		ASSERT_THAT(IsTrue(Registry.Build()));
		const FLithosTestInstancedDef* Def = Find(TEXT("Child"));
		ASSERT_THAT(IsTrue(Def != nullptr));
		ASSERT_THAT(AreEqual(2, Def->Entries.Num()));
		ASSERT_THAT(IsTrue(Def->Entries[0].GetPtr<FLithosTestEntry_Sound>() != nullptr));
		ASSERT_THAT(IsTrue(Def->Entries[1].GetPtr<FLithosTestEntry_Light>() != nullptr));
	}

	TEST_METHOD(Merge_ChildRemovesOneEntry)
	{
		Add(TEXT("Instanced/Base.jsonc"), TEXT(R"({ "Entries": [ { "Type": "Sound", "Cue": "Boom" }, { "Type": "Light", "Intensity": 2 } ] })"));
		Add(TEXT("Instanced/Child.jsonc"), TEXT(R"({ "Extends": "Base", "Entries": [ { "Type": "Sound", "$remove": true } ] })"));
		ASSERT_THAT(IsTrue(Registry.Build()));
		const FLithosTestInstancedDef* Def = Find(TEXT("Child"));
		ASSERT_THAT(IsTrue(Def != nullptr));
		ASSERT_THAT(AreEqual(1, Def->Entries.Num()));
		ASSERT_THAT(IsTrue(LithosInstancedTestsPrivate::FindLight(*Def) != nullptr && LithosInstancedTestsPrivate::FindSound(*Def) == nullptr));
		ASSERT_THAT(AreEqual(2, Find(TEXT("Base"))->Entries.Num()));
	}

	TEST_METHOD(Merge_RemoveThenReAddInAGrandchild)
	{
		Add(TEXT("Instanced/Base.jsonc"), TEXT(R"({ "Entries": [ { "Type": "Sound", "Volume": 0.5, "Cue": "Boom" } ] })"));
		Add(TEXT("Instanced/Mid.jsonc"), TEXT(R"({ "Extends": "Base", "Entries": [ { "Type": "Sound", "$remove": true } ] })"));
		Add(TEXT("Instanced/Leaf.jsonc"), TEXT(R"({ "Extends": "Mid", "Entries": [ { "Type": "Sound", "Volume": 2 } ] })"));
		ASSERT_THAT(IsTrue(Registry.Build()));
		const FLithosTestInstancedDef* Def = Find(TEXT("Leaf"));
		ASSERT_THAT(IsTrue(Def != nullptr));
		ASSERT_THAT(AreEqual(1, Def->Entries.Num()));
		// A fresh entry, not the grandparent's: Cue is back to its default.
		ASSERT_THAT(IsTrue(LithosInstancedTestsPrivate::FindSound(*Def)->Volume == 2.f));
		ASSERT_THAT(AreEqual(FString(), LithosInstancedTestsPrivate::FindSound(*Def)->Cue));
	}

	TEST_METHOD(Merge_ShortAndFullNameMeetOneEntry)
	{
		Add(TEXT("Instanced/Base.jsonc"), TEXT(R"({ "Entries": [ { "Type": "Sound", "Cue": "Boom" } ] })"));
		Add(TEXT("Instanced/Child.jsonc"), TEXT(R"({ "Extends": "Base", "Entries": [ { "Type": "LithosTestEntry_Sound", "Volume": 4 } ] })"));
		ASSERT_THAT(IsTrue(Registry.Build()));
		const FLithosTestInstancedDef* Def = Find(TEXT("Child"));
		ASSERT_THAT(IsTrue(Def != nullptr));
		ASSERT_THAT(AreEqual(1, Def->Entries.Num()));
		ASSERT_THAT(AreEqual(FString(TEXT("Boom")), LithosInstancedTestsPrivate::FindSound(*Def)->Cue));
		ASSERT_THAT(IsTrue(LithosInstancedTestsPrivate::FindSound(*Def)->Volume == 4.f));
	}

	TEST_METHOD(Merge_ChildWithoutTheList_InheritsIt)
	{
		Add(TEXT("Instanced/Base.jsonc"), TEXT(R"({ "Entries": [ { "Type": "Sound", "Cue": "Boom" } ] })"));
		Add(TEXT("Instanced/Child.jsonc"), TEXT(R"({ "Extends": "Base", "Count": 5 })"));
		ASSERT_THAT(IsTrue(Registry.Build()));
		ASSERT_THAT(AreEqual(1, Find(TEXT("Child"))->Entries.Num()));
	}

	TEST_METHOD(Schema_OneBranchPerAllowedStruct_AndValidatesRecords)
	{
		const FLithosTypeDesc* Desc = Registry.FindType(LithosInstancedTestsPrivate::InstancedType);
		ASSERT_THAT(IsTrue(Desc != nullptr));
		FRockJsonNode Schema;
		TArray<FLithosError> Errors;
		ASSERT_THAT(IsTrue(Lithos::ParseJsonc(Lithos::BuildSchemaText(*Desc), TEXT("schema"), Schema, Errors)));
		const FRockJsonNode* Items = Schema.FindField(TEXT("properties"))->FindField(TEXT("Entries"))->FindField(TEXT("items"));
		ASSERT_THAT(IsTrue(Items != nullptr && Items->FindField(TEXT("oneOf")) != nullptr));
		// The base itself, Light and Sound; the stray struct is not listed.
		ASSERT_THAT(AreEqual(3, Items->FindField(TEXT("oneOf"))->Items.Num()));

		auto Check = [&Schema](const TCHAR* Text)
		{
			FRockJsonNode Record;
			TArray<FLithosError> ParseErrors;
			check(Lithos::ParseJsonc(Text, TEXT("record"), Record, ParseErrors));
			TArray<FLithosError> ValidateErrors;
			return Lithos::ValidateAgainstSchema(Schema, Record, ValidateErrors);
		};
		ASSERT_THAT(IsTrue(Check(TEXT(R"({ "Entries": [ { "Type": "Sound", "Volume": 0.5 }, { "Type": "Light", "Intensity": 1 }, { "Type": "Light", "$remove": true } ] })"))));
		ASSERT_THAT(IsFalse(Check(TEXT(R"({ "Entries": [ { "Type": "Stray", "Value": 1 } ] })"))));
		ASSERT_THAT(IsFalse(Check(TEXT(R"({ "Entries": [ { "Type": "Sound", "Loudness": 1 } ] })"))));
		ASSERT_THAT(IsFalse(Check(TEXT(R"({ "Entries": [ { "Type": "Sound", "Volume": "loud" } ] })"))));
		ASSERT_THAT(IsFalse(Check(TEXT(R"({ "Entries": [ { "Volume": 1 } ] })"))));
	}
};

namespace LithosBaseTestsPrivate
{
	const FName Root(TEXT("Game"));

	const FLithosTestBaseEntry_Gun* FindGun(const FLithosTestBaseHolderDef* Def)
	{
		for (const FInstancedStruct& Entry : Def->Entries)
		{
			if (const FLithosTestBaseEntry_Gun* Gun = Entry.GetPtr<FLithosTestBaseEntry_Gun>())
			{
				return Gun;
			}
		}
		return nullptr;
	}

	const FLithosTestBaseEntry_Frag* FindFrag(const FLithosTestBaseHolderDef* Def)
	{
		for (const FInstancedStruct& Entry : Def->Entries)
		{
			if (const FLithosTestBaseEntry_Frag* Frag = Entry.GetPtr<FLithosTestBaseEntry_Frag>())
			{
				return Frag;
			}
		}
		return nullptr;
	}
}

/**
 * `"Base": "<record ID>"` on an entry of an instanced list or on a struct member (T-1013). Gun stands in for the Weapon record type, Frag for
 * the ranged weapon fragment (which holds a Weapon member) and Holder for the item;
 * the type is named Weapon and sorts after Holder, so the item is reached first and its base must be merged on demand.
 */
TEST_CLASS(LithosBaseTests, "BRS.Lithos.Base")
{
	FLithosRegistry Registry;
	FString Directory;

	BEFORE_EACH()
	{
		FString Error;
		FLithosTypeDesc Holder;
		Holder.TypeName = TEXT("Holder");
		Holder.Struct = FLithosTestBaseHolderDef::StaticStruct();
		Holder.Folder = TEXT("Holders");
		check(Registry.RegisterType(Holder, Error));
		FLithosTypeDesc Weapon;
		Weapon.TypeName = TEXT("Weapon");
		Weapon.Struct = FLithosTestBaseEntry_Gun::StaticStruct();
		Weapon.Folder = TEXT("Weapons");
		check(Registry.RegisterType(Weapon, Error));
		FLithosTypeDesc Gadget;
		Gadget.TypeName = TEXT("Gadget");
		Gadget.Struct = FLithosTestOtherDef::StaticStruct();
		Gadget.Folder = TEXT("Gadgets");
		check(Registry.RegisterType(Gadget, Error));
		Registry.AddRoot(LithosBaseTestsPrivate::Root, 0);
	}

	AFTER_EACH()
	{
		if (!Directory.IsEmpty())
		{
			IFileManager::Get().DeleteDirectory(*Directory, false, true);
		}
	}

	void Add(const TCHAR* Path, const TCHAR* Text) { Registry.AddSource(LithosBaseTestsPrivate::Root, Path, Text); }

	const FLithosTestBaseHolderDef* Find(const TCHAR* ID) const { return Registry.FindDefinition<FLithosTestBaseHolderDef>(FName(ID)); }

	const FLithosTestBaseEntry_Gun* FindGunOf(const TCHAR* ID) const
	{
		const FLithosTestBaseHolderDef* Def = Find(ID);
		return Def ? LithosBaseTestsPrivate::FindGun(Def) : nullptr;
	}

	const FLithosTestBaseEntry_Frag* FindFragOf(const TCHAR* ID) const
	{
		const FLithosTestBaseHolderDef* Def = Find(ID);
		return Def ? LithosBaseTestsPrivate::FindFrag(Def) : nullptr;
	}

	const FLithosError* FindError(const TCHAR* Substring) const
	{
		return Registry.GetErrors().FindByPredicate([Substring](const FLithosError& E) { return E.ToString().Contains(Substring); });
	}

	void AddRifle()
	{
		Add(TEXT("Weapons/Rifle.jsonc"), TEXT(R"({ "Abstract": true, "Damage": 10, "Interval": 0.5, "Inner": { "A": 1 } })"));
	}

	TEST_METHOD(Layers_BaseThenTheParentsEntryThenTheOwnFields)
	{
		AddRifle();
		// Parent entry: no Base of its own, beats the base on Interval and Inner.A.
		Add(TEXT("Holders/Parent.jsonc"), TEXT(R"({ "Abstract": true, "Entries": [ { "Type": "Gun", "Interval": 0.3, "Inner": { "A": 2 } } ] })"));
		Add(TEXT("Holders/Child.jsonc"), TEXT(R"({ "Extends": "Parent", "Entries": [ { "Type": "Gun", "Base": "Rifle", "Inner": { "A": 3 } } ] })"));
		ASSERT_THAT(IsTrue(Registry.Build()));
		const FLithosTestBaseEntry_Gun* Gun = FindGunOf(TEXT("Child"));
		ASSERT_THAT(IsTrue(Gun != nullptr));
		ASSERT_THAT(IsNear(10.f, Gun->Damage, 0.001f)); // only the base writes it
		ASSERT_THAT(IsNear(0.3f, Gun->Interval, 0.001f)); // parent entry over base
		ASSERT_THAT(IsNear(3.f, Gun->Inner.A, 0.001f)); // own over parent over base
		ASSERT_THAT(AreEqual(1, Find(TEXT("Child"))->Entries.Num()));
	}

	TEST_METHOD(Base_WithoutAParentEntry_FillsTheEntryAndTheOwnFieldsWin)
	{
		AddRifle();
		Add(TEXT("Weapons/Heavy.jsonc"), TEXT(R"({ "Extends": "Rifle", "Damage": 30 })"));
		Add(TEXT("Holders/Plain.jsonc"), TEXT(R"({ "Entries": [ { "Type": "Gun", "Base": "Heavy", "Interval": 0.1 } ] })"));
		ASSERT_THAT(IsTrue(Registry.Build()));
		const FLithosTestBaseEntry_Gun* Gun = FindGunOf(TEXT("Plain"));
		ASSERT_THAT(IsTrue(Gun != nullptr));
		ASSERT_THAT(IsNear(30.f, Gun->Damage, 0.001f)); // the base record's own Extends is merged first
		ASSERT_THAT(IsNear(0.1f, Gun->Interval, 0.001f));
		ASSERT_THAT(IsNear(1.f, Gun->Inner.A, 0.001f));
		// The Base key does not survive into the record.
		ASSERT_THAT(IsFalse(Lithos::ToJsonText(Registry.FindRecord(FName("Holder"), FName("Plain"))->Merged).Contains(TEXT("Base"))));
	}

	TEST_METHOD(Base_InheritedThroughExtends_StaysInTheChildsEntry)
	{
		AddRifle();
		Add(TEXT("Holders/Parent.jsonc"), TEXT(R"({ "Entries": [ { "Type": "Gun", "Base": "Rifle", "Damage": 12 } ] })"));
		Add(TEXT("Holders/Child.jsonc"), TEXT(R"({ "Extends": "Parent", "Entries": [ { "Type": "Gun", "Interval": 0.2 } ] })"));
		ASSERT_THAT(IsTrue(Registry.Build()));
		const FLithosTestBaseEntry_Gun* Gun = FindGunOf(TEXT("Child"));
		ASSERT_THAT(IsTrue(Gun != nullptr));
		ASSERT_THAT(IsNear(12.f, Gun->Damage, 0.001f));
		ASSERT_THAT(IsNear(0.2f, Gun->Interval, 0.001f));
		ASSERT_THAT(IsNear(1.f, Gun->Inner.A, 0.001f));
	}

	TEST_METHOD(Base_UnknownID_IsAnErrorWithFileAndLine)
	{
		AddRifle();
		Add(TEXT("Holders/Bad.jsonc"), TEXT("{\n\t\"Entries\": [\n\t\t{ \"Type\": \"Gun\", \"Base\": \"Nope\" }\n\t]\n}"));
		Add(TEXT("Holders/Good.jsonc"), TEXT(R"({ "Entries": [ { "Type": "Gun", "Base": "Rifle" } ] })"));
		ASSERT_THAT(IsFalse(Registry.Build()));
		const FLithosError* Error = FindError(TEXT("Base \"Nope\", which does not exist in type Weapon"));
		ASSERT_THAT(IsTrue(Error != nullptr));
		ASSERT_THAT(IsTrue(Error->File.Contains(TEXT("Bad.jsonc"))));
		ASSERT_THAT(AreEqual(3, Error->Line));
		ASSERT_THAT(IsTrue(Find(TEXT("Bad")) == nullptr));
		ASSERT_THAT(IsTrue(Find(TEXT("Good")) != nullptr));
	}

	TEST_METHOD(Base_ARecordOfAnotherType_IsAnError)
	{
		Add(TEXT("Gadgets/Widget.jsonc"), TEXT(R"({ "Value": 1 })"));
		Add(TEXT("Holders/Bad.jsonc"), TEXT(R"({ "Entries": [ { "Type": "Gun", "Base": "Widget" } ] })"));
		ASSERT_THAT(IsFalse(Registry.Build()));
		ASSERT_THAT(IsTrue(FindError(TEXT("which does not exist in type Weapon (there is a Gadget of that name; Base names a record of type Weapon)")) != nullptr));
		ASSERT_THAT(IsTrue(Find(TEXT("Bad")) == nullptr));
	}

	TEST_METHOD(Base_OnAStructWithNoRegisteredType_IsAnError)
	{
		AddRifle();
		Add(TEXT("Holders/Bad.jsonc"), TEXT("{ \"Entries\": [ { \"Type\": \"Bare\", \"Base\": \"Rifle\" } ] }"));
		ASSERT_THAT(IsFalse(Registry.Build()));
		const FLithosError* Error = FindError(TEXT("LithosTestBaseEntry_Bare is not the struct of any registered record type"));
		ASSERT_THAT(IsTrue(Error != nullptr));
		ASSERT_THAT(IsTrue(Error->Line > 0));
		ASSERT_THAT(IsTrue(Find(TEXT("Bad")) == nullptr));
	}

	TEST_METHOD(Base_NotAString_IsAnError)
	{
		AddRifle();
		Add(TEXT("Holders/Bad.jsonc"), TEXT(R"({ "Entries": [ { "Type": "Gun", "Base": 5 } ] })"));
		ASSERT_THAT(IsFalse(Registry.Build()));
		ASSERT_THAT(IsTrue(FindError(TEXT("Base must be the ID of a record, as a string")) != nullptr));
	}

	TEST_METHOD(Base_ARecordWithErrorsOfItsOwn_FailsTheItemsThatUseIt)
	{
		Add(TEXT("Weapons/Broken.jsonc"), TEXT(R"({ "Loudness": 1 })"));
		Add(TEXT("Holders/User.jsonc"), TEXT(R"({ "Entries": [ { "Type": "Gun", "Base": "Broken" } ] })"));
		ASSERT_THAT(IsFalse(Registry.Build()));
		ASSERT_THAT(IsTrue(Find(TEXT("User")) == nullptr));
		ASSERT_THAT(IsTrue(FindError(TEXT("unknown field")) != nullptr));
	}

	TEST_METHOD(Remove_DropsAnEntryThatCameFromABase_AndALaterChildCanAddItAgain)
	{
		AddRifle();
		Add(TEXT("Holders/Parent.jsonc"), TEXT(R"({ "Entries": [ { "Type": "Gun", "Base": "Rifle" } ] })"));
		Add(TEXT("Holders/Dropped.jsonc"), TEXT(R"({ "Extends": "Parent", "Entries": [ { "Type": "Gun", "$remove": true } ] })"));
		Add(TEXT("Holders/Again.jsonc"), TEXT(R"({ "Extends": "Dropped", "Entries": [ { "Type": "Gun", "Base": "Rifle", "Damage": 99 } ] })"));
		ASSERT_THAT(IsTrue(Registry.Build()));
		ASSERT_THAT(AreEqual(1, Find(TEXT("Parent"))->Entries.Num()));
		ASSERT_THAT(AreEqual(0, Find(TEXT("Dropped"))->Entries.Num()));
		const FLithosTestBaseEntry_Gun* Gun = FindGunOf(TEXT("Again"));
		ASSERT_THAT(IsTrue(Gun != nullptr));
		ASSERT_THAT(IsNear(99.f, Gun->Damage, 0.001f));
		ASSERT_THAT(IsNear(0.5f, Gun->Interval, 0.001f));
	}

	TEST_METHOD(Edit_OfTheBaseRecord_ReachesTheItem)
	{
		AddRifle();
		Add(TEXT("Holders/Item.jsonc"), TEXT(R"({ "Entries": [ { "Type": "Gun", "Base": "Rifle", "Damage": 5 } ] })"));
		ASSERT_THAT(IsTrue(Registry.Build()));
		ASSERT_THAT(IsNear(0.5f, FindGunOf(TEXT("Item"))->Interval, 0.001f));

		// The same sources with the weapon edited (Clear keeps the types and roots).
		Registry.Clear();
		Add(TEXT("Weapons/Rifle.jsonc"), TEXT(R"({ "Abstract": true, "Damage": 10, "Interval": 0.25, "Inner": { "A": 1 } })"));
		Add(TEXT("Holders/Item.jsonc"), TEXT(R"({ "Entries": [ { "Type": "Gun", "Base": "Rifle", "Damage": 5 } ] })"));
		ASSERT_THAT(IsTrue(Registry.Build()));
		ASSERT_THAT(IsNear(0.25f, FindGunOf(TEXT("Item"))->Interval, 0.001f));
	}

	// Reload() re-reads the disk, so this one writes files.
	TEST_METHOD(Reload_AChangedBaseRecord_ListsTheItemsThatUseIt)
	{
		Directory = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Automation/LithosTest") / FGuid::NewGuid().ToString());
		Registry.AddRootDirectory(TEXT("Disk"), 0, Directory);
		FFileHelper::SaveStringToFile(TEXT(R"({ "Damage": 10, "Interval": 0.5 })"), *(Directory / TEXT("Weapons/Rifle.jsonc")));
		FFileHelper::SaveStringToFile(TEXT(R"({ "Entries": [ { "Type": "Gun", "Base": "Rifle" } ] })"), *(Directory / TEXT("Holders/User.jsonc")));
		FFileHelper::SaveStringToFile(TEXT(R"({ "Entries": [ { "Type": "Gun", "Damage": 1 } ] })"), *(Directory / TEXT("Holders/Other.jsonc")));
		Registry.Rebuild();
		ASSERT_THAT(IsNear(0.5f, FindGunOf(TEXT("User"))->Interval, 0.001f));

		FFileHelper::SaveStringToFile(TEXT(R"({ "Damage": 10, "Interval": 0.2 })"), *(Directory / TEXT("Weapons/Rifle.jsonc")));
		const TArray<FLithosKey> Changed = Registry.Reload();
		ASSERT_THAT(AreEqual(2, Changed.Num()));
		ASSERT_THAT(IsTrue(Changed.Contains(FLithosKey(FName("Weapon"), FName("Rifle")))));
		ASSERT_THAT(IsTrue(Changed.Contains(FLithosKey(FName("Holder"), FName("User")))));
		ASSERT_THAT(IsNear(0.2f, FindGunOf(TEXT("User"))->Interval, 0.001f));
	}

	TEST_METHOD(Member_LayersBaseThenTheParentsMemberThenTheOwnFields)
	{
		AddRifle();
		Add(TEXT("Holders/Parent.jsonc"), TEXT(R"({ "Abstract": true, "Entries": [ { "Type": "Frag", "Weapon": { "Interval": 0.3, "Inner": { "A": 2 } } } ] })"));
		Add(TEXT("Holders/Child.jsonc"), TEXT(R"({ "Extends": "Parent", "Entries": [ { "Type": "Frag", "Weapon": { "Base": "Rifle", "Inner": { "A": 3 } } } ] })"));
		ASSERT_THAT(IsTrue(Registry.Build()));
		const FLithosTestBaseEntry_Frag* Frag = FindFragOf(TEXT("Child"));
		ASSERT_THAT(IsTrue(Frag != nullptr));
		ASSERT_THAT(IsNear(10.f, Frag->Weapon.Damage, 0.001f)); // only the base writes it
		ASSERT_THAT(IsNear(0.3f, Frag->Weapon.Interval, 0.001f)); // parent's member over base
		ASSERT_THAT(IsNear(3.f, Frag->Weapon.Inner.A, 0.001f)); // own over parent over base
		ASSERT_THAT(IsFalse(Lithos::ToJsonText(Registry.FindRecord(FName("Holder"), FName("Child"))->Merged).Contains(TEXT("Base"))));
	}

	TEST_METHOD(Member_WithoutAParentEntry_FillsTheMemberAndTheOwnFieldsWin)
	{
		AddRifle();
		Add(TEXT("Holders/Plain.jsonc"), TEXT(R"({ "Entries": [ { "Type": "Frag", "Weapon": { "Base": "Rifle", "Damage": 20 } } ] })"));
		ASSERT_THAT(IsTrue(Registry.Build()));
		const FLithosTestBaseEntry_Frag* Frag = FindFragOf(TEXT("Plain"));
		ASSERT_THAT(IsTrue(Frag != nullptr));
		ASSERT_THAT(IsNear(20.f, Frag->Weapon.Damage, 0.001f));
		ASSERT_THAT(IsNear(0.5f, Frag->Weapon.Interval, 0.001f));
		ASSERT_THAT(IsNear(1.f, Frag->Weapon.Inner.A, 0.001f));
	}

	TEST_METHOD(Member_OfTheRecordItself_LayersTheSameWay)
	{
		AddRifle();
		Add(TEXT("Holders/Parent.jsonc"), TEXT(R"({ "Abstract": true, "Main": { "Interval": 0.3 } })"));
		Add(TEXT("Holders/Child.jsonc"), TEXT(R"({ "Extends": "Parent", "Main": { "Base": "Rifle", "Damage": 7 } })"));
		Add(TEXT("Holders/Alone.jsonc"), TEXT(R"({ "Main": { "Base": "Rifle" } })"));
		ASSERT_THAT(IsTrue(Registry.Build()));
		ASSERT_THAT(IsNear(7.f, Find(TEXT("Child"))->Main.Damage, 0.001f));
		ASSERT_THAT(IsNear(0.3f, Find(TEXT("Child"))->Main.Interval, 0.001f));
		ASSERT_THAT(IsNear(1.f, Find(TEXT("Child"))->Main.Inner.A, 0.001f));
		ASSERT_THAT(IsNear(0.5f, Find(TEXT("Alone"))->Main.Interval, 0.001f));
	}

	TEST_METHOD(Member_AtDepthTwo_LayersTheSameWay)
	{
		AddRifle();
		Add(TEXT("Holders/Parent.jsonc"), TEXT(R"({ "Abstract": true, "Entries": [ { "Type": "Frag", "Case": { "Inner": { "Interval": 0.3 } } } ] })"));
		Add(TEXT("Holders/Child.jsonc"), TEXT(R"({ "Extends": "Parent", "Entries": [ { "Type": "Frag", "Case": { "Inner": { "Base": "Rifle", "Damage": 4 } } } ] })"));
		Add(TEXT("Holders/Alone.jsonc"), TEXT(R"({ "Entries": [ { "Type": "Frag", "Case": { "Inner": { "Base": "Rifle" } } } ] })"));
		ASSERT_THAT(IsTrue(Registry.Build()));
		const FLithosTestBaseEntry_Frag* Child = FindFragOf(TEXT("Child"));
		ASSERT_THAT(IsTrue(Child != nullptr));
		ASSERT_THAT(IsNear(4.f, Child->Case.Inner.Damage, 0.001f));
		ASSERT_THAT(IsNear(0.3f, Child->Case.Inner.Interval, 0.001f));
		ASSERT_THAT(IsNear(1.f, Child->Case.Inner.Inner.A, 0.001f));
		ASSERT_THAT(IsNear(0.5f, FindFragOf(TEXT("Alone"))->Case.Inner.Interval, 0.001f));
	}

	TEST_METHOD(Member_UnknownIDOtherTypeAndNoRegisteredType_AreErrorsWithFileAndLine)
	{
		AddRifle();
		Add(TEXT("Gadgets/Widget.jsonc"), TEXT(R"({ "Value": 1 })"));
		Add(TEXT("Holders/Unknown.jsonc"), TEXT("{\n\t\"Entries\": [\n\t\t{ \"Type\": \"Frag\", \"Weapon\": { \"Base\": \"Nope\" } }\n\t]\n}"));
		Add(TEXT("Holders/Other.jsonc"), TEXT(R"({ "Entries": [ { "Type": "Frag", "Weapon": { "Base": "Widget" } } ] })"));
		Add(TEXT("Holders/Bare.jsonc"), TEXT("{ \"Entries\": [ { \"Type\": \"Frag\", \"Plain\": { \"Base\": \"Rifle\" } } ] }"));
		Add(TEXT("Holders/Number.jsonc"), TEXT(R"({ "Main": { "Base": 5 } })"));
		Add(TEXT("Holders/Good.jsonc"), TEXT(R"({ "Main": { "Base": "Rifle" } })"));
		ASSERT_THAT(IsFalse(Registry.Build()));
		const FLithosError* Unknown = FindError(TEXT("Base \"Nope\", which does not exist in type Weapon"));
		ASSERT_THAT(IsTrue(Unknown != nullptr));
		ASSERT_THAT(IsTrue(Unknown->File.Contains(TEXT("Unknown.jsonc"))));
		ASSERT_THAT(AreEqual(3, Unknown->Line));
		ASSERT_THAT(IsTrue(FindError(TEXT("(there is a Gadget of that name; Base names a record of type Weapon)")) != nullptr));
		const FLithosError* Bare = FindError(TEXT("LithosTestBaseEntry_Bare is not the struct of any registered record type"));
		ASSERT_THAT(IsTrue(Bare != nullptr));
		ASSERT_THAT(IsTrue(Bare->Line > 0));
		ASSERT_THAT(IsTrue(FindError(TEXT("Base must be the ID of a record, as a string")) != nullptr));
		ASSERT_THAT(IsTrue(Find(TEXT("Unknown")) == nullptr && Find(TEXT("Other")) == nullptr && Find(TEXT("Bare")) == nullptr && Find(TEXT("Number")) == nullptr));
		ASSERT_THAT(IsTrue(Find(TEXT("Good")) != nullptr));
	}

	TEST_METHOD(Member_RemoveDropsTheEntryItLivesIn)
	{
		AddRifle();
		Add(TEXT("Holders/Parent.jsonc"), TEXT(R"({ "Entries": [ { "Type": "Frag", "Weapon": { "Base": "Rifle" } } ] })"));
		Add(TEXT("Holders/Dropped.jsonc"), TEXT(R"({ "Extends": "Parent", "Entries": [ { "Type": "Frag", "$remove": true } ] })"));
		Add(TEXT("Holders/Again.jsonc"), TEXT(R"({ "Extends": "Dropped", "Entries": [ { "Type": "Frag", "Weapon": { "Base": "Rifle", "Damage": 99 } } ] })"));
		ASSERT_THAT(IsTrue(Registry.Build()));
		ASSERT_THAT(AreEqual(1, Find(TEXT("Parent"))->Entries.Num()));
		ASSERT_THAT(AreEqual(0, Find(TEXT("Dropped"))->Entries.Num()));
		ASSERT_THAT(IsNear(99.f, FindFragOf(TEXT("Again"))->Weapon.Damage, 0.001f));
		ASSERT_THAT(IsNear(0.5f, FindFragOf(TEXT("Again"))->Weapon.Interval, 0.001f));
	}

	TEST_METHOD(Reload_AChangedBaseRecord_ReachesAMember)
	{
		Directory = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Automation/LithosTest") / FGuid::NewGuid().ToString());
		Registry.AddRootDirectory(TEXT("Disk"), 0, Directory);
		FFileHelper::SaveStringToFile(TEXT(R"({ "Damage": 10, "Interval": 0.5 })"), *(Directory / TEXT("Weapons/Rifle.jsonc")));
		FFileHelper::SaveStringToFile(TEXT(R"({ "Entries": [ { "Type": "Frag", "Weapon": { "Base": "Rifle" } } ] })"), *(Directory / TEXT("Holders/User.jsonc")));
		FFileHelper::SaveStringToFile(TEXT(R"({ "Entries": [ { "Type": "Frag", "Weapon": { "Damage": 1 } } ] })"), *(Directory / TEXT("Holders/Other.jsonc")));
		Registry.Rebuild();
		ASSERT_THAT(IsNear(0.5f, FindFragOf(TEXT("User"))->Weapon.Interval, 0.001f));

		FFileHelper::SaveStringToFile(TEXT(R"({ "Damage": 10, "Interval": 0.2 })"), *(Directory / TEXT("Weapons/Rifle.jsonc")));
		const TArray<FLithosKey> Changed = Registry.Reload();
		ASSERT_THAT(AreEqual(2, Changed.Num()));
		ASSERT_THAT(IsTrue(Changed.Contains(FLithosKey(FName("Weapon"), FName("Rifle")))));
		ASSERT_THAT(IsTrue(Changed.Contains(FLithosKey(FName("Holder"), FName("User")))));
		ASSERT_THAT(IsNear(0.2f, FindFragOf(TEXT("User"))->Weapon.Interval, 0.001f));
	}

	TEST_METHOD(Schema_AcceptsABaseString)
	{
		const FLithosTypeDesc* Desc = Registry.FindType(FName("Holder"));
		ASSERT_THAT(IsTrue(Desc != nullptr));
		FRockJsonNode Schema;
		TArray<FLithosError> Errors;
		ASSERT_THAT(IsTrue(Lithos::ParseJsonc(Lithos::BuildSchemaText(*Desc), TEXT("schema"), Schema, Errors)));
		auto Check = [&Schema](const TCHAR* Text)
		{
			FRockJsonNode Record;
			TArray<FLithosError> ParseErrors;
			check(Lithos::ParseJsonc(Text, TEXT("record"), Record, ParseErrors));
			TArray<FLithosError> ValidateErrors;
			return Lithos::ValidateAgainstSchema(Schema, Record, ValidateErrors);
		};
		ASSERT_THAT(IsTrue(Check(TEXT(R"({ "Entries": [ { "Type": "Gun", "Base": "Rifle", "Damage": 2 } ] })"))));
		ASSERT_THAT(IsFalse(Check(TEXT(R"({ "Entries": [ { "Type": "Gun", "Base": 5 } ] })"))));
		// On a struct member, in an entry and in the record itself; not on the record's own top level (that is Extends).
		ASSERT_THAT(IsTrue(Check(TEXT(R"({ "Main": { "Base": "Rifle", "Damage": 2 }, "Entries": [ { "Type": "Frag", "Weapon": { "Base": "Rifle" }, "Case": { "Inner": { "Base": "Rifle" } } } ] })"))));
		ASSERT_THAT(IsFalse(Check(TEXT(R"({ "Main": { "Base": 5 } })"))));
		ASSERT_THAT(IsFalse(Check(TEXT(R"({ "Base": "Rifle" })"))));
	}
};

#endif // WITH_DEV_AUTOMATION_TESTS
