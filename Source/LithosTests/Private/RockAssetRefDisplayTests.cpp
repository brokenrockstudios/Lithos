// Copyright Broken Rock Studios LLC. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
#include "CQTest.h"
#include "RockAssetRefDisplay.h"

// The record editor's asset-ref toggle (T-1270): the mode logic only. The rows themselves are the user check T-1271.
TEST_CLASS(RockAssetRefDisplayTests, "BRS.Lithos.AssetRefDisplay")
{
	TEST_METHOD(Toggle_CyclesSourcePathBothAndBack)
	{
		ASSERT_THAT(IsTrue(LithosEditor::NextAssetRefDisplay(ERockAssetRefDisplay::Source) == ERockAssetRefDisplay::Path));
		ASSERT_THAT(IsTrue(LithosEditor::NextAssetRefDisplay(ERockAssetRefDisplay::Path) == ERockAssetRefDisplay::Both));
		ASSERT_THAT(IsTrue(LithosEditor::NextAssetRefDisplay(ERockAssetRefDisplay::Both) == ERockAssetRefDisplay::Source));
	}

	TEST_METHOD(OnlyBoth_HasChildRows)
	{
		ASSERT_THAT(IsTrue(LithosEditor::IsSingleRow(ERockAssetRefDisplay::Source)));
		ASSERT_THAT(IsTrue(LithosEditor::IsSingleRow(ERockAssetRefDisplay::Path)));
		ASSERT_THAT(IsFalse(LithosEditor::IsSingleRow(ERockAssetRefDisplay::Both)));
	}

	TEST_METHOD(ConfigName_RoundTripsAndUnknownIsBoth)
	{
		for (const ERockAssetRefDisplay Mode : { ERockAssetRefDisplay::Source, ERockAssetRefDisplay::Path, ERockAssetRefDisplay::Both })
		{
			ASSERT_THAT(IsTrue(LithosEditor::ParseAssetRefDisplay(LithosEditor::AssetRefDisplayName(Mode)) == Mode));
		}
		ASSERT_THAT(IsTrue(LithosEditor::ParseAssetRefDisplay(TEXT("path")) == ERockAssetRefDisplay::Path));
		ASSERT_THAT(IsTrue(LithosEditor::ParseAssetRefDisplay(TEXT("")) == ERockAssetRefDisplay::Both));
		ASSERT_THAT(IsTrue(LithosEditor::ParseAssetRefDisplay(TEXT("Sideways")) == ERockAssetRefDisplay::Both));
	}
};
#endif
