// Copyright Broken Rock Studios LLC. All Rights Reserved.

#include "LithosRegistry.h"
#include "LithosTestTypes.h"
#include "LithosValue.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "CQTest.h"

namespace LithosValueTestsPrivate
{
	const FName ValueGameRoot(TEXT("Game"));
	const FName ValueType(TEXT("Valued"));
}
using namespace LithosValueTestsPrivate;

/** FLithosValue (T-139): a plain number or a Curve object over a named input. */
TEST_CLASS(LithosValueTests, "BRS.Lithos.Value")
{
	FLithosRegistry Registry;

	BEFORE_EACH()
	{
		FLithosTypeDesc Desc;
		Desc.TypeName = ValueType;
		Desc.Struct = FLithosTestValueDef::StaticStruct();
		Desc.Folder = TEXT("Valued");
		FString Error;
		ASSERT_THAT(IsTrue(Registry.RegisterType(Desc, Error)));
		Registry.AddRoot(ValueGameRoot, 0);
	}

	void Add(const TCHAR* Path, const TCHAR* Text)
	{
		Registry.AddSource(ValueGameRoot, Path, Text);
	}

	const FLithosTestValueDef* Find(const TCHAR* ID) const
	{
		return Registry.FindDefinition<FLithosTestValueDef>(FName(ID));
	}

	bool HasError(const TCHAR* Substring) const
	{
		return Registry.GetErrors().ContainsByPredicate([Substring](const FLithosError& E) { return E.ToString().Contains(Substring); });
	}

	TEST_METHOD(Number_IsAConstant)
	{
		Add(TEXT("Valued/A.jsonc"), TEXT(R"({ "Damage": 55 })"));
		ASSERT_THAT(IsTrue(Registry.Build()));
		const FLithosTestValueDef* A = Find(TEXT("A"));
		ASSERT_THAT(IsTrue(A != nullptr));
		ASSERT_THAT(IsFalse(A->Damage.IsCurve()));
		ASSERT_THAT(IsTrue(A->Damage.Evaluate(0.f) == 55.f && A->Damage.Evaluate(9999.f) == 55.f));
		// An unwritten value keeps the member's default.
		ASSERT_THAT(IsTrue(A->Falloff.Evaluate(500.f) == 1.f));
	}

	TEST_METHOD(Curve_InterpolatesLinearlyAndHoldsTheEnds)
	{
		Add(TEXT("Valued/A.jsonc"), TEXT(R"({ "Falloff": { "Curve": [[0, 1.0], [1000, 1.0], [3000, 0.5]], "Input": "Distance" } })"));
		ASSERT_THAT(IsTrue(Registry.Build()));
		const FLithosValue& V = Find(TEXT("A"))->Falloff;
		ASSERT_THAT(IsTrue(V.IsCurve()));
		ASSERT_THAT(IsTrue(V.Input == FName("Distance")));
		ASSERT_THAT(IsNear(1.f, V.Evaluate(-50.f), UE_KINDA_SMALL_NUMBER));
		ASSERT_THAT(IsNear(1.f, V.Evaluate(500.f), UE_KINDA_SMALL_NUMBER));
		ASSERT_THAT(IsNear(0.75f, V.Evaluate(2000.f), UE_KINDA_SMALL_NUMBER));
		ASSERT_THAT(IsNear(0.5f, V.Evaluate(3000.f), UE_KINDA_SMALL_NUMBER));
		ASSERT_THAT(IsNear(0.5f, V.Evaluate(90000.f), UE_KINDA_SMALL_NUMBER));
	}

	TEST_METHOD(Curve_ConstantInterpolation_HoldsTheKeyBefore)
	{
		Add(TEXT("Valued/A.jsonc"), TEXT(R"({ "Damage": { "Curve": [[0, 10], [1, 20], [2, 30]], "Input": "Charge", "Interpolation": "Constant" } })"));
		ASSERT_THAT(IsTrue(Registry.Build()));
		const FLithosValue& V = Find(TEXT("A"))->Damage;
		ASSERT_THAT(IsTrue(V.Evaluate(0.99f) == 10.f));
		ASSERT_THAT(IsTrue(V.Evaluate(1.f) == 20.f));
		ASSERT_THAT(IsTrue(V.Evaluate(1.5f) == 20.f));
		ASSERT_THAT(IsTrue(V.Evaluate(5.f) == 30.f));
	}

	TEST_METHOD(Extends_ChildInheritsTheCurve_AndCanKeepTheInputWhileReplacingKeys)
	{
		Add(TEXT("Valued/Base.jsonc"), TEXT(R"({ "Abstract": true, "Falloff": { "Curve": [[0, 1], [100, 0.5]], "Input": "Distance" } })"));
		Add(TEXT("Valued/Same.jsonc"), TEXT(R"({ "Extends": "Base" })"));
		Add(TEXT("Valued/Longer.jsonc"), TEXT(R"({ "Extends": "Base", "Falloff": { "Curve": [[0, 1], [500, 0.5]] } })"));
		ASSERT_THAT(IsTrue(Registry.Build()));
		ASSERT_THAT(IsNear(0.75f, Find(TEXT("Same"))->Falloff.Evaluate(50.f), UE_KINDA_SMALL_NUMBER));
		const FLithosValue& Longer = Find(TEXT("Longer"))->Falloff;
		ASSERT_THAT(IsNear(0.75f, Longer.Evaluate(250.f), UE_KINDA_SMALL_NUMBER));
		ASSERT_THAT(IsTrue(Longer.Input == FName("Distance")));
	}

	TEST_METHOD(Extends_ANumberReplacesTheParentsCurve)
	{
		Add(TEXT("Valued/Base.jsonc"), TEXT(R"({ "Abstract": true, "Falloff": { "Curve": [[0, 1], [100, 0.5]], "Input": "Distance" } })"));
		Add(TEXT("Valued/Flat.jsonc"), TEXT(R"({ "Extends": "Base", "Falloff": 0.8 })"));
		ASSERT_THAT(IsTrue(Registry.Build()));
		const FLithosValue& V = Find(TEXT("Flat"))->Falloff;
		ASSERT_THAT(IsFalse(V.IsCurve()));
		ASSERT_THAT(IsNear(0.8f, V.Evaluate(1000.f), UE_KINDA_SMALL_NUMBER));
	}

	TEST_METHOD(Error_UnknownForm_NamesTheCurveForm)
	{
		Add(TEXT("Valued/A.jsonc"), TEXT(R"({ "Damage": { "Expr": "1 + 2" } })"));
		ASSERT_THAT(IsFalse(Registry.Build()));
		ASSERT_THAT(IsTrue(HasError(TEXT("Damage: expected a number or an object with a \"Curve\""))));
		ASSERT_THAT(IsTrue(Find(TEXT("A")) == nullptr));
	}

	TEST_METHOD(Error_StringIsNotAValue)
	{
		Add(TEXT("Valued/A.jsonc"), TEXT(R"({ "Damage": "big" })"));
		ASSERT_THAT(IsFalse(Registry.Build()));
		ASSERT_THAT(IsTrue(HasError(TEXT("Damage: expected object, got string"))));
	}

	TEST_METHOD(Error_UnsortedKeys)
	{
		Add(TEXT("Valued/A.jsonc"), TEXT(R"({ "Damage": { "Curve": [[0, 1], [10, 2], [10, 3]], "Input": "Distance" } })"));
		ASSERT_THAT(IsFalse(Registry.Build()));
		ASSERT_THAT(IsTrue(HasError(TEXT("keys must be sorted by input"))));
	}

	TEST_METHOD(Error_KeyThatIsNotAPair)
	{
		Add(TEXT("Valued/A.jsonc"), TEXT(R"({ "Damage": { "Curve": [[0, 1, 2]], "Input": "Distance" } })"));
		ASSERT_THAT(IsFalse(Registry.Build()));
		ASSERT_THAT(IsTrue(HasError(TEXT("a key is [input, value]"))));
	}

	TEST_METHOD(Error_EmptyCurve)
	{
		Add(TEXT("Valued/A.jsonc"), TEXT(R"({ "Damage": { "Curve": [], "Input": "Distance" } })"));
		ASSERT_THAT(IsFalse(Registry.Build()));
		ASSERT_THAT(IsTrue(HasError(TEXT("a curve needs at least one key"))));
	}

	TEST_METHOD(Error_UnknownInterpolationAndField)
	{
		Add(TEXT("Valued/A.jsonc"), TEXT(R"({ "Damage": { "Curve": [[0, 1]], "Interpolation": "Cubic" } })"));
		Add(TEXT("Valued/B.jsonc"), TEXT(R"({ "Damage": { "Curve": [[0, 1]], "Mode": "x" } })"));
		ASSERT_THAT(IsFalse(Registry.Build()));
		ASSERT_THAT(IsTrue(HasError(TEXT("\"Cubic\" is not a value of ELithosCurveInterp"))));
		ASSERT_THAT(IsTrue(HasError(TEXT("Damage.Mode: unknown field"))));
	}

	TEST_METHOD(CheckValueInput_AcceptsAConstantAndAnAllowedInput)
	{
		TArray<FString> Messages;
		FLithosValue Curve;
		Curve.Keys.Add({ 0.f, 1.f });
		Curve.Input = FName("Distance");
		ASSERT_THAT(IsTrue(Lithos::CheckValueInput(FLithosValue(3.f), TEXT("Falloff"), { FName("Distance") }, Messages)));
		ASSERT_THAT(IsTrue(Lithos::CheckValueInput(Curve, TEXT("Falloff"), { FName("Distance"), FName("Charge") }, Messages)));
		ASSERT_THAT(AreEqual(0, Messages.Num()));
	}

	TEST_METHOD(CheckValueInput_RejectsAnotherInputAndAMissingOne)
	{
		TArray<FString> Messages;
		FLithosValue Curve;
		Curve.Keys.Add({ 0.f, 1.f });
		Curve.Input = FName("Charge");
		ASSERT_THAT(IsFalse(Lithos::CheckValueInput(Curve, TEXT("Falloff"), { FName("Distance") }, Messages)));
		Curve.Input = NAME_None;
		ASSERT_THAT(IsFalse(Lithos::CheckValueInput(Curve, TEXT("Falloff"), { FName("Distance") }, Messages)));
		ASSERT_THAT(AreEqual(2, Messages.Num()));
		ASSERT_THAT(IsTrue(Messages[0].Contains(TEXT("\"Charge\" is not allowed here"))));
		ASSERT_THAT(IsTrue(Messages[1].Contains(TEXT("needs an \"Input\""))));
	}

	TEST_METHOD(GetValueInputs_ListsTheDeclaredInputsInOrder)
	{
		TArray<FName> Inputs;
		ASSERT_THAT(IsTrue(Lithos::GetValueInputs(FLithosTestSchemaDef::StaticStruct(), FName("Falloff"), Inputs)));
		ASSERT_THAT(AreEqual(2, Inputs.Num()));
		ASSERT_THAT(IsTrue(Inputs[0] == FName("Distance") && Inputs[1] == FName("Charge")));
		// A field that declares nothing, and a struct that is not declared at all.
		ASSERT_THAT(IsFalse(Lithos::GetValueInputs(FLithosTestSchemaDef::StaticStruct(), FName("Damage"), Inputs)));
		ASSERT_THAT(IsFalse(Lithos::GetValueInputs(FLithosTestInner::StaticStruct(), FName("Falloff"), Inputs)));
	}

	TEST_METHOD(CheckDeclaredValueInputs_UsesTheSameListAsTheSchema)
	{
		FLithosTestSchemaDef Def;
		Def.Falloff.Keys.Add({ 0.f, 1.f });
		Def.Falloff.Input = FName("Charge");
		TArray<FString> Messages;
		ASSERT_THAT(IsTrue(Lithos::CheckDeclaredValueInputs(FLithosTestSchemaDef::StaticStruct(), &Def, Messages)));
		Def.Falloff.Input = FName("Heat");
		ASSERT_THAT(IsFalse(Lithos::CheckDeclaredValueInputs(FLithosTestSchemaDef::StaticStruct(), &Def, Messages)));
		ASSERT_THAT(AreEqual(1, Messages.Num()));
		ASSERT_THAT(IsTrue(Messages[0].StartsWith(TEXT("Falloff: input \"Heat\" is not allowed here (allowed: Distance, Charge)"))));
		// A field without a declaration takes any input.
		Messages.Reset();
		Def.Falloff.Keys.Reset();
		Def.Damage.Keys.Add({ 0.f, 1.f });
		Def.Damage.Input = FName("Heat");
		ASSERT_THAT(IsTrue(Lithos::CheckDeclaredValueInputs(FLithosTestSchemaDef::StaticStruct(), &Def, Messages)));
	}

	TEST_METHOD(CheckDeclaredValueInputs_ReachesNestedStructsAndLists)
	{
		FLithosTestNestedValueDef Def;
		Def.Many.SetNum(2);
		Def.Holder.Falloff.Keys.Add({ 0.f, 1.f });
		Def.Holder.Falloff.Input = FName("Heat");
		Def.Many[1].Falloff.Keys.Add({ 0.f, 1.f });
		TArray<FString> Messages;
		ASSERT_THAT(IsFalse(Lithos::CheckDeclaredValueInputs(FLithosTestNestedValueDef::StaticStruct(), &Def, Messages)));
		ASSERT_THAT(AreEqual(2, Messages.Num()));
		ASSERT_THAT(IsTrue(Messages[0].StartsWith(TEXT("Holder.Falloff: "))));
		ASSERT_THAT(IsTrue(Messages[1].StartsWith(TEXT("Many[1].Falloff: "))));
	}

	TEST_METHOD(CheckDeclaredValueInputs_ChecksEveryItemOfAListOfValues)
	{
		FLithosTestNestedValueDef Def;
		Def.Stages.SetNum(3);
		Def.Stages[0].Keys.Add({ 0.f, 1.f });
		Def.Stages[0].Input = FName("Charge");
		Def.Stages[2].Keys.Add({ 0.f, 1.f });
		Def.Stages[2].Input = FName("Distance");
		TArray<FString> Messages;
		ASSERT_THAT(IsFalse(Lithos::CheckDeclaredValueInputs(FLithosTestNestedValueDef::StaticStruct(), &Def, Messages)));
		ASSERT_THAT(AreEqual(1, Messages.Num()));
		ASSERT_THAT(IsTrue(Messages[0].StartsWith(TEXT("Stages[2]: input \"Distance\" is not allowed here"))));
	}

	TEST_METHOD(CheckDeclaredValueInputs_AppliesABaseDeclarationToADerivedStruct)
	{
		TArray<FName> Inputs;
		ASSERT_THAT(IsTrue(Lithos::GetValueInputs(FLithosTestValueHolder::StaticStruct(), FName("Falloff"), Inputs)));
		FLithosTestDerivedValueHolder Def;
		Def.Falloff.Keys.Add({ 0.f, 1.f });
		Def.Falloff.Input = FName("Heat");
		TArray<FString> Messages;
		ASSERT_THAT(IsFalse(Lithos::CheckDeclaredValueInputs(FLithosTestDerivedValueHolder::StaticStruct(), &Def, Messages)));
		ASSERT_THAT(AreEqual(1, Messages.Num()));
		ASSERT_THAT(IsTrue(Messages[0].StartsWith(TEXT("Falloff: input \"Heat\" is not allowed here (allowed: Distance)"))));
	}

	TEST_METHOD(Registry_ChecksDeclaredInputsForATypeWithoutABakeStep)
	{
		FLithosRegistry Nested;
		FLithosTypeDesc Desc;
		Desc.TypeName = FName("Nested");
		Desc.Struct = FLithosTestNestedValueDef::StaticStruct();
		Desc.Folder = TEXT("Nested");
		FString Error;
		ASSERT_THAT(IsTrue(Nested.RegisterType(Desc, Error)));
		Nested.AddRoot(ValueGameRoot, 0);
		Nested.AddSource(ValueGameRoot, TEXT("Nested/Good.jsonc"), TEXT(R"({ "Holder": { "Falloff": { "Curve": [[0, 1], [1, 0.5]], "Input": "Distance" } } })"));
		Nested.AddSource(ValueGameRoot, TEXT("Nested/Bad.jsonc"), TEXT(R"({ "Holder": { "Falloff": { "Curve": [[0, 1], [1, 0.5]], "Input": "Heat" } } })"));
		ASSERT_THAT(IsFalse(Nested.Build()));
		ASSERT_THAT(IsTrue(Nested.FindDefinition<FLithosTestNestedValueDef>(FName("Good")) != nullptr));
		ASSERT_THAT(IsTrue(Nested.FindDefinition<FLithosTestNestedValueDef>(FName("Bad")) == nullptr));
		ASSERT_THAT(IsTrue(Nested.GetErrors().ContainsByPredicate([](const FLithosError& E) { return E.ToString().Contains(TEXT("Holder.Falloff: input \"Heat\" is not allowed here")); })));
	}
};

#endif // WITH_DEV_AUTOMATION_TESTS
