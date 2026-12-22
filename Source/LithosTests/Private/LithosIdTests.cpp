// Copyright Broken Rock Studios LLC. All Rights Reserved.

#include "LithosId.h"
#include "LithosRegistry.h"
#include "LithosTestTypes.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "CQTest.h"

namespace LithosIdTestsPrivate
{
	const FName IdGameRoot(TEXT("Game"));
	const FName IdThingType(TEXT("Thing"));
	const FName OtherType(TEXT("Other"));
}
using namespace LithosIdTestsPrivate;

// FLithosId (T-222): the option list the picker shows, the validation messages and Get<T>(). The Slate customization itself is not tested here.
TEST_CLASS(LithosIdTests, "BRS.Lithos.Id")
{
	FLithosRegistry Registry;

	BEFORE_EACH()
	{
		FString Error;
		FLithosTypeDesc Thing;
		Thing.TypeName = IdThingType;
		Thing.Struct = FLithosTestDef::StaticStruct();
		Thing.Folder = TEXT("Things");
		ASSERT_THAT(IsTrue(Registry.RegisterType(Thing, Error)));
		FLithosTypeDesc Other;
		Other.TypeName = OtherType;
		Other.Struct = FLithosTestOtherDef::StaticStruct();
		Other.Folder = TEXT("Others");
		ASSERT_THAT(IsTrue(Registry.RegisterType(Other, Error)));
		Registry.AddRoot(IdGameRoot, 0);

		Registry.AddSource(IdGameRoot, TEXT("Things/Zeta.jsonc"), TEXT(R"({ "Count": 3 })"));
		Registry.AddSource(IdGameRoot, TEXT("Things/Sub/Alpha.jsonc"), TEXT(R"({ "Count": 4 })"));
		Registry.AddSource(IdGameRoot, TEXT("Things/Base.jsonc"), TEXT(R"({ "Abstract": true, "Count": 1 })"));
		Registry.AddSource(IdGameRoot, TEXT("Things/Broken.jsonc"), TEXT(R"({ "Count": "many" })"));
		Registry.AddSource(IdGameRoot, TEXT("Others/Pistol.jsonc"), TEXT(R"({ "Value": 9 })"));
		Registry.Build();
	}

	TEST_METHOD(Options_AreConcreteBuiltRecordsOfTheTypeSorted)
	{
		const TArray<FName> Options = Lithos::GetIdOptions(Registry, IdThingType);
		ASSERT_THAT(AreEqual(2, Options.Num()));
		ASSERT_THAT(AreEqual(FName("Alpha"), Options[0]));
		ASSERT_THAT(AreEqual(FName("Zeta"), Options[1]));
	}

	TEST_METHOD(Options_OtherTypesAreNotMixedIn)
	{
		const TArray<FName> Options = Lithos::GetIdOptions(Registry, OtherType);
		ASSERT_THAT(AreEqual(1, Options.Num()));
		ASSERT_THAT(AreEqual(FName("Pistol"), Options[0]));
	}

	TEST_METHOD(Options_UnknownTypeIsEmpty)
	{
		ASSERT_THAT(AreEqual(0, Lithos::GetIdOptions(Registry, FName("Nope")).Num()));
	}

	TEST_METHOD(Validate_BuiltRecordIsFine)
	{
		ASSERT_THAT(IsTrue(Lithos::ValidateId(Registry, IdThingType, FLithosId(FName("Zeta"))).IsEmpty()));
	}

	TEST_METHOD(Validate_IdsOwnTypeCanReplaceThePropertysType)
	{
		ASSERT_THAT(IsTrue(Lithos::ValidateId(Registry, NAME_None, FLithosId(OtherType, FName("Pistol"))).IsEmpty()));
		ASSERT_THAT(IsTrue(Lithos::ValidateId(Registry, OtherType, FLithosId(OtherType, FName("Pistol"))).IsEmpty()));
	}

	TEST_METHOD(Validate_UnknownIdNamesTheTypeAndTheId)
	{
		const FString Message = Lithos::ValidateId(Registry, IdThingType, FLithosId(FName("Zetta")));
		ASSERT_THAT(IsTrue(Message.Contains(TEXT("no Thing record named 'Zetta'"))));
	}

	TEST_METHOD(Validate_IdOfAnotherTypeSaysWhichType)
	{
		const FString Message = Lithos::ValidateId(Registry, IdThingType, FLithosId(FName("Pistol")));
		ASSERT_THAT(IsTrue(Message.Contains(TEXT("'Pistol' is a Other record, not a Thing"))));
	}

	TEST_METHOD(Validate_IdTypedDifferentlyFromTheProperty)
	{
		const FString Message = Lithos::ValidateId(Registry, IdThingType, FLithosId(OtherType, FName("Pistol")));
		ASSERT_THAT(IsTrue(Message.Contains(TEXT("typed Other"))));
		ASSERT_THAT(IsTrue(Message.Contains(TEXT("takes Thing"))));
	}

	TEST_METHOD(Validate_AbstractRecordIsReported)
	{
		const FString Message = Lithos::ValidateId(Registry, IdThingType, FLithosId(FName("Base")));
		ASSERT_THAT(IsTrue(Message.Contains(TEXT("abstract"))));
	}

	TEST_METHOD(Validate_UnknownTypeIsReported)
	{
		const FString Message = Lithos::ValidateId(Registry, FName("Nope"), FLithosId(FName("Zeta")));
		ASSERT_THAT(IsTrue(Message.Contains(TEXT("unknown record type Nope"))));
	}

	TEST_METHOD(Validate_NoTypeAnywhereIsReported)
	{
		const FString Message = Lithos::ValidateId(Registry, NAME_None, FLithosId(FName("Zeta")));
		ASSERT_THAT(IsTrue(Message.Contains(TEXT("no record type"))));
	}

	TEST_METHOD(Validate_NoneIsAProblemUnlessAllowed)
	{
		ASSERT_THAT(IsFalse(Lithos::ValidateId(Registry, IdThingType, FLithosId()).IsEmpty()));
		ASSERT_THAT(IsTrue(Lithos::ValidateId(Registry, IdThingType, FLithosId(), /*bAllowNone*/ true).IsEmpty()));
	}

	TEST_METHOD(Get_ReturnsTheDefinitionByStructOrByType)
	{
		const FLithosTestDef* ByStruct = FLithosId(FName("Alpha")).Get<FLithosTestDef>(Registry);
		ASSERT_THAT(IsTrue(ByStruct != nullptr));
		ASSERT_THAT(AreEqual(4, ByStruct->Count));

		const FLithosTestDef* ByPropertyType = FLithosId(FName("Zeta")).Get<FLithosTestDef>(IdThingType, Registry);
		ASSERT_THAT(IsTrue(ByPropertyType != nullptr));
		ASSERT_THAT(AreEqual(3, ByPropertyType->Count));

		const FLithosTestOtherDef* Typed = FLithosId(OtherType, FName("Pistol")).Get<FLithosTestOtherDef>(Registry);
		ASSERT_THAT(IsTrue(Typed != nullptr));
		ASSERT_THAT(AreEqual(9, Typed->Value));
	}

	TEST_METHOD(Get_IsNullForUnknownAbstractNoneOrWrongStruct)
	{
		ASSERT_THAT(IsTrue(FLithosId(FName("Nope")).Get<FLithosTestDef>(Registry) == nullptr));
		ASSERT_THAT(IsTrue(FLithosId(FName("Base")).Get<FLithosTestDef>(Registry) == nullptr));
		ASSERT_THAT(IsTrue(FLithosId().Get<FLithosTestDef>(Registry) == nullptr));
		ASSERT_THAT(IsTrue(FLithosId(FName("Pistol")).Get<FLithosTestDef>(Registry) == nullptr));
		ASSERT_THAT(IsTrue(FLithosId(FName("Pistol")).Get<FLithosTestDef>(IdThingType, Registry) == nullptr));
	}

	TEST_METHOD(Id_ToKeyPrefersItsOwnType)
	{
		ASSERT_THAT(IsTrue(FLithosId(FName("A")).ToKey(IdThingType) == FLithosKey(IdThingType, FName("A"))));
		ASSERT_THAT(IsTrue(FLithosId(OtherType, FName("A")).ToKey(IdThingType) == FLithosKey(OtherType, FName("A"))));
	}
};
#endif
