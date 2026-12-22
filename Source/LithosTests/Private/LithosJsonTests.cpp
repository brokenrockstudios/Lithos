// Copyright Broken Rock Studios LLC. All Rights Reserved.

#include "LithosJson.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "CQTest.h"

TEST_CLASS(LithosJsonTests, "BRS.Lithos.Jsonc")
{
	TArray<FLithosError> Errors;
	FRockJsonNode Root;

	bool Parse(const FString& Text) { return Lithos::ParseJsonc(Text, TEXT("test.jsonc"), Root, Errors); }

	TEST_METHOD(Parse_PlainObject_KeepsFieldsInFileOrder)
	{
		ASSERT_THAT(IsTrue(Parse(TEXT(R"({ "B": 1, "A": "x", "C": [true, null] })"))));
		ASSERT_THAT(AreEqual(3, Root.Keys.Num()));
		ASSERT_THAT(AreEqual(FString(TEXT("B")), Root.Keys[0]));
		ASSERT_THAT(AreEqual(FString(TEXT("A")), Root.Keys[1]));
		ASSERT_THAT(IsTrue(Root.FindField(TEXT("B"))->Number == 1.0));
		ASSERT_THAT(AreEqual(FString(TEXT("x")), Root.FindField(TEXT("A"))->String));
		const FRockJsonNode* Array = Root.FindField(TEXT("C"));
		ASSERT_THAT(AreEqual(2, Array->Items.Num()));
		ASSERT_THAT(IsTrue(Array->Items[0].bBool));
		ASSERT_THAT(IsTrue(Array->Items[1].Type == FRockJsonNode::EType::Null));
	}

	TEST_METHOD(Parse_CommentsAndTrailingCommas_AreAccepted)
	{
		const FString Text = TEXT(R"(// leading comment
{
	/* block
	   comment */
	"A": 1, // why: playtest
	"List": [1, 2, 3,],
	"Obj": { "X": 2, },
}
// trailing comment)");
		ASSERT_THAT(IsTrue(Parse(Text)));
		ASSERT_THAT(AreEqual(3, Root.FindField(TEXT("List"))->Items.Num()));
		ASSERT_THAT(IsTrue(Root.FindField(TEXT("Obj"))->FindField(TEXT("X"))->Number == 2.0));
	}

	TEST_METHOD(Parse_CommentMarkersInsideStrings_AreKept)
	{
		ASSERT_THAT(IsTrue(Parse(TEXT(R"({ "Url": "a//b", "Block": "x/*y*/z" })"))));
		ASSERT_THAT(AreEqual(FString(TEXT("a//b")), Root.FindField(TEXT("Url"))->String));
		ASSERT_THAT(AreEqual(FString(TEXT("x/*y*/z")), Root.FindField(TEXT("Block"))->String));
	}

	TEST_METHOD(Parse_ValuesRememberTheirLine)
	{
		ASSERT_THAT(IsTrue(Parse(TEXT("{\n\"A\": 1,\n\n// c\n\"B\": {\n  \"C\": 3\n}\n}"))));
		ASSERT_THAT(AreEqual(2, Root.FindField(TEXT("A"))->Line));
		ASSERT_THAT(AreEqual(5, Root.FindField(TEXT("B"))->Line));
		ASSERT_THAT(AreEqual(6, Root.FindField(TEXT("B"))->FindField(TEXT("C"))->Line));
	}

	/** Built from pieces so the escape sequences reach the parser as written in a file. */
	static FString NumbersText()
	{
		const FString Slash = TEXT("\\");
		return TEXT("{ \"N\": -1.5e2, \"Z\": 0, \"S\": \"a") + Slash + TEXT("n") + Slash + TEXT("t") + Slash + TEXT("\"")
			+ Slash + Slash + Slash + TEXT("u0041\" }");
	}

	TEST_METHOD(Parse_NumbersAndEscapes)
	{
		ASSERT_THAT(IsTrue(Parse(NumbersText())));
		ASSERT_THAT(IsTrue(Root.FindField(TEXT("N"))->Number == -150.0));
		ASSERT_THAT(IsTrue(Root.FindField(TEXT("Z"))->Number == 0.0));
		ASSERT_THAT(AreEqual(FString(TEXT("a\n\t\"\\A")), Root.FindField(TEXT("S"))->String));
	}

	TEST_METHOD(Parse_DuplicateField_FailsWithTheLineOfTheSecond)
	{
		ASSERT_THAT(IsFalse(Parse(TEXT("{\n\"A\": 1,\n\"A\": 2\n}"))));
		ASSERT_THAT(AreEqual(1, Errors.Num()));
		ASSERT_THAT(AreEqual(3, Errors[0].Line));
		ASSERT_THAT(IsTrue(Errors[0].Message.Contains(TEXT("duplicate field \"A\""))));
	}

	TEST_METHOD(Parse_DuplicateFieldInNestedObject_Fails)
	{
		ASSERT_THAT(IsFalse(Parse(TEXT(R"({ "O": { "X": 1, "X": 2 } })"))));
		ASSERT_THAT(AreEqual(1, Errors.Num()));
	}

	TEST_METHOD(Parse_MalformedText_ReportsTheLine)
	{
		ASSERT_THAT(IsFalse(Parse(TEXT("{\n\"A\": 1\n\"B\": 2\n}"))));
		ASSERT_THAT(AreEqual(1, Errors.Num()));
		ASSERT_THAT(AreEqual(3, Errors[0].Line));
		ASSERT_THAT(AreEqual(FString(TEXT("test.jsonc")), Errors[0].File));
	}

	TEST_METHOD(Parse_UnterminatedString_Fails)
	{
		ASSERT_THAT(IsFalse(Parse(TEXT("{\n\"A\": \"oops\n}"))));
		ASSERT_THAT(AreEqual(2, Errors[0].Line));
	}

	TEST_METHOD(Parse_UnterminatedBlockComment_Fails)
	{
		ASSERT_THAT(IsFalse(Parse(TEXT("{ /* never closed\n }"))));
		ASSERT_THAT(AreEqual(1, Errors[0].Line));
	}

	TEST_METHOD(Parse_NotAnObject_Fails)
	{
		ASSERT_THAT(IsFalse(Parse(TEXT("[1, 2]"))));
		ASSERT_THAT(IsFalse(Parse(TEXT(""))));
		ASSERT_THAT(IsFalse(Parse(TEXT("{} {}"))));
	}

	TEST_METHOD(Parse_TooDeep_Fails)
	{
		FString Text;
		for (int32 i = 0; i < Lithos::MaxJsonDepth + 2; ++i)
		{
			Text += TEXT("{\"A\":");
		}
		Text += TEXT("1");
		for (int32 i = 0; i < Lithos::MaxJsonDepth + 2; ++i)
		{
			Text += TEXT("}");
		}
		ASSERT_THAT(IsFalse(Parse(Text)));
		ASSERT_THAT(IsTrue(Errors[0].Message.Contains(TEXT("deeper"))));
	}

	TEST_METHOD(Parse_BadNumberOrLiteral_Fails)
	{
		ASSERT_THAT(IsFalse(Parse(TEXT(R"({ "A": 1.2.3 })"))));
		Errors.Reset();
		ASSERT_THAT(IsFalse(Parse(TEXT(R"({ "A": tru })"))));
		Errors.Reset();
		ASSERT_THAT(IsFalse(Parse(TEXT(R"({ "A": - })"))));
	}

	TEST_METHOD(Merge_ObjectsMergeAndArraysReplace)
	{
		FRockJsonNode Base, Over;
		TArray<FLithosError> E;
		ASSERT_THAT(IsTrue(Lithos::ParseJsonc(TEXT(R"({ "A": 1, "O": { "X": 1, "Y": 2 }, "L": [1, 2, 3] })"), TEXT("base"), Base, E)));
		ASSERT_THAT(IsTrue(Lithos::ParseJsonc(TEXT(R"({ "B": 5, "O": { "Y": 9, "Z": 3 }, "L": [7] })"), TEXT("over"), Over, E)));
		Lithos::MergeJson(Base, Over);
		ASSERT_THAT(IsTrue(Base.FindField(TEXT("A"))->Number == 1.0));
		ASSERT_THAT(IsTrue(Base.FindField(TEXT("B"))->Number == 5.0));
		const FRockJsonNode* O = Base.FindField(TEXT("O"));
		ASSERT_THAT(IsTrue(O->FindField(TEXT("X"))->Number == 1.0));
		ASSERT_THAT(IsTrue(O->FindField(TEXT("Y"))->Number == 9.0));
		ASSERT_THAT(IsTrue(O->FindField(TEXT("Z"))->Number == 3.0));
		const FRockJsonNode* L = Base.FindField(TEXT("L"));
		ASSERT_THAT(AreEqual(1, L->Items.Num()));
	}
};

#endif // WITH_DEV_AUTOMATION_TESTS
