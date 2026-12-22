// Copyright Broken Rock Studios LLC. All Rights Reserved.

#include "LithosExample.h"
#include "LithosJson.h"
#include "LithosRegistry.h"
#include "LithosSchema.h"
#include "LithosTestTypes.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "CQTest.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace LithosSchemaTestsPrivate
{
	const FName SchemaTestType(TEXT("SchemaTest"));
}
using namespace LithosSchemaTestsPrivate;

/** JSON Schema generated from reflection, and the validator that checks files against it (T-141). */
TEST_CLASS(LithosSchemaTests, "BRS.Lithos.Schema")
{
	FLithosRegistry Registry;
	FRockJsonNode Schema;

	BEFORE_EACH()
	{
		FLithosTypeDesc Desc;
		Desc.TypeName = SchemaTestType;
		Desc.Struct = FLithosTestSchemaDef::StaticStruct();
		Desc.Folder = TEXT("SchemaTests");
		Desc.TextFields = { FName("DisplayName") };
		FString Error;
		ASSERT_THAT(IsTrue(Registry.RegisterType(Desc, Error)));
		TArray<FLithosError> Errors;
		ASSERT_THAT(IsTrue(Lithos::ParseJsonc(Lithos::BuildSchemaText(*Registry.FindType(SchemaTestType)), TEXT("schema"), Schema, Errors)));
	}

	/** Problems of Text checked against the schema, one string per problem. */
	TArray<FString> Check(const TCHAR* Text)
	{
		FRockJsonNode Value;
		TArray<FLithosError> Errors;
		TArray<FString> Out;
		if (!Lithos::ParseJsonc(Text, TEXT("record"), Value, Errors))
		{
			Out.Add(TEXT("does not parse"));
			return Out;
		}
		Lithos::ValidateAgainstSchema(Schema, Value, Errors);
		for (const FLithosError& Error : Errors)
		{
			Out.Add(Error.ToString());
		}
		return Out;
	}

	static bool Has(const TArray<FString>& Problems, const TCHAR* Substring)
	{
		return Problems.ContainsByPredicate([Substring](const FString& Problem) { return Problem.Contains(Substring); });
	}

	TEST_METHOD(Text_IsStableAndEndsWithANewline)
	{
		const FLithosTypeDesc& Desc = *Registry.FindType(SchemaTestType);
		const FString First = Lithos::BuildSchemaText(Desc);
		ASSERT_THAT(IsTrue(First == Lithos::BuildSchemaText(Desc)));
		ASSERT_THAT(IsTrue(First.EndsWith(TEXT("}\n"))));
		ASSERT_THAT(IsTrue(Lithos::SchemaFileName(Desc) == TEXT("SchemaTest.schema.jsonc")));
	}

	TEST_METHOD(ReservedKeysAndEveryMemberAreProperties)
	{
		const FRockJsonNode* Properties = Schema.FindField(TEXT("properties"));
		ASSERT_THAT(IsTrue(Properties != nullptr));
		for (const TCHAR* Name : { TEXT("$schema"), TEXT("Extends"), TEXT("Abstract"), TEXT("Patch"), TEXT("TextKeys"), TEXT("Power"), TEXT("Count"), TEXT("Mode"), TEXT("Kind"), TEXT("Kinds"), TEXT("Damage"), TEXT("Falloff"), TEXT("List") })
		{
			if (!Properties->FindField(Name))
			{
				AddError(FString::Printf(TEXT("no property %s"), Name));
			}
		}
		// Members follow the reserved keys in declaration order, so a diff of the file follows a diff of the struct.
		ASSERT_THAT(IsTrue(Properties->FindFieldIndex(TEXT("Power")) < Properties->FindFieldIndex(TEXT("Count"))));
		ASSERT_THAT(IsTrue(Properties->FindFieldIndex(TEXT("Count")) < Properties->FindFieldIndex(TEXT("List"))));
	}

	TEST_METHOD(Accepts_ARecordUsingEveryKind)
	{
		const TArray<FString> Problems = Check(TEXT(R"({
			"$schema": "../Schema/SchemaTest.schema.jsonc", "Extends": "Other", "Abstract": false, "Patch": true,
			"TextKeys": { "DisplayName": "Shared.Name" },
			"Power": 0.25, "Count": 3, "Mode": "Burst",
			"Kind": "Test.Lithos.Alpha", "Kinds": ["Test.Lithos.Alpha", ""],
			"Damage": { "Curve": [[0, 1], [10, 0.5]], "Input": "Distance", "Interpolation": "Constant" },
			"List": [ { "A": 1.5, "Keys": [1, 2] } ],
		})"));
		ASSERT_THAT(AreEqual(0, Problems.Num()));
		ASSERT_THAT(AreEqual(0, Check(TEXT("{}")).Num()));
		ASSERT_THAT(AreEqual(0, Check(TEXT(R"({ "Damage": 12 })")).Num()));
	}

	TEST_METHOD(Rejects_UnknownFieldsAndWrongTypes)
	{
		ASSERT_THAT(IsTrue(Has(Check(TEXT(R"({ "Pwer": 1 })")), TEXT("Pwer: unknown field"))));
		ASSERT_THAT(IsTrue(Has(Check(TEXT(R"({ "Power": "high" })")), TEXT("Power: expected number"))));
		ASSERT_THAT(IsTrue(Has(Check(TEXT(R"({ "Count": 1.5 })")), TEXT("Count: expected integer"))));
		ASSERT_THAT(IsTrue(Has(Check(TEXT(R"({ "List": [ { "Bogus": 1 } ] })")), TEXT("List[0].Bogus: unknown field"))));
		ASSERT_THAT(IsTrue(Has(Check(TEXT(R"({ "TextKeys": { "Other": "x" } })")), TEXT("TextKeys.Other: unknown field"))));
	}

	TEST_METHOD(Clamps_ComeFromTheMetadata)
	{
		ASSERT_THAT(IsTrue(Has(Check(TEXT(R"({ "Power": 1.5 })")), TEXT("above the maximum 1"))));
		ASSERT_THAT(IsTrue(Has(Check(TEXT(R"({ "Power": -0.1 })")), TEXT("below the minimum 0"))));
		ASSERT_THAT(IsTrue(Has(Check(TEXT(R"({ "Count": 0 })")), TEXT("below the minimum 1"))));
		ASSERT_THAT(AreEqual(0, Check(TEXT(R"({ "Power": 1, "Count": 1 })")).Num()));
	}

	TEST_METHOD(Enums_ListTheirNames)
	{
		ASSERT_THAT(IsTrue(Has(Check(TEXT(R"({ "Mode": "Sprint" })")), TEXT("is not one of: Single, Burst"))));
		ASSERT_THAT(IsTrue(Has(Check(TEXT(R"({ "Mode": 1 })")), TEXT("Mode: expected string"))));
	}

	TEST_METHOD(TagCategories_BecomeAPattern)
	{
		ASSERT_THAT(AreEqual(0, Check(TEXT(R"({ "Kind": "Other.Cat.Deep.Er" })")).Num()));
		ASSERT_THAT(AreEqual(0, Check(TEXT(R"({ "Kind": "Test.Lithos" })")).Num()));
		ASSERT_THAT(IsTrue(Has(Check(TEXT(R"({ "Kind": "Impact.Type.Bullet" })")), TEXT("does not match"))));
		// "Test.LithosX" shares a prefix with the category but is not under it.
		ASSERT_THAT(IsTrue(Has(Check(TEXT(R"({ "Kind": "Test.LithosX.A" })")), TEXT("does not match"))));
		// An array of tags takes the category of the array property.
		ASSERT_THAT(IsTrue(Has(Check(TEXT(R"({ "Kinds": ["Other.Cat.A"] })")), TEXT("Kinds[0]"))));
	}

	TEST_METHOD(Values_AreANumberOrACurveObject)
	{
		ASSERT_THAT(IsTrue(Has(Check(TEXT(R"({ "Damage": "lots" })")), TEXT("expected number or object"))));
		ASSERT_THAT(IsTrue(Has(Check(TEXT(R"({ "Damage": { "Input": "Distance" } })")), TEXT("missing required field \"Curve\""))));
		ASSERT_THAT(IsTrue(Has(Check(TEXT(R"({ "Damage": { "Curve": [] } })")), TEXT("at least 1"))));
		ASSERT_THAT(IsTrue(Has(Check(TEXT(R"({ "Damage": { "Curve": [[0, 1, 2]] } })")), TEXT("at most 2"))));
		ASSERT_THAT(IsTrue(Has(Check(TEXT(R"({ "Damage": { "Curve": [[0, 1]], "Scale": 2 } })")), TEXT("Damage.Scale: unknown field"))));
		ASSERT_THAT(IsTrue(Has(Check(TEXT(R"({ "Damage": { "Curve": [[0, 1]], "Interpolation": "Cubic" } })")), TEXT("is not one of: Linear, Constant"))));
	}

	TEST_METHOD(ValueInputs_AreListedExactlyAsDeclared)
	{
		const FRockJsonNode* Definitions = Schema.FindField(TEXT("definitions"));
		ASSERT_THAT(IsTrue(Definitions != nullptr));
		const FRockJsonNode* Declared = Definitions->FindField(TEXT("LithosValue_Distance_Charge"));
		ASSERT_THAT(IsTrue(Declared != nullptr));
		const FRockJsonNode* Names = Declared->FindField(TEXT("oneOf"))->Items[1].FindField(TEXT("properties"))->FindField(TEXT("Input"))->FindField(TEXT("enum"));
		ASSERT_THAT(IsTrue(Names != nullptr));
		ASSERT_THAT(AreEqual(2, Names->Items.Num()));
		ASSERT_THAT(IsTrue(Names->Items[0].String == TEXT("Distance") && Names->Items[1].String == TEXT("Charge")));
		// A field that declares nothing keeps the open definition.
		const FRockJsonNode* Open = Definitions->FindField(TEXT("LithosValue"));
		ASSERT_THAT(IsTrue(Open != nullptr));
		ASSERT_THAT(IsTrue(Open->FindField(TEXT("oneOf"))->Items[1].FindField(TEXT("properties"))->FindField(TEXT("Input"))->FindField(TEXT("enum")) == nullptr));
	}

	TEST_METHOD(ValueInputs_RejectAnInputTheFieldDoesNotDeclare)
	{
		ASSERT_THAT(AreEqual(0, Check(TEXT(R"({ "Falloff": { "Curve": [[0, 1]], "Input": "Distance" } })")).Num()));
		ASSERT_THAT(AreEqual(0, Check(TEXT(R"({ "Falloff": { "Curve": [[0, 1]], "Input": "Charge" } })")).Num()));
		ASSERT_THAT(IsTrue(Has(Check(TEXT(R"({ "Falloff": { "Curve": [[0, 1]], "Input": "Heat" } })")), TEXT("is not one of: Distance, Charge"))));
		// The undeclared field still takes any input.
		ASSERT_THAT(AreEqual(0, Check(TEXT(R"({ "Damage": { "Curve": [[0, 1]], "Input": "Heat" } })")).Num()));
	}

	TEST_METHOD(Errors_CarryTheLineOfTheValue)
	{
		FRockJsonNode Value;
		TArray<FLithosError> Errors;
		ASSERT_THAT(IsTrue(Lithos::ParseJsonc(TEXT("{\n\t\"Power\": 0.5,\n\t\"Count\": 0\n}"), TEXT("rec.jsonc"), Value, Errors)));
		ASSERT_THAT(IsFalse(Lithos::ValidateAgainstSchema(Schema, Value, Errors)));
		ASSERT_THAT(AreEqual(1, Errors.Num()));
		ASSERT_THAT(AreEqual(3, Errors[0].Line));
		ASSERT_THAT(IsTrue(Errors[0].File == TEXT("rec.jsonc")));
	}

	TEST_METHOD(AKeywordItDoesNotKnow_IsReportedNotIgnored)
	{
		FRockJsonNode OtherSchema;
		FRockJsonNode Value;
		TArray<FLithosError> Errors;
		ASSERT_THAT(IsTrue(Lithos::ParseJsonc(TEXT(R"({ "type": "object", "anyOf": [] })"), TEXT("s"), OtherSchema, Errors)));
		ASSERT_THAT(IsTrue(Lithos::ParseJsonc(TEXT("{}"), TEXT("v"), Value, Errors)));
		ASSERT_THAT(IsFalse(Lithos::ValidateAgainstSchema(OtherSchema, Value, Errors)));
		ASSERT_THAT(IsTrue(Errors.Num() > 0 && Errors[0].Message.Contains(TEXT("anyOf"))));
	}

	TEST_METHOD(TextKeysAndValueDefinition_AppearOnlyWhenTheTypeNeedsThem)
	{
		FLithosRegistry Local;
		FString Error;
		ASSERT_THAT(IsTrue(Lithos::RegisterBuiltInTypes(Local, Error)));
		FLithosTypeDesc Desc;
		Desc.TypeName = TEXT("Plain");
		Desc.Struct = FLithosTestOtherDef::StaticStruct();
		Desc.Folder = TEXT("Plain");
		ASSERT_THAT(IsTrue(Local.RegisterType(Desc, Error)));
		FRockJsonNode Plain;
		FRockJsonNode Example;
		TArray<FLithosError> Errors;
		ASSERT_THAT(IsTrue(Lithos::ParseJsonc(Lithos::BuildSchemaText(*Local.FindType(TEXT("Plain"))), TEXT("p"), Plain, Errors)));
		ASSERT_THAT(IsTrue(Lithos::ParseJsonc(Lithos::BuildSchemaText(*Local.FindType(Lithos::ExampleTypeName)), TEXT("e"), Example, Errors)));
		// The example lists text fields, the plain type does not.
		ASSERT_THAT(IsTrue(Plain.FindField(TEXT("properties"))->FindField(TEXT("TextKeys")) == nullptr));
		ASSERT_THAT(IsTrue(Example.FindField(TEXT("properties"))->FindField(TEXT("TextKeys")) != nullptr));
		// Only a type with a FLithosValue member carries its definition.
		ASSERT_THAT(IsTrue(Plain.FindField(TEXT("definitions")) == nullptr));
		ASSERT_THAT(IsTrue(Schema.FindField(TEXT("definitions")) != nullptr));
	}

	TEST_METHOD(TheSchemaFolder_CannotBeARecordFolder)
	{
		FLithosTypeDesc Desc;
		Desc.TypeName = TEXT("Clash");
		Desc.Struct = FLithosTestOtherDef::StaticStruct();
		Desc.Folder = Lithos::SchemaFolder;
		FString Error;
		ASSERT_THAT(IsFalse(Registry.RegisterType(Desc, Error)));
		ASSERT_THAT(IsTrue(Error.Contains(TEXT("schemas"))));
	}

	TEST_METHOD(WriteSchemas_WritesOneFilePerTypeThatMatchesTheText)
	{
		const FString Directory = FPaths::ProjectSavedDir() / TEXT("Automation/LithosSchemaTest") / FGuid::NewGuid().ToString();
		const TArray<FString> Written = Lithos::WriteSchemas(Registry, Directory);
		ASSERT_THAT(AreEqual(1, Written.Num()));
		FString OnDisk;
		ASSERT_THAT(IsTrue(FFileHelper::LoadFileToString(OnDisk, *Written[0])));
		ASSERT_THAT(IsTrue(OnDisk == Lithos::BuildSchemaText(*Registry.FindType(SchemaTestType))));
		ASSERT_THAT(IsTrue(FPaths::GetCleanFilename(Written[0]) == TEXT("SchemaTest.schema.jsonc")));
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
	}

	TEST_METHOD(Reference_CountsTheFoldersBelowTheDataRoot)
	{
		const FLithosTypeDesc& Desc = *Registry.FindType(SchemaTestType);
		ASSERT_THAT(IsTrue(Lithos::SchemaReference(Desc, TEXT("SchemaTests/A.jsonc")) == TEXT("../Schema/SchemaTest.schema.jsonc")));
		ASSERT_THAT(IsTrue(Lithos::SchemaReference(Desc, TEXT("SchemaTests/Deep/Er/A.jsonc")) == TEXT("../../../Schema/SchemaTest.schema.jsonc")));
	}
};

#endif // WITH_DEV_AUTOMATION_TESTS
