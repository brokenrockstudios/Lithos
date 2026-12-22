// Copyright Broken Rock Studios LLC. All Rights Reserved.

#include "LithosEdit.h"
#include "LithosJson.h"
#include "LithosMapTestTypes.h"
#include "LithosRegistry.h"
#include "LithosRename.h"
#include "LithosSchema.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "CQTest.h"

namespace LithosMapTestsPrivate
{
	const FName MapRoot(TEXT("Game"));
	const FName MapType(TEXT("Map"));

	bool RegisterInto(FLithosRegistry& Registry, const TCHAR* Name, const UScriptStruct* Struct, const TCHAR* Folder, FString& OutError)
	{
		FLithosTypeDesc Desc;
		Desc.TypeName = FName(Name);
		Desc.Struct = Struct;
		Desc.Folder = Folder;
		return Registry.RegisterType(Desc, OutError);
	}

	/** The Map type, Thing (for Links) and Weapon (the registered type of the Guns values, for Base). */
	void RegisterMapTypes(FLithosRegistry& Registry)
	{
		FString Error;
		check(RegisterInto(Registry, TEXT("Map"), FLithosTestMapDef::StaticStruct(), TEXT("Maps"), Error));
		check(RegisterInto(Registry, TEXT("Thing"), FLithosTestDef::StaticStruct(), TEXT("Things"), Error));
		check(RegisterInto(Registry, TEXT("Weapon"), FLithosTestBaseEntry_Gun::StaticStruct(), TEXT("Weapons"), Error));
		Registry.AddRoot(MapRoot, 0);
	}
}

/** String-keyed map members, TMap<FName, T> and TMap<FString, T> (T-360): parse, per-key Extends, null removal, refusals, schema, editor save, rename. */
TEST_CLASS(LithosMapTests, "BRS.Lithos.Map")
{
	FLithosRegistry Registry;
	TMap<FString, FString> Files;

	BEFORE_EACH()
	{
		LithosMapTestsPrivate::RegisterMapTypes(Registry);
	}

	void Add(const FString& Path, const FString& Text)
	{
		Files.Add(Path, Text);
		Registry.AddSource(LithosMapTestsPrivate::MapRoot, Path, Text);
	}

	const FLithosTestMapDef* Find(const TCHAR* ID) const { return Registry.FindDefinition<FLithosTestMapDef>(LithosMapTestsPrivate::MapType, FName(ID)); }

	const FLithosError* FindError(const TCHAR* Substring) const
	{
		return Registry.GetErrors().FindByPredicate([Substring](const FLithosError& E) { return E.ToString().Contains(Substring); });
	}

	bool HasError(const TCHAR* Substring) const { return FindError(Substring) != nullptr; }

	static bool NumberIs(const TMap<FName, float>& Map, const TCHAR* Key, float Expected)
	{
		const float* Found = Map.Find(FName(Key));
		return Found && *Found == Expected;
	}

	TEST_METHOD(Parse_AnObjectBecomesAMap_ForEveryValueKind)
	{
		Add(TEXT("Things/Alpha.jsonc"), TEXT(R"({ "Count": 1 })"));
		Add(TEXT("Maps/A.jsonc"), TEXT(R"({
			"Numbers": { "Wolf": 2.5, "Bear.Big": 1 },
			"Labels": { "first": "One", "Second": "Two" },
			"Values": { "FenHealthSet.MaxHealth": { "Curve": [[1, 80], [10, 400]], "Input": "Level" }, "FenCombatSet.BaseDamage": 12 },
			"Entries": { "Wolf": { "Weight": 3, "Note": "pack" } },
			"Links": { "Main": { "ID": "Alpha" } }
		})"));
		ASSERT_THAT(IsTrue(Registry.Build()));
		const FLithosTestMapDef* Def = Find(TEXT("A"));
		ASSERT_THAT(IsTrue(Def != nullptr));
		ASSERT_THAT(AreEqual(2, Def->Numbers.Num()));
		ASSERT_THAT(IsTrue(NumberIs(Def->Numbers, TEXT("Wolf"), 2.5f)));
		ASSERT_THAT(IsTrue(NumberIs(Def->Numbers, TEXT("Bear.Big"), 1.f)));
		ASSERT_THAT(AreEqual(FString(TEXT("One")), Def->Labels.FindRef(TEXT("first"))));
		ASSERT_THAT(AreEqual(FString(TEXT("Two")), Def->Labels.FindRef(TEXT("Second"))));
		const FLithosValue* MaxHealth = Def->Values.Find(FName(TEXT("FenHealthSet.MaxHealth")));
		ASSERT_THAT(IsTrue(MaxHealth != nullptr && MaxHealth->IsCurve()));
		ASSERT_THAT(IsTrue(MaxHealth->Evaluate(10.f) == 400.f));
		ASSERT_THAT(IsTrue(Def->Values.FindChecked(FName(TEXT("FenCombatSet.BaseDamage"))).Constant == 12.f));
		ASSERT_THAT(AreEqual(3, Def->Entries.FindChecked(FName(TEXT("Wolf"))).Weight));
		ASSERT_THAT(AreEqual(FString(TEXT("pack")), Def->Entries.FindChecked(FName(TEXT("Wolf"))).Note));
		ASSERT_THAT(AreEqual(FName(TEXT("Alpha")), Def->Links.FindChecked(FName(TEXT("Main"))).ID));
	}

	TEST_METHOD(Parse_KeepsTheFileOrder)
	{
		Add(TEXT("Maps/A.jsonc"), TEXT(R"({ "Numbers": { "C": 1, "A": 2, "B": 3 } })"));
		ASSERT_THAT(IsTrue(Registry.Build()));
		TArray<FName> Keys;
		Find(TEXT("A"))->Numbers.GetKeys(Keys);
		ASSERT_THAT(AreEqual(3, Keys.Num()));
		ASSERT_THAT(AreEqual(FName(TEXT("C")), Keys[0]));
		ASSERT_THAT(AreEqual(FName(TEXT("A")), Keys[1]));
		ASSERT_THAT(AreEqual(FName(TEXT("B")), Keys[2]));
	}

	TEST_METHOD(Extends_MergesPerKey_AChildAddsOneKeyAndOverridesAnother)
	{
		Add(TEXT("Maps/Parent.jsonc"), TEXT(R"({ "Count": 7, "Numbers": { "A": 1, "B": 2 }, "Labels": { "X": "x" } })"));
		Add(TEXT("Maps/Child.jsonc"), TEXT(R"({ "Extends": "Parent", "Numbers": { "B": 5, "C": 3 } })"));
		ASSERT_THAT(IsTrue(Registry.Build()));
		const FLithosTestMapDef* Child = Find(TEXT("Child"));
		ASSERT_THAT(IsTrue(Child != nullptr));
		ASSERT_THAT(AreEqual(3, Child->Numbers.Num()));
		ASSERT_THAT(IsTrue(NumberIs(Child->Numbers, TEXT("A"), 1.f)));
		ASSERT_THAT(IsTrue(NumberIs(Child->Numbers, TEXT("B"), 5.f)));
		ASSERT_THAT(IsTrue(NumberIs(Child->Numbers, TEXT("C"), 3.f)));
		ASSERT_THAT(AreEqual(7, Child->Count));
		ASSERT_THAT(AreEqual(FString(TEXT("x")), Child->Labels.FindRef(TEXT("X"))));
		ASSERT_THAT(AreEqual(2, Find(TEXT("Parent"))->Numbers.Num()));
	}

	TEST_METHOD(Extends_StructValuesMergeFieldByField)
	{
		Add(TEXT("Maps/Parent.jsonc"), TEXT(R"({ "Entries": { "Wolf": { "Weight": 2, "Note": "pack" } } })"));
		Add(TEXT("Maps/Child.jsonc"), TEXT(R"({ "Extends": "Parent", "Entries": { "Wolf": { "Weight": 5 } } })"));
		ASSERT_THAT(IsTrue(Registry.Build()));
		const FLithosTestMapEntry& Wolf = Find(TEXT("Child"))->Entries.FindChecked(FName(TEXT("Wolf")));
		ASSERT_THAT(AreEqual(5, Wolf.Weight));
		ASSERT_THAT(AreEqual(FString(TEXT("pack")), Wolf.Note));
	}

	TEST_METHOD(Extends_ValueCurveKeepsTheParentsInput_WhenTheChildWritesOnlyTheCurve)
	{
		Add(TEXT("Maps/Parent.jsonc"), TEXT(R"({ "Values": { "Hp": { "Curve": [[1, 10]], "Input": "Level" } } })"));
		Add(TEXT("Maps/Child.jsonc"), TEXT(R"({ "Extends": "Parent", "Values": { "Hp": { "Curve": [[1, 20], [5, 60]] } } })"));
		ASSERT_THAT(IsTrue(Registry.Build()));
		const FLithosValue& Hp = Find(TEXT("Child"))->Values.FindChecked(FName(TEXT("Hp")));
		ASSERT_THAT(AreEqual(FName(TEXT("Level")), Hp.Input));
		ASSERT_THAT(IsTrue(Hp.Evaluate(5.f) == 60.f));
	}

	TEST_METHOD(Extends_NullRemovesTheParentsKey_AndAGrandchildCanAddItBack)
	{
		Add(TEXT("Maps/Parent.jsonc"), TEXT(R"({ "Numbers": { "A": 1, "B": 2 }, "Entries": { "Wolf": { "Weight": 2 } } })"));
		Add(TEXT("Maps/Child.jsonc"), TEXT(R"({ "Extends": "Parent", "Numbers": { "A": null }, "Entries": { "Wolf": null } })"));
		Add(TEXT("Maps/Grandchild.jsonc"), TEXT(R"({ "Extends": "Child", "Numbers": { "A": 9 } })"));
		ASSERT_THAT(IsTrue(Registry.Build()));
		const FLithosTestMapDef* Child = Find(TEXT("Child"));
		ASSERT_THAT(AreEqual(1, Child->Numbers.Num()));
		ASSERT_THAT(IsTrue(NumberIs(Child->Numbers, TEXT("B"), 2.f)));
		ASSERT_THAT(AreEqual(0, Child->Entries.Num()));
		const FLithosTestMapDef* Grandchild = Find(TEXT("Grandchild"));
		ASSERT_THAT(AreEqual(2, Grandchild->Numbers.Num()));
		ASSERT_THAT(IsTrue(NumberIs(Grandchild->Numbers, TEXT("A"), 9.f)));
	}

	TEST_METHOD(Null_WithNoParentKeyToRemove_IsAnErrorWithItsLine)
	{
		Add(TEXT("Maps/Parent.jsonc"), TEXT(R"({ "Numbers": { "A": 1 } })"));
		Add(TEXT("Maps/Child.jsonc"), TEXT("{\n\t\"Extends\": \"Parent\",\n\t\"Numbers\": {\n\t\t\"Z\": null\n\t}\n}"));
		Add(TEXT("Maps/Alone.jsonc"), TEXT(R"({ "Numbers": { "A": null } })"));
		ASSERT_THAT(IsFalse(Registry.Build()));
		const FLithosError* Error = FindError(TEXT("Numbers[\"Z\"]: null removes a key of the parent record"));
		ASSERT_THAT(IsTrue(Error != nullptr));
		ASSERT_THAT(AreEqual(4, Error->Line));
		ASSERT_THAT(IsTrue(Error->File.Contains(TEXT("Child.jsonc"))));
		ASSERT_THAT(IsTrue(HasError(TEXT("Numbers[\"A\"]: null removes a key of the parent record"))));
		ASSERT_THAT(IsTrue(Find(TEXT("Child")) == nullptr && Find(TEXT("Alone")) == nullptr));
		ASSERT_THAT(IsTrue(Find(TEXT("Parent")) != nullptr));
	}

	TEST_METHOD(Keys_ThatDifferOnlyInCase_AreAnError_InOneFileAndAgainstTheParent)
	{
		Add(TEXT("Maps/Same.jsonc"), TEXT(R"({ "Numbers": { "MaxHealth": 1, "maxhealth": 2 }, "Labels": { "Key": "a", "KEY": "b" } })"));
		Add(TEXT("Maps/Parent.jsonc"), TEXT(R"({ "Numbers": { "MaxHealth": 1 } })"));
		Add(TEXT("Maps/Child.jsonc"), TEXT(R"({ "Extends": "Parent", "Numbers": { "maxHealth": 2 } })"));
		ASSERT_THAT(IsFalse(Registry.Build()));
		ASSERT_THAT(IsTrue(HasError(TEXT("Numbers[\"maxhealth\"]: same key as \"MaxHealth\" (Same.jsonc line 1): map keys ignore case"))));
		ASSERT_THAT(IsTrue(HasError(TEXT("Labels[\"KEY\"]: same key as \"Key\""))));
		ASSERT_THAT(IsTrue(HasError(TEXT("Numbers[\"maxHealth\"]: same key as \"MaxHealth\" (Parent.jsonc line 1)"))));
		ASSERT_THAT(IsTrue(Find(TEXT("Same")) == nullptr && Find(TEXT("Child")) == nullptr));
	}

	TEST_METHOD(Keys_MustNotBeEmpty)
	{
		Add(TEXT("Maps/A.jsonc"), TEXT(R"({ "Numbers": { "": 1 } })"));
		ASSERT_THAT(IsFalse(Registry.Build()));
		ASSERT_THAT(IsTrue(HasError(TEXT("Numbers[\"\"]: a map key must not be empty"))));
	}

	TEST_METHOD(Values_UseTheMemberRules_AndErrorsNameTheKey)
	{
		Add(TEXT("Maps/A.jsonc"), TEXT(R"({ "Numbers": { "Wolf": "many" } })"));
		Add(TEXT("Maps/B.jsonc"), TEXT(R"({ "Entries": { "Wolf": { "Wieght": 1 } } })"));
		Add(TEXT("Maps/C.jsonc"), TEXT(R"({ "Numbers": [1, 2] })"));
		ASSERT_THAT(IsFalse(Registry.Build()));
		ASSERT_THAT(IsTrue(HasError(TEXT("Numbers[\"Wolf\"]: expected number, got string"))));
		ASSERT_THAT(IsTrue(HasError(TEXT("Entries[\"Wolf\"].Wieght: unknown field"))));
		ASSERT_THAT(IsTrue(HasError(TEXT("Numbers: expected object, got array"))));
	}

	TEST_METHOD(ValueInputs_DeclaredOnTheMap_AreCheckedForEveryKey)
	{
		Add(TEXT("Maps/Good.jsonc"), TEXT(R"({ "Values": { "Hp": { "Curve": [[1, 10]], "Input": "Level" } } })"));
		Add(TEXT("Maps/Bad.jsonc"), TEXT(R"({ "Values": { "Hp": 3, "Set.Armor": { "Curve": [[1, 10]], "Input": "Distance" } } })"));
		ASSERT_THAT(IsFalse(Registry.Build()));
		ASSERT_THAT(IsTrue(Find(TEXT("Good")) != nullptr));
		ASSERT_THAT(IsTrue(Find(TEXT("Bad")) == nullptr));
		ASSERT_THAT(IsTrue(HasError(TEXT("Values[\"Set.Armor\"]: input \"Distance\" is not allowed here (allowed: Level)"))));
	}

	TEST_METHOD(Base_InAMapValue_LayersTheRecordItNames_UnderTheParentsValue)
	{
		Add(TEXT("Weapons/Rifle.jsonc"), TEXT(R"({ "Damage": 10, "Interval": 0.5 })"));
		Add(TEXT("Maps/Parent.jsonc"), TEXT(R"({ "Guns": { "Main": { "Base": "Rifle" } } })"));
		Add(TEXT("Maps/Child.jsonc"), TEXT(R"({ "Extends": "Parent", "Guns": { "Main": { "Interval": 2 }, "Side": { "Base": "Rifle", "Damage": 3 } } })"));
		ASSERT_THAT(IsTrue(Registry.Build()));
		const FLithosTestBaseEntry_Gun& ParentMain = Find(TEXT("Parent"))->Guns.FindChecked(FName(TEXT("Main")));
		ASSERT_THAT(IsTrue(ParentMain.Damage == 10.f && ParentMain.Interval == 0.5f));
		const FLithosTestMapDef* Child = Find(TEXT("Child"));
		const FLithosTestBaseEntry_Gun& Main = Child->Guns.FindChecked(FName(TEXT("Main")));
		ASSERT_THAT(IsTrue(Main.Damage == 10.f && Main.Interval == 2.f));
		const FLithosTestBaseEntry_Gun& Side = Child->Guns.FindChecked(FName(TEXT("Side")));
		ASSERT_THAT(IsTrue(Side.Damage == 3.f && Side.Interval == 0.5f));
	}

	TEST_METHOD(Base_UnknownRecord_IsAnErrorAtTheMapValue)
	{
		Add(TEXT("Maps/A.jsonc"), TEXT(R"({ "Guns": { "Main": { "Base": "Nope" } } })"));
		ASSERT_THAT(IsFalse(Registry.Build()));
		ASSERT_THAT(IsTrue(Find(TEXT("A")) == nullptr));
		ASSERT_THAT(IsTrue(HasError(TEXT("Nope"))));
	}

	TEST_METHOD(RegisterType_RefusesOtherKeyTypesSetsAndObjectsInValues)
	{
		FLithosRegistry Local;
		FString Error;
		ASSERT_THAT(IsFalse(LithosMapTestsPrivate::RegisterInto(Local, TEXT("IntKey"), FLithosTestIntKeyMapDef::StaticStruct(), TEXT("A"), Error)));
		ASSERT_THAT(IsTrue(Error.Contains(TEXT("ByLevel: a map's key must be an FName or an FString"))));
		ASSERT_THAT(IsFalse(LithosMapTestsPrivate::RegisterInto(Local, TEXT("ObjectMap"), FLithosTestObjectMapDef::StaticStruct(), TEXT("B"), Error)));
		ASSERT_THAT(IsTrue(Error.Contains(TEXT("Objects (map value)")) && Error.Contains(TEXT("not allowed in a record"))));
		ASSERT_THAT(IsFalse(LithosMapTestsPrivate::RegisterInto(Local, TEXT("ObjectInValue"), FLithosTestObjectInMapValueDef::StaticStruct(), TEXT("C"), Error)));
		ASSERT_THAT(IsTrue(Error.Contains(TEXT("Holders (map value)")) && Error.Contains(TEXT("Object: a ObjectProperty is not allowed"))));
		ASSERT_THAT(IsFalse(LithosMapTestsPrivate::RegisterInto(Local, TEXT("Set"), FLithosTestSetDef::StaticStruct(), TEXT("D"), Error)));
		ASSERT_THAT(IsTrue(Error.Contains(TEXT("Names: a SetProperty is not allowed"))));
		ASSERT_THAT(IsTrue(LithosMapTestsPrivate::RegisterInto(Local, TEXT("Map"), FLithosTestMapDef::StaticStruct(), TEXT("Maps"), Error)));
	}

	TEST_METHOD(Schema_MapIsAnObjectOfValues_NullAllowed_AndRecordsValidate)
	{
		FRockJsonNode Schema;
		TArray<FLithosError> Errors;
		ASSERT_THAT(IsTrue(Lithos::ParseJsonc(Lithos::BuildSchemaText(*Registry.FindType(LithosMapTestsPrivate::MapType)), TEXT("schema"), Schema, Errors)));
		const FRockJsonNode* Numbers = Schema.FindField(TEXT("properties"))->FindField(TEXT("Numbers"));
		ASSERT_THAT(IsTrue(Numbers != nullptr));
		ASSERT_THAT(AreEqual(FString(TEXT("object")), Numbers->FindField(TEXT("type"))->String));
		const FRockJsonNode* Additional = Numbers->FindField(TEXT("additionalProperties"));
		ASSERT_THAT(IsTrue(Additional != nullptr && Additional->IsObject()));
		ASSERT_THAT(IsTrue(Numbers->FindField(TEXT("properties")) == nullptr));

		const auto Validate = [&Schema](const TCHAR* Text, TArray<FLithosError>& Out)
		{
			FRockJsonNode Value;
			check(Lithos::ParseJsonc(Text, TEXT("record"), Value, Out));
			return Lithos::ValidateAgainstSchema(Schema, Value, Out);
		};
		TArray<FLithosError> Good;
		ASSERT_THAT(IsTrue(Validate(TEXT(R"({ "Numbers": { "A": 1, "B": null }, "Labels": { "x": "y" }, "Values": { "Hp": { "Curve": [[1, 2]], "Input": "Level" }, "Mp": 3 }, "Entries": { "W": { "Weight": 1 } }, "Guns": { "G": { "Base": "Rifle" } }, "Links": { "L": { "ID": "Alpha" } } })"), Good)));
		ASSERT_THAT(AreEqual(0, Good.Num()));
		TArray<FLithosError> Bad;
		ASSERT_THAT(IsFalse(Validate(TEXT(R"({ "Numbers": { "A": "many" }, "Entries": { "W": { "Wieght": 1 } }, "Values": { "Hp": { "Curve": [[1, 2]], "Input": "Distance" } } })"), Bad)));
		const auto BadHas = [&Bad](const TCHAR* Substring) { return Bad.ContainsByPredicate([Substring](const FLithosError& E) { return E.ToString().Contains(Substring); }); };
		ASSERT_THAT(IsTrue(BadHas(TEXT("Numbers[\"A\"]"))));
		ASSERT_THAT(IsTrue(BadHas(TEXT("Entries[\"W\"].Wieght: unknown field"))));
		ASSERT_THAT(IsTrue(BadHas(TEXT("Values[\"Hp\"]"))));
	}

	TEST_METHOD(Rename_FindsIDsInMapValues)
	{
		Add(TEXT("Things/Alpha.jsonc"), TEXT(R"({ "Count": 1 })"));
		Add(TEXT("Maps/A.jsonc"), TEXT(R"({ "Links": { "Main": { "ID": "Alpha" }, "Spare": { "ID": "Other" } } })"));
		Add(TEXT("Things/Other.jsonc"), TEXT(R"({ "Count": 2 })"));
		ASSERT_THAT(IsTrue(Registry.Build()));
		Lithos::FLithosFileAccess Access;
		Access.Read = [this](const FString& File, FString& Text)
		{
			for (const TPair<FString, FString>& Pair : Files)
			{
				if (File.EndsWith(Pair.Key))
				{
					Text = Pair.Value;
					return true;
				}
			}
			return false;
		};
		const TArray<FLithosReference> References = Lithos::FindReferences(Registry, FLithosKey(FName(TEXT("Thing")), FName(TEXT("Alpha"))), Access);
		ASSERT_THAT(AreEqual(1, References.Num()));
		ASSERT_THAT(AreEqual(FString(TEXT("Links[\"Main\"]")), References[0].Field));
	}
};

/** The record editor saving a map member (T-360): per-key changes, removal as a deleted line or a null. */
TEST_CLASS(LithosMapEditTests, "BRS.Lithos.Map.Edit")
{
	const FString ParentText = TEXT(R"({ "Numbers": { "A": 1, "B": 2 }, "Entries": { "Wolf": { "Weight": 2, "Note": "pack" } } })");
	TSharedPtr<FLithosRecordEdit> Edit;

	static void Load(FLithosRegistry& Registry, const FString& Parent, const FString& Child)
	{
		LithosMapTestsPrivate::RegisterMapTypes(Registry);
		Registry.AddSource(LithosMapTestsPrivate::MapRoot, TEXT("Maps/Parent.jsonc"), Parent);
		Registry.AddSource(LithosMapTestsPrivate::MapRoot, TEXT("Maps/Child.jsonc"), Child);
		check(Registry.Build());
	}

	FLithosTestMapDef& Def() { return *reinterpret_cast<FLithosTestMapDef*>(Edit->GetEditedStruct()->GetStructMemory()); }

	void Open(const FString& Child)
	{
		FLithosRegistry Registry;
		Load(Registry, ParentText, Child);
		FString Error;
		Edit = FLithosRecordEdit::Create(Registry, FLithosKey(LithosMapTestsPrivate::MapType, FName(TEXT("Child"))), Child, Error);
		check(Edit.IsValid());
	}

	FString Save()
	{
		FString Text, Error;
		check(Edit->BuildText(Text, Error));
		return Text;
	}

	/** Saved, loaded as the child again, gives the edited struct. */
	bool ReadsBackAsEdited(const FString& Saved)
	{
		FLithosRegistry Fresh;
		Load(Fresh, ParentText, Saved);
		const FLithosTestMapDef* Loaded = Fresh.FindDefinition<FLithosTestMapDef>(LithosMapTestsPrivate::MapType, FName(TEXT("Child")));
		return Loaded && FLithosTestMapDef::StaticStruct()->CompareScriptStruct(Loaded, &Def(), PPF_None);
	}

	TEST_METHOD(Unchanged_IsTheFileByteForByte)
	{
		const FString Child = TEXT("{\n\t\"Extends\": \"Parent\",\n\t\"Numbers\": { \"C\": 3 }, // own\n}\n");
		Open(Child);
		ASSERT_THAT(AreEqual(Child, Save()));
	}

	TEST_METHOD(ChangeAddAndRemove_WriteNullOnlyForTheParentsKey)
	{
		Open(TEXT("{\n\t\"Extends\": \"Parent\",\n\t\"Numbers\": {\n\t\t\"B\": 5,\n\t\t\"C\": 3,\n\t},\n}\n"));
		Def().Numbers.Remove(FName(TEXT("A"))); // inherited: becomes null
		Def().Numbers.Remove(FName(TEXT("C"))); // this file's own: its line goes
		Def().Numbers.Add(FName(TEXT("D")), 4.f);
		const FString Saved = Save();
		ASSERT_THAT(IsTrue(Saved.Contains(TEXT("\"A\": null"))));
		ASSERT_THAT(IsFalse(Saved.Contains(TEXT("\"C\""))));
		ASSERT_THAT(IsTrue(Saved.Contains(TEXT("\"D\": 4"))));
		ASSERT_THAT(IsTrue(Saved.Contains(TEXT("\"B\": 5"))));
		ASSERT_THAT(IsTrue(ReadsBackAsEdited(Saved)));
	}

	TEST_METHOD(KeyBackToTheParentsValue_IsRemovedFromTheFile)
	{
		Open(TEXT("{\n\t\"Extends\": \"Parent\",\n\t\"Numbers\": {\n\t\t\"B\": 5,\n\t\t\"C\": 3,\n\t},\n}\n"));
		Def().Numbers.FindChecked(FName(TEXT("B"))) = 2.f;
		const FString Saved = Save();
		ASSERT_THAT(IsFalse(Saved.Contains(TEXT("\"B\""))));
		ASSERT_THAT(IsTrue(Saved.Contains(TEXT("\"C\": 3"))));
		ASSERT_THAT(IsTrue(ReadsBackAsEdited(Saved)));
	}

	TEST_METHOD(MapNotInTheFile_GetsOnlyTheChangedKeys)
	{
		Open(TEXT("{\n\t\"Extends\": \"Parent\",\n}\n"));
		Def().Numbers.Remove(FName(TEXT("B")));
		Def().Entries.FindChecked(FName(TEXT("Wolf"))).Weight = 9;
		const FString Saved = Save();
		ASSERT_THAT(IsTrue(Saved.Contains(TEXT("\"B\": null"))));
		ASSERT_THAT(IsFalse(Saved.Contains(TEXT("\"A\""))));
		ASSERT_THAT(IsTrue(Saved.Contains(TEXT("\"Weight\": 9"))));
		ASSERT_THAT(IsFalse(Saved.Contains(TEXT("pack"))));
		ASSERT_THAT(IsTrue(ReadsBackAsEdited(Saved)));
	}

	TEST_METHOD(ARemovedKeyAddedBack_DropsTheNull)
	{
		Open(TEXT("{\n\t\"Extends\": \"Parent\",\n\t\"Numbers\": {\n\t\t\"A\": null,\n\t\t\"C\": 3,\n\t},\n}\n"));
		ASSERT_THAT(IsFalse(Def().Numbers.Contains(FName(TEXT("A")))));
		Def().Numbers.Add(FName(TEXT("A")), 1.f);
		const FString Saved = Save();
		ASSERT_THAT(IsFalse(Saved.Contains(TEXT("\"A\""))));
		ASSERT_THAT(IsTrue(ReadsBackAsEdited(Saved)));
	}
};

#endif
