// Copyright Broken Rock Studios LLC. All Rights Reserved.

#include "LithosEdit.h"
#include "LithosRegistry.h"
#include "LithosSchema.h"
#include "LithosTestTypes.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "CQTest.h"

namespace LithosMathTestsPrivate
{
	const FName GameRoot(TEXT("Game"));
	const FName MathType(TEXT("Mathed"));
}

/** FVector, FRotator, FLinearColor and FColor members (T-1018): `[X, Y, Z]`, `[Pitch, Yaw, Roll]`, "RRGGBB" / "RRGGBBAA". */
TEST_CLASS(LithosMathTests, "BRS.Lithos.Math")
{
	FLithosRegistry Registry;

	BEFORE_EACH()
	{
		FLithosTypeDesc Desc;
		Desc.TypeName = LithosMathTestsPrivate::MathType;
		Desc.Struct = FLithosTestMathDef::StaticStruct();
		Desc.Folder = TEXT("Mathed");
		FString Error;
		ASSERT_THAT(IsTrue(Registry.RegisterType(Desc, Error)));
		Registry.AddRoot(LithosMathTestsPrivate::GameRoot, 0);
	}

	void Add(const TCHAR* Path, const TCHAR* Text)
	{
		Registry.AddSource(LithosMathTestsPrivate::GameRoot, Path, Text);
	}

	const FLithosTestMathDef* Find(const TCHAR* ID) const
	{
		return Registry.FindDefinition<FLithosTestMathDef>(FName(ID));
	}

	bool HasError(const TCHAR* Substring) const
	{
		return Registry.GetErrors().ContainsByPredicate([Substring](const FLithosError& E) { return E.ToString().Contains(Substring); });
	}

	TEST_METHOD(Members_ReadFromArraysAndHexStrings)
	{
		Add(TEXT("Mathed/A.jsonc"), TEXT(R"({ "Offset": [10, -20.5, 120], "Rotation": [5, 90, -15], "Light": "FF6A00", "Tint": "11223380", "Points": [[1, 2, 3], [4, 5, 6]] })"));
		ASSERT_THAT(IsTrue(Registry.Build()));
		const FLithosTestMathDef* A = Find(TEXT("A"));
		ASSERT_THAT(IsTrue(A != nullptr));
		ASSERT_THAT(IsTrue(A->Offset == FVector(10.0, -20.5, 120.0)));
		ASSERT_THAT(IsTrue(A->Rotation == FRotator(5.0, 90.0, -15.0)));
		ASSERT_THAT(IsTrue(A->Light.ToFColorSRGB() == FColor(0xFF, 0x6A, 0x00, 255)));
		ASSERT_THAT(IsTrue(A->Tint == FColor(0x11, 0x22, 0x33, 0x80)));
		ASSERT_THAT(IsTrue(A->Points.Num() == 2 && A->Points[1] == FVector(4.0, 5.0, 6.0)));
	}

	TEST_METHOD(Unwritten_KeepsTheMemberDefault)
	{
		Add(TEXT("Mathed/A.jsonc"), TEXT("{}"));
		ASSERT_THAT(IsTrue(Registry.Build()));
		ASSERT_THAT(IsTrue(Find(TEXT("A"))->Offset == FVector(1.0, 2.0, 3.0)));
	}

	TEST_METHOD(HexColor_IsCaseInsensitiveAndAlphaDefaultsToOpaque)
	{
		Add(TEXT("Mathed/A.jsonc"), TEXT(R"({ "Tint": "abCDef" })"));
		ASSERT_THAT(IsTrue(Registry.Build()));
		ASSERT_THAT(IsTrue(Find(TEXT("A"))->Tint == FColor(0xAB, 0xCD, 0xEF, 255)));
	}

	TEST_METHOD(BadVector_NamesTheFieldAndTheShape)
	{
		Add(TEXT("Mathed/A.jsonc"), TEXT(R"({ "Offset": [1, 2] })"));
		Add(TEXT("Mathed/B.jsonc"), TEXT(R"({ "Offset": [1, "two", 3] })"));
		Add(TEXT("Mathed/C.jsonc"), TEXT(R"({ "Offset": { "X": 1, "Y": 2, "Z": 3 } })"));
		Add(TEXT("Mathed/D.jsonc"), TEXT(R"({ "Rotation": [1, 2, 3, 4] })"));
		ASSERT_THAT(IsFalse(Registry.Build()));
		ASSERT_THAT(IsTrue(HasError(TEXT("Offset: expected three numbers [X, Y, Z]"))));
		ASSERT_THAT(IsTrue(HasError(TEXT("Offset: expected array, got object"))));
		ASSERT_THAT(IsTrue(HasError(TEXT("Rotation: expected three numbers [Pitch, Yaw, Roll]"))));
		ASSERT_THAT(IsTrue(Find(TEXT("A")) == nullptr && Find(TEXT("B")) == nullptr && Find(TEXT("C")) == nullptr && Find(TEXT("D")) == nullptr));
	}

	TEST_METHOD(BadColor_IsAnErrorWithTheText)
	{
		Add(TEXT("Mathed/A.jsonc"), TEXT(R"({ "Tint": "#FF0000" })"));
		Add(TEXT("Mathed/B.jsonc"), TEXT(R"({ "Tint": "FF00" })"));
		Add(TEXT("Mathed/C.jsonc"), TEXT(R"({ "Light": "GG0000" })"));
		Add(TEXT("Mathed/D.jsonc"), TEXT(R"({ "Light": [1, 0, 0] })"));
		ASSERT_THAT(IsFalse(Registry.Build()));
		ASSERT_THAT(IsTrue(HasError(TEXT("\"#FF0000\" is not a color"))));
		ASSERT_THAT(IsTrue(HasError(TEXT("\"FF00\" is not a color"))));
		ASSERT_THAT(IsTrue(HasError(TEXT("\"GG0000\" is not a color"))));
		ASSERT_THAT(IsTrue(HasError(TEXT("Light: expected string, got array"))));
	}

	TEST_METHOD(Extends_ChildReplacesAWholeVector)
	{
		Add(TEXT("Mathed/Base.jsonc"), TEXT(R"({ "Offset": [1, 1, 1], "Tint": "FF0000" })"));
		Add(TEXT("Mathed/Child.jsonc"), TEXT(R"({ "Extends": "Base", "Offset": [0, 0, 9] })"));
		ASSERT_THAT(IsTrue(Registry.Build()));
		const FLithosTestMathDef* Child = Find(TEXT("Child"));
		ASSERT_THAT(IsTrue(Child != nullptr));
		ASSERT_THAT(IsTrue(Child->Offset == FVector(0.0, 0.0, 9.0)));
		ASSERT_THAT(IsTrue(Child->Tint == FColor(255, 0, 0, 255)));
	}

	TEST_METHOD(StructToNode_RoundTripsThroughText)
	{
		Add(TEXT("Mathed/A.jsonc"), TEXT(R"({ "Offset": [0.25, -3, 100], "Rotation": [0, 45, 0], "Light": "336699", "Tint": "AABBCC7F" })"));
		ASSERT_THAT(IsTrue(Registry.Build()));
		const FLithosTestMathDef* A = Find(TEXT("A"));
		ASSERT_THAT(IsTrue(A != nullptr));
		const FRockJsonNode Node = Lithos::StructToNode(FLithosTestMathDef::StaticStruct(), A);
		const FRockJsonNode* Light = Node.FindField(TEXT("Light"));
		const FRockJsonNode* Tint = Node.FindField(TEXT("Tint"));
		const FRockJsonNode* Offset = Node.FindField(TEXT("Offset"));
		ASSERT_THAT(IsTrue(Light && Tint && Offset));
		ASSERT_THAT(IsTrue(Light->String == TEXT("336699")));
		ASSERT_THAT(IsTrue(Tint->String == TEXT("AABBCC7F")));
		ASSERT_THAT(IsTrue(Offset->Items.Num() == 3 && Offset->Items[0].Number == 0.25 && Offset->Items[1].Number == -3.0));
	}

	TEST_METHOD(Schema_DescribesEachMemberShape)
	{
		const FString Text = Lithos::BuildSchemaText(*Registry.FindType(LithosMathTestsPrivate::MathType));
		FRockJsonNode Schema;
		TArray<FLithosError> Errors;
		ASSERT_THAT(IsTrue(Lithos::ParseJsonc(Text, TEXT("schema"), Schema, Errors)));
		const auto Problems = [&Schema](const TCHAR* Record)
		{
			FRockJsonNode Value;
			TArray<FLithosError> Errs;
			Lithos::ParseJsonc(Record, TEXT("record"), Value, Errs);
			Lithos::ValidateAgainstSchema(Schema, Value, Errs);
			return Errs.Num();
		};
		ASSERT_THAT(IsTrue(Problems(TEXT(R"({ "Offset": [1, 2, 3], "Rotation": [0, 0, 0], "Light": "FF6A00", "Tint": "FF6A0080" })")) == 0));
		ASSERT_THAT(IsTrue(Problems(TEXT(R"({ "Offset": [1, 2] })")) > 0));
		ASSERT_THAT(IsTrue(Problems(TEXT(R"({ "Offset": [1, 2, 3, 4] })")) > 0));
		ASSERT_THAT(IsTrue(Problems(TEXT(R"({ "Offset": { "X": 1 } })")) > 0));
		ASSERT_THAT(IsTrue(Problems(TEXT(R"({ "Light": "#FF6A00" })")) > 0));
		ASSERT_THAT(IsTrue(Problems(TEXT(R"({ "Tint": "FF6A0" })")) > 0));
		ASSERT_THAT(IsTrue(Problems(TEXT(R"({ "Points": [[1, 2, 3], [1, 2]] })")) > 0));
	}
};
#endif
