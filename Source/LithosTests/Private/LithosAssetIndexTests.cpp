// Copyright Broken Rock Studios LLC. All Rights Reserved.

#include "LithosJson.h"

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
#include "Algo/Reverse.h"
#include "CQTest.h"
#include "HAL/FileManager.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"
#include "LithosAssetIndex.h"

/** The asset index generator over a hand-built entry list (T-782); the live Asset Registry is covered by Skybrook.AssetIndex. */
TEST_CLASS(LithosAssetIndexTests, "BRS.Lithos.AssetIndex")
{
	static FRockAssetIndexEntry Make(const TCHAR* Path, const TCHAR* Class, const TCHAR* Skeleton = TEXT(""), const TCHAR* Parent = TEXT(""))
	{
		return FRockAssetIndexEntry{ Path, Class, Skeleton, Parent };
	}

	static int32 CountEntries(const FString& Text)
	{
		FRockJsonNode Root;
		TArray<FLithosError> Errors;
		if (!Lithos::ParseJsonc(Text, TEXT("index"), Root, Errors))
		{
			return -1;
		}
		const FRockJsonNode* Assets = Root.FindField(TEXT("assets"));
		return Assets ? Assets->Items.Num() : -1;
	}

	TEST_METHOD(TagValues_GivePackagePaths)
	{
		ASSERT_THAT(IsTrue(LithosEditor::PackagePathFromTag(TEXT("/Script/Engine.Skeleton'/Game/Chars/SK_Mannequin.SK_Mannequin'")) == TEXT("/Game/Chars/SK_Mannequin")));
		ASSERT_THAT(IsTrue(LithosEditor::PackagePathFromTag(TEXT("/Game/A/B.B")) == TEXT("/Game/A/B")));
		ASSERT_THAT(IsTrue(LithosEditor::PackagePathFromTag(TEXT("/Game/A/B")) == TEXT("/Game/A/B")));
		ASSERT_THAT(IsTrue(LithosEditor::PackagePathFromTag(TEXT("None")).IsEmpty()));
		ASSERT_THAT(IsTrue(LithosEditor::PackagePathFromTag(TEXT("")).IsEmpty()));
	}

	TEST_METHOD(IsIndexed_LeavesOutWhatNoRecordCanName)
	{
		ASSERT_THAT(IsTrue(LithosEditor::IsIndexed(TEXT("/Game/Weapons/SM_Bow"), TEXT("StaticMesh"))));
		ASSERT_THAT(IsTrue(LithosEditor::IsIndexed(TEXT("/Game/RAW/Pack/SM_Rock"), TEXT("StaticMesh"))));
		ASSERT_THAT(IsFalse(LithosEditor::IsIndexed(TEXT("/Game/Developers/Me/SM_Bow"), TEXT("StaticMesh"))));
		ASSERT_THAT(IsFalse(LithosEditor::IsIndexed(TEXT("/Game/Temp/SM_Bow"), TEXT("StaticMesh"))));
		ASSERT_THAT(IsFalse(LithosEditor::IsIndexed(TEXT("/Game/__ExternalActors__/Maps/A/B/C"), TEXT("StaticMeshActor"))));
		ASSERT_THAT(IsFalse(LithosEditor::IsIndexed(TEXT("/Game/__ExternalObjects__/Maps/A"), TEXT("Foo"))));
		ASSERT_THAT(IsFalse(LithosEditor::IsIndexed(TEXT("/Game/Weapons/T_Bow_D"), TEXT("Texture2D"))));
		ASSERT_THAT(IsFalse(LithosEditor::IsIndexed(TEXT("/Game/Weapons/Old"), TEXT("ObjectRedirector"))));
		ASSERT_THAT(IsFalse(LithosEditor::IsIndexed(TEXT("/Engine/BasicShapes/Cube"), TEXT("StaticMesh"))));
		ASSERT_THAT(IsFalse(LithosEditor::IsIndexed(TEXT("/MyPlugin/SM_Bow"), TEXT("StaticMesh"))));
		// A folder that only starts with an excluded name is not excluded.
		ASSERT_THAT(IsTrue(LithosEditor::IsIndexed(TEXT("/Game/TempShapes/SM_Bow"), TEXT("StaticMesh"))));
	}

	TEST_METHOD(Files_AreOnePerRootAndOnePerRawPack)
	{
		const TArray<FRockAssetIndexEntry> Entries = {
			Make(TEXT("/Game/Weapons/SM_Bow"), TEXT("StaticMesh")),
			Make(TEXT("/Game/Weapons/Sub/SK_Crossbow"), TEXT("SkeletalMesh"), TEXT("/Game/Chars/SK_Skel")),
			Make(TEXT("/Game/Weapons/MI_Bow"), TEXT("MaterialInstanceConstant"), TEXT(""), TEXT("/Game/Mats/M_Base")),
			Make(TEXT("/Game/UI/W_Hud"), TEXT("WidgetBlueprint")),
			Make(TEXT("/Game/RAW/PackA/SM_Rock"), TEXT("StaticMesh")),
			Make(TEXT("/Game/RAW/PackB/SM_Tree"), TEXT("StaticMesh")),
			Make(TEXT("/Game/Weapons/T_Bow"), TEXT("Texture2D")),
			Make(TEXT("/Game/Developers/Me/SM_Scratch"), TEXT("StaticMesh")),
		};
		const TMap<FString, FString> Files = LithosEditor::BuildAssetIndexFiles(Entries);
		ASSERT_THAT(AreEqual(4, Files.Num()));
		ASSERT_THAT(IsTrue(Files.Contains(TEXT("Roots/Weapons.g.jsonc"))));
		ASSERT_THAT(IsTrue(Files.Contains(TEXT("Roots/UI.g.jsonc"))));
		ASSERT_THAT(IsTrue(Files.Contains(TEXT("RAW/PackA.g.jsonc"))));
		ASSERT_THAT(IsTrue(Files.Contains(TEXT("RAW/PackB.g.jsonc"))));
		// The texture and the Developers asset are left out.
		ASSERT_THAT(AreEqual(3, CountEntries(Files[TEXT("Roots/Weapons.g.jsonc")])));
	}

	TEST_METHOD(Entries_AreSortedAndCarrySkeletonAndParent)
	{
		const TArray<FRockAssetIndexEntry> Entries = {
			Make(TEXT("/Game/W/B_Second"), TEXT("SkeletalMesh"), TEXT("/Game/Chars/SK_Skel")),
			Make(TEXT("/Game/W/A_First"), TEXT("MaterialInstanceConstant"), TEXT(""), TEXT("/Game/Mats/M_Base")),
		};
		const FString Text = LithosEditor::BuildAssetIndexFiles(Entries)[TEXT("Roots/W.g.jsonc")];
		const int32 First = Text.Find(TEXT("A_First"));
		const int32 Second = Text.Find(TEXT("B_Second"));
		ASSERT_THAT(IsTrue(First != INDEX_NONE && Second != INDEX_NONE && First < Second));
		ASSERT_THAT(IsTrue(Text.Contains(TEXT("{\"path\":\"/Game/W/A_First\",\"class\":\"MaterialInstanceConstant\",\"parent\":\"/Game/Mats/M_Base\"}"))));
		ASSERT_THAT(IsTrue(Text.Contains(TEXT("{\"path\":\"/Game/W/B_Second\",\"class\":\"SkeletalMesh\",\"skeleton\":\"/Game/Chars/SK_Skel\"}"))));
		ASSERT_THAT(IsTrue(Text.StartsWith(TEXT("// Generated"))));
		ASSERT_THAT(IsTrue(Text.EndsWith(TEXT("]\n}\n"))));
		ASSERT_THAT(IsFalse(Text.Contains(TEXT("\r"))));
	}

	TEST_METHOD(Output_IsStableWhateverTheInputOrder)
	{
		TArray<FRockAssetIndexEntry> Entries = {
			Make(TEXT("/Game/W/A"), TEXT("StaticMesh")),
			Make(TEXT("/Game/W/B"), TEXT("StaticMesh")),
			Make(TEXT("/Game/V/C"), TEXT("StaticMesh")),
		};
		const TMap<FString, FString> Forward = LithosEditor::BuildAssetIndexFiles(Entries);
		Algo::Reverse(Entries);
		const TMap<FString, FString> Backward = LithosEditor::BuildAssetIndexFiles(Entries);
		ASSERT_THAT(AreEqual(Forward.Num(), Backward.Num()));
		for (const TPair<FString, FString>& File : Forward)
		{
			const FString* Other = Backward.Find(File.Key);
			ASSERT_THAT(IsTrue(Other && *Other == File.Value));
		}
	}

	TEST_METHOD(ABigRoot_IsSplitByFirstSubFolder)
	{
		TArray<FRockAssetIndexEntry> Entries;
		for (int32 Index = 0; Index < 20; ++Index)
		{
			Entries.Add(Make(*FString::Printf(TEXT("/Game/Big/Alpha/SM_%d"), Index), TEXT("StaticMesh")));
			Entries.Add(Make(*FString::Printf(TEXT("/Game/Big/Beta/Deep/SM_%d"), Index), TEXT("StaticMesh")));
		}
		Entries.Add(Make(TEXT("/Game/Big/SM_Loose"), TEXT("StaticMesh")));
		Entries.Add(Make(TEXT("/Game/Small/SM_One"), TEXT("StaticMesh")));

		ASSERT_THAT(AreEqual(2, LithosEditor::BuildAssetIndexFiles(Entries).Num()));
		const TMap<FString, FString> Split = LithosEditor::BuildAssetIndexFiles(Entries, 1000);
		ASSERT_THAT(AreEqual(4, Split.Num()));
		ASSERT_THAT(AreEqual(20, CountEntries(Split[TEXT("Roots/Big.Alpha.g.jsonc")])));
		ASSERT_THAT(AreEqual(20, CountEntries(Split[TEXT("Roots/Big.Beta.g.jsonc")])));
		ASSERT_THAT(AreEqual(1, CountEntries(Split[TEXT("Roots/Big.g.jsonc")])));
		// A small root keeps one file.
		ASSERT_THAT(AreEqual(1, CountEntries(Split[TEXT("Roots/Small.g.jsonc")])));
	}

	TEST_METHOD(Write_SkipsFilesThatAreUnchanged)
	{
		const FString Directory = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Automation/LithosTest") / FGuid::NewGuid().ToString());
		const TMap<FString, FString> Files = LithosEditor::BuildAssetIndexFiles({ Make(TEXT("/Game/W/A"), TEXT("StaticMesh")) });
		ASSERT_THAT(AreEqual(1, LithosEditor::WriteAssetIndexFiles(Files, Directory).Num()));
		ASSERT_THAT(AreEqual(0, LithosEditor::WriteAssetIndexFiles(Files, Directory).Num()));
		TMap<FString, FString> Changed = Files;
		Changed[TEXT("Roots/W.g.jsonc")] += TEXT("// more\n");
		ASSERT_THAT(AreEqual(1, LithosEditor::WriteAssetIndexFiles(Changed, Directory).Num()));
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
	}
};
#endif
