// Copyright Broken Rock Studios LLC. All Rights Reserved.

#include "LithosExample.h"
#include "LithosRegistry.h"
#include "LithosTestTypes.h"

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
#include "CQTest.h"
#include "ContentBrowserDataFilter.h"
#include "ContentBrowserDataSubsystem.h"
#include "IContentBrowserDataModule.h"
#include "ContentBrowserFileDataSource.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "ISourceControlModule.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"
#include "LithosContentSource.h"
#include "LithosFileDataSource.h"
#include "LithosNewRecord.h"
#include "LithosSchema.h"
#include "UObject/StructOnScope.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"

// The Content Browser view of the Data folders (T-231): typed items by folder, read-only, listed through the engine's file data source.
TEST_CLASS(LithosContentSourceTests, "BRS.Lithos.ContentSource")
{
	FLithosRegistry Registry;
	FString Directory;
	TStrongObjectPtr<ULithosFileDataSource> Source;

	const FName MountPath = FName(TEXT("/LithosTest/Data"));

	BEFORE_EACH()
	{
		Directory = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Automation/LithosTest") / FGuid::NewGuid().ToString());
		FString Error;
		ASSERT_THAT(IsTrue(Lithos::RegisterBuiltInTypes(Registry, Error)));
		FLithosTypeDesc Shot;
		Shot.TypeName = FName("Shot");
		Shot.Struct = FLithosTestDef::StaticStruct();
		Shot.Folder = TEXT("Shots");
		ASSERT_THAT(IsTrue(Registry.RegisterType(Shot, Error)));

		Write(TEXT("Examples/Base.jsonc"));
		Write(TEXT("Shots/Bullet/9x19.jsonc"));
		Write(TEXT("Schema/Example.schema.jsonc"));
		Write(TEXT("Text/en.jsonc"));

		Source.Reset(NewObject<ULithosFileDataSource>(GetTransientPackage(), MakeUniqueObjectName(GetTransientPackage(), ULithosFileDataSource::StaticClass(), "LithosTestSource")));
		Source->Initialize(LithosEditor::MakeFileConfig(Registry), /*InAutoRegister*/ false);
		Source->AddFileMount(MountPath, Directory / TEXT("Data"));
		WaitForDiscovery();

		// The temp folder is under Saved, which Perforce ignores. With a source control provider connected, marking the new file for add logs this error (the engine's Duplicate does it too).
		TestRunner->AddExpectedMessagePlain(TEXT("ignored file can't be added"), ELogVerbosity::Error, EAutomationExpectedMessageFlags::Contains, -1);
	}

	AFTER_EACH()
	{
		if (Source)
		{
			Source->Shutdown();
			Source.Reset();
		}
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
	}

	void Write(const TCHAR* RelativePath)
	{
		FFileHelper::SaveStringToFile(TEXT("{ }"), *(Directory / TEXT("Data") / RelativePath));
	}

	/**
	 * Discovery runs on a worker thread and the data source takes its results on Tick. IsDiscoveringItems() is false until the worker has
	 * picked up the mount, so it cannot be the signal: wait until the last file written shows up instead.
	 */
	void WaitForDiscovery()
	{
		const FName LastFile(TEXT("/LithosTest/Data/Text/en.jsonc"));
		const double Deadline = FPlatformTime::Seconds() + 10.0;
		do
		{
			Source->Tick(0.1f);
			int32 Found = 0;
			Source->EnumerateItemsAtPath(LastFile, EContentBrowserItemTypeFilter::IncludeFiles, [&Found](FContentBrowserItemData&&) { ++Found; return true; });
			if (Found > 0 && !Source->IsDiscoveringItems())
			{
				Source->Tick(0.1f);
				return;
			}
			FPlatformProcess::Sleep(0.01f);
		} while (FPlatformTime::Seconds() < Deadline);
	}

	/** Every file (or folder) under the mount, by virtual path. The source lists folders along with files whatever the type filter says, so the result is split here. */
	TMap<FName, FContentBrowserItemData> List(bool bFiles)
	{
		FContentBrowserDataFilter Filter;
		Filter.bRecursivePaths = true;
		Filter.ItemTypeFilter = EContentBrowserItemTypeFilter::IncludeFiles | EContentBrowserItemTypeFilter::IncludeFolders;
		Filter.ItemCategoryFilter = EContentBrowserItemCategoryFilter::IncludeMisc;
		FContentBrowserDataCompiledFilter Compiled;
		Source->CompileFilter(MountPath, Filter, Compiled);
		TMap<FName, FContentBrowserItemData> Items;
		Source->EnumerateItemsMatchingFilter(Compiled, [&Items, bFiles](FContentBrowserItemData&& Item)
		{
			if (Item.IsFile() == bFiles)
			{
				Items.Add(Item.GetVirtualPath(), MoveTemp(Item));
			}
			return true;
		});
		return Items;
	}

	FString TypeLabel(const FContentBrowserItemData& Item)
	{
		FContentBrowserItemDataAttributeValue Value;
		Source->GetItemAttribute(Item, true, ContentBrowserItemAttributes::ItemTypeDisplayName, Value);
		return Value.GetValue<FText>().ToString();
	}

	TEST_METHOD(Files_AreListedWithTheirFolders)
	{
		const TMap<FName, FContentBrowserItemData> Files = List(true);
		ASSERT_THAT(AreEqual(4, Files.Num()));
		ASSERT_THAT(IsTrue(Files.Contains(FName("/LithosTest/Data/Examples/Base.jsonc"))));
		ASSERT_THAT(IsTrue(Files.Contains(FName("/LithosTest/Data/Shots/Bullet/9x19.jsonc"))));

		const TMap<FName, FContentBrowserItemData> Folders = List(false);
		ASSERT_THAT(IsTrue(Folders.Contains(FName("/LithosTest/Data/Shots/Bullet"))));
		ASSERT_THAT(IsTrue(Folders.Contains(FName("/LithosTest/Data/Examples"))));
	}

	TEST_METHOD(Files_AreTypedByTheirTypeFolder)
	{
		const TMap<FName, FContentBrowserItemData> Files = List(true);
		ASSERT_THAT(AreEqual(FString(TEXT("Example")), TypeLabel(Files[FName("/LithosTest/Data/Examples/Base.jsonc")])));
		ASSERT_THAT(AreEqual(FString(TEXT("Shot")), TypeLabel(Files[FName("/LithosTest/Data/Shots/Bullet/9x19.jsonc")])));
		// Schema and Text belong to no type.
		ASSERT_THAT(AreEqual(FString(LithosEditor::OtherFilesTypeName), TypeLabel(Files[FName("/LithosTest/Data/Schema/Example.schema.jsonc")])));
		ASSERT_THAT(AreEqual(FString(LithosEditor::OtherFilesTypeName), TypeLabel(Files[FName("/LithosTest/Data/Text/en.jsonc")])));
	}

	TEST_METHOD(FindTypeForPath_UsesTheFirstFolderBelowData)
	{
		ASSERT_THAT(AreEqual(FName("Shot"), LithosEditor::FindTypeForPath(Registry, TEXT("/Game/Data/Shots/Bullet/9x19.jsonc"))));
		ASSERT_THAT(AreEqual(FName("Shot"), LithosEditor::FindTypeForPath(Registry, TEXT("/Game/Data/shots/9x19.jsonc"))));
		ASSERT_THAT(IsTrue(LithosEditor::FindTypeForPath(Registry, TEXT("/Game/Data/Unknown/9x19.jsonc")).IsNone()));
		ASSERT_THAT(IsTrue(LithosEditor::FindTypeForPath(Registry, TEXT("/Game/Data/Root.jsonc")).IsNone()));
		ASSERT_THAT(IsTrue(LithosEditor::FindTypeForPath(Registry, TEXT("/Game/Other/Shots/9x19.jsonc")).IsNone()));
	}

	/** The module's own mount of the game's Content/Data is active in the Content Browser and lists the shipped bullet records typed (the bug behind this test: registered but never activated). */
	TEST_METHOD(ModuleSource_IsActiveAndListsTheGameRecords)
	{
		UContentBrowserDataSubsystem* Subsystem = IContentBrowserDataModule::Get().GetSubsystem();
		ASSERT_THAT(IsNotNull(Subsystem));
		ASSERT_THAT(IsTrue(Subsystem->GetActiveDataSources().Contains(FName("LithosFiles"))));

		TArray<FContentBrowserItem> Files;
		const double Deadline = FPlatformTime::Seconds() + 10.0;
		while (Files.IsEmpty() && FPlatformTime::Seconds() < Deadline)
		{
			FTSTicker::GetCoreTicker().Tick(0.1f); // drives the subsystem, which ticks its sources
			Files = Subsystem->GetItemsAtPath(FName("/All/Game/Data/Hitscan/Bullet/556x45.jsonc"), EContentBrowserItemTypeFilter::IncludeFiles);
			FPlatformProcess::Sleep(0.01f);
		}
		ASSERT_THAT(IsFalse(Files.IsEmpty()));
		FContentBrowserItemDataAttributeValue Value = Files[0].GetItemAttribute(ContentBrowserItemAttributes::ItemTypeDisplayName, true);
		ASSERT_THAT(AreEqual(FString(TEXT("Hitscan")), Value.GetValue<FText>().ToString()));
	}

	// ---- T-295: plugin Data roots ----

	TEST_METHOD(PluginDataFolder_MountsAsItsOwnRootAndListsRecordsTyped)
	{
		const FString PluginContent = Directory / TEXT("PluginContent");
		FFileHelper::SaveStringToFile(TEXT("{ }"), *(PluginContent / TEXT("Data/Shots/Pellet.jsonc")));
		FFileHelper::SaveStringToFile(TEXT("{ }"), *(PluginContent / TEXT("Data/Text/en.jsonc")));

		FName Mount;
		FString Disk;
		ASSERT_THAT(IsTrue(LithosEditor::FindDataMount(TEXT("/LithosPlug/"), PluginContent, Mount, Disk)));
		ASSERT_THAT(AreEqual(FName("/LithosPlug/Data"), Mount));
		Source->AddFileMount(Mount, Disk);

		const FName Pellet(TEXT("/LithosPlug/Data/Shots/Pellet.jsonc"));
		const double Deadline = FPlatformTime::Seconds() + 10.0;
		int32 Found = 0;
		while (Found == 0 && FPlatformTime::Seconds() < Deadline)
		{
			Source->Tick(0.1f);
			Source->EnumerateItemsAtPath(Pellet, EContentBrowserItemTypeFilter::IncludeFiles, [&Found](FContentBrowserItemData&&) { ++Found; return true; });
			FPlatformProcess::Sleep(0.01f);
		}
		ASSERT_THAT(AreEqual(1, Found));
		TArray<FContentBrowserItemData> Items;
		Source->EnumerateItemsAtPath(Pellet, EContentBrowserItemTypeFilter::IncludeFiles, [&Items](FContentBrowserItemData&& Item) { Items.Add(MoveTemp(Item)); return true; });
		ASSERT_THAT(AreEqual(FString(TEXT("Shot")), TypeLabel(Items[0])));
		// The game's records are still there beside it.
		ASSERT_THAT(AreEqual(4, List(true).Num()));
	}

	TEST_METHOD(FindDataMount_SkipsGameEngineTempAndPathsWithoutDataFolder)
	{
		const FString PluginContent = Directory / TEXT("PluginContent");
		FFileHelper::SaveStringToFile(TEXT("{ }"), *(PluginContent / TEXT("Data/Shots/Pellet.jsonc")));
		FFileHelper::SaveStringToFile(TEXT("x"), *(Directory / TEXT("NoData/Other.txt")));
		FName Mount;
		FString Disk;
		ASSERT_THAT(IsFalse(LithosEditor::FindDataMount(TEXT("/Game/"), PluginContent, Mount, Disk)));
		ASSERT_THAT(IsFalse(LithosEditor::FindDataMount(TEXT("/Engine/"), PluginContent, Mount, Disk)));
		ASSERT_THAT(IsFalse(LithosEditor::FindDataMount(TEXT("/Temp/"), PluginContent, Mount, Disk)));
		ASSERT_THAT(IsFalse(LithosEditor::FindDataMount(TEXT("/NoData/"), Directory / TEXT("NoData"), Mount, Disk)));
	}

	TEST_METHOD(TypeColor_IsStablePerType)
	{
		ASSERT_THAT(IsTrue(LithosEditor::ColorForType(FName("Shot")).Equals(LithosEditor::ColorForType(FName("Shot")))));
		ASSERT_THAT(IsFalse(LithosEditor::ColorForType(FName("Shot")).Equals(LithosEditor::ColorForType(FName("Example")))));
	}

	TEST_METHOD(Records_CannotBeCopied_ButCanBeEdited)
	{
		const TMap<FName, FContentBrowserItemData> Files = List(true);
		const FContentBrowserItemData& Item = Files[FName("/LithosTest/Data/Shots/Bullet/9x19.jsonc")];
		ASSERT_THAT(IsFalse(Source->CanCopyItem(Item, MountPath, nullptr)));
		ASSERT_THAT(IsTrue(Source->CanEditItem(Item, nullptr)));
	}

	TEST_METHOD(FilesThatAreNotLoadedRecords_CannotBeDeletedRenamedOrMoved)
	{
		const TMap<FName, FContentBrowserItemData> Files = List(true);
		const FContentBrowserItemData& Text = Files[FName("/LithosTest/Data/Text/en.jsonc")];
		FString NewName = TEXT("Other");
		ASSERT_THAT(IsFalse(Source->CanDeleteItem(Text, nullptr)));
		ASSERT_THAT(IsFalse(Source->CanRenameItem(Text, &NewName, nullptr, nullptr)));
		ASSERT_THAT(IsFalse(Source->CanMoveItem(Text, MountPath, nullptr)));
		// The folders stay read-only too.
		const TMap<FName, FContentBrowserItemData> Folders = List(false);
		ASSERT_THAT(IsFalse(Source->CanDeleteItem(Folders[FName("/LithosTest/Data/Shots/Bullet")], nullptr)));
		ASSERT_THAT(IsFalse(Source->CanMoveItem(Folders[FName("/LithosTest/Data/Shots/Bullet")], MountPath, nullptr)));
	}

	// ---- T-232: Rename, Move, Delete ----

	/** Writes a record file and loads it into the registry under its disk path, the way the editor's registry knows it. */
	void LoadRecord(const TCHAR* RelativePath, const TCHAR* Text)
	{
		const FString Disk = Directory / TEXT("Data") / RelativePath;
		FFileHelper::SaveStringToFile(FString(Text), *Disk);
		ASSERT_THAT(IsTrue(Registry.AddSource(FName("Game"), RelativePath, Text, Disk)));
	}

	void WaitForFile(const FName InternalPath, bool bWantExists)
	{
		const double Deadline = FPlatformTime::Seconds() + 10.0;
		while (FPlatformTime::Seconds() < Deadline)
		{
			Source->Tick(0.1f);
			int32 Found = 0;
			Source->EnumerateItemsAtPath(InternalPath, EContentBrowserItemTypeFilter::IncludeFiles, [&Found](FContentBrowserItemData&&) { ++Found; return true; });
			if ((Found > 0) == bWantExists)
			{
				return;
			}
			FPlatformProcess::Sleep(0.01f);
		}
	}

	FString Question;
	bool bAnswer = true;

	void ConfigureSource()
	{
		Source->Configure(&Registry, Lithos::FLithosFileAccess::Disk(), [this](const FText&, const FText& Message)
		{
			Question = Message.ToString();
			return bAnswer;
		});
		// The files written since BEFORE_EACH are not listed until the folder is scanned again.
		Source->RemoveFileMount(MountPath);
		Source->AddFileMount(MountPath, Directory / TEXT("Data"));
		WaitForDiscovery();
	}

	TEST_METHOD(Rename_RewritesTheReferrerThenRenamesTheFile)
	{
		LoadRecord(TEXT("Shots/Bullet/9x19.jsonc"), TEXT("{ \"Count\": 1 }"));
		LoadRecord(TEXT("Shots/Rifle.jsonc"), TEXT("{\n\t// derived\n\t\"Extends\": \"9x19\"\n}"));
		ASSERT_THAT(IsTrue(Registry.Build()));
		ConfigureSource();

		const TMap<FName, FContentBrowserItemData> Files = List(true);
		const FContentBrowserItemData& Item = Files[FName("/LithosTest/Data/Shots/Bullet/9x19.jsonc")];
		FString NewName = TEXT("9x19b");
		ASSERT_THAT(IsTrue(Source->CanRenameItem(Item, &NewName, nullptr, nullptr)));
		FContentBrowserItemData Renamed;
		if (!ISourceControlModule::Get().IsEnabled())
		{
			// The engine asks revision control to delete the old file, and logs this before it deletes the file itself.
			TestRunner->AddExpectedError(TEXT("Revision control is not enabled"), EAutomationExpectedErrorFlags::Contains, 1);
		}
		ASSERT_THAT(IsTrue(Source->RenameItem(Item, NewName, Renamed)));

		ASSERT_THAT(IsTrue(Question.Contains(TEXT("Rifle"))));
		ASSERT_THAT(IsFalse(IFileManager::Get().FileExists(*(Directory / TEXT("Data/Shots/Bullet/9x19.jsonc")))));
		ASSERT_THAT(IsTrue(IFileManager::Get().FileExists(*(Directory / TEXT("Data/Shots/Bullet/9x19b.jsonc")))));
		ASSERT_THAT(AreEqual(FString(TEXT("{\n\t// derived\n\t\"Extends\": \"9x19b\"\n}")), SavedText(TEXT("Shots/Rifle.jsonc"))));
	}

	TEST_METHOD(Rename_DeclinedChangesNothing)
	{
		LoadRecord(TEXT("Shots/Bullet/9x19.jsonc"), TEXT("{ \"Count\": 1 }"));
		LoadRecord(TEXT("Shots/Rifle.jsonc"), TEXT("{ \"Extends\": \"9x19\" }"));
		ASSERT_THAT(IsTrue(Registry.Build()));
		ConfigureSource();
		bAnswer = false;

		const TMap<FName, FContentBrowserItemData> Files = List(true);
		FContentBrowserItemData Renamed;
		ASSERT_THAT(IsFalse(Source->RenameItem(Files[FName("/LithosTest/Data/Shots/Bullet/9x19.jsonc")], TEXT("9x19b"), Renamed)));
		ASSERT_THAT(IsTrue(IFileManager::Get().FileExists(*(Directory / TEXT("Data/Shots/Bullet/9x19.jsonc")))));
		ASSERT_THAT(AreEqual(FString(TEXT("{ \"Extends\": \"9x19\" }")), SavedText(TEXT("Shots/Rifle.jsonc"))));
	}

	TEST_METHOD(Rename_RefusesANameThatIsTakenOrNotAnID)
	{
		LoadRecord(TEXT("Shots/Bullet/9x19.jsonc"), TEXT("{ }"));
		LoadRecord(TEXT("Shots/Rifle.jsonc"), TEXT("{ }"));
		ASSERT_THAT(IsTrue(Registry.Build()));
		ConfigureSource();
		const TMap<FName, FContentBrowserItemData> Files = List(true);
		const FContentBrowserItemData& Item = Files[FName("/LithosTest/Data/Shots/Bullet/9x19.jsonc")];
		FString Taken = TEXT("Rifle");
		FString Bad = TEXT("has space");
		ASSERT_THAT(IsFalse(Source->CanRenameItem(Item, &Taken, nullptr, nullptr)));
		ASSERT_THAT(IsFalse(Source->CanRenameItem(Item, &Bad, nullptr, nullptr)));
	}

	TEST_METHOD(Delete_IsRefusedForAReferencedRecordAndAskedForOtherwise)
	{
		LoadRecord(TEXT("Shots/Bullet/9x19.jsonc"), TEXT("{ }"));
		LoadRecord(TEXT("Shots/Rifle.jsonc"), TEXT("{ \"Extends\": \"9x19\" }"));
		ASSERT_THAT(IsTrue(Registry.Build()));
		ConfigureSource();
		const TMap<FName, FContentBrowserItemData> Files = List(true);
		const FContentBrowserItemData& Base = Files[FName("/LithosTest/Data/Shots/Bullet/9x19.jsonc")];
		const FContentBrowserItemData& Rifle = Files[FName("/LithosTest/Data/Shots/Rifle.jsonc")];

		FText Error;
		ASSERT_THAT(IsFalse(Source->CanDeleteItem(Base, &Error)));
		ASSERT_THAT(IsTrue(Error.ToString().Contains(TEXT("Rifle"))));
		ASSERT_THAT(IsTrue(Source->CanDeleteItem(Rifle, nullptr)));

		bAnswer = false;
		ASSERT_THAT(IsFalse(Source->DeleteItem(Rifle)));
		ASSERT_THAT(IsTrue(IFileManager::Get().FileExists(*(Directory / TEXT("Data/Shots/Rifle.jsonc")))));
		bAnswer = true;
		ASSERT_THAT(IsTrue(Source->DeleteItem(Rifle)));
		ASSERT_THAT(IsTrue(Question.Contains(TEXT("Shot/Rifle"))));
		ASSERT_THAT(IsFalse(IFileManager::Get().FileExists(*(Directory / TEXT("Data/Shots/Rifle.jsonc")))));
	}

	TEST_METHOD(Move_WithinTheTypeFolderKeepsTheIDAndOtherTypesAreRefused)
	{
		LoadRecord(TEXT("Shots/Bullet/9x19.jsonc"), TEXT("{ \"Count\": 4 }"));
		Write(TEXT("Shots/Other/Placeholder.jsonc"));
		ASSERT_THAT(IsTrue(Registry.Build()));
		ConfigureSource();
		WaitForDiscovery();
		const TMap<FName, FContentBrowserItemData> Files = List(true);
		const FContentBrowserItemData& Item = Files[FName("/LithosTest/Data/Shots/Bullet/9x19.jsonc")];

		FText Error;
		ASSERT_THAT(IsFalse(Source->CanMoveItem(Item, FName("/LithosTest/Data/Examples"), &Error)));
		ASSERT_THAT(IsTrue(Error.ToString().Contains(TEXT("different record"))));
		ASSERT_THAT(IsTrue(Source->CanMoveItem(Item, FName("/LithosTest/Data/Shots/Other"), nullptr)));
		ASSERT_THAT(IsTrue(Source->MoveItem(Item, FName("/LithosTest/Data/Shots/Other"))));
		ASSERT_THAT(IsFalse(IFileManager::Get().FileExists(*(Directory / TEXT("Data/Shots/Bullet/9x19.jsonc")))));
		ASSERT_THAT(AreEqual(FString(TEXT("{ \"Count\": 4 }")), SavedText(TEXT("Shots/Other/9x19.jsonc"))));
	}

	// ---- T-158: New ----

	FString SavedText(const FString& RelativePath)
	{
		FString Text;
		FFileHelper::LoadFileToString(Text, *(Directory / TEXT("Data") / RelativePath));
		return Text;
	}

	/** Runs the Create action of the jsonc file type the way the Content Browser does after the user named the record. */
	bool Create(const TCHAR* Folder, const TCHAR* Name, FName Parent)
	{
		ContentBrowserFileData::FFileConfigData Config = LithosEditor::MakeFileConfig(Registry);
		const TSharedPtr<const ContentBrowserFileData::FFileActions> Actions = Config.FindFileActionsForExtension(TEXT("jsonc"));
		FStructOnScope Options(FLithosNewRecordConfig::StaticStruct());
		reinterpret_cast<FLithosNewRecordConfig*>(Options.GetStructMemory())->Parent = Parent;
		const FString Internal = FString::Printf(TEXT("/LithosTest/Data/%s/%s.jsonc"), Folder, Name);
		const FString Disk = Directory / TEXT("Data") / Folder / (FString(Name) + TEXT(".jsonc"));
		return Actions->Create.Execute(*Internal, Disk, Options);
	}

	TEST_METHOD(NewRecordText_NamesTheSchemaAndTheParent)
	{
		const FLithosTypeDesc* Desc = Registry.FindType(FName("Shot"));
		ASSERT_THAT(IsNotNull(Desc));
		const FString WithParent = LithosEditor::NewRecordText(*Desc, TEXT("Shots/Bullet/Rifle.jsonc"), FName("Base"));
		ASSERT_THAT(IsTrue(WithParent.Contains(FString::Printf(TEXT("\"$schema\": \"%s\""), *Lithos::SchemaReference(*Desc, TEXT("Shots/Bullet/Rifle.jsonc"))))));
		ASSERT_THAT(IsTrue(WithParent.Contains(TEXT("\"Extends\": \"Base\""))));
		const FString Alone = LithosEditor::NewRecordText(*Desc, TEXT("Shots/Rifle.jsonc"), NAME_None);
		ASSERT_THAT(IsFalse(Alone.Contains(TEXT("Extends"))));
	}

	TEST_METHOD(Create_WritesARecordThatLoadsAndExtendsItsParent)
	{
		ASSERT_THAT(IsTrue(Registry.AddSource(FName("Game"), TEXT("Shots/Base.jsonc"), TEXT("{ \"Count\": 4 }"))));
		ASSERT_THAT(IsTrue(Create(TEXT("Shots/Bullet"), TEXT("Rifle"), FName("Base"))));

		const FString Text = SavedText(TEXT("Shots/Bullet/Rifle.jsonc"));
		ASSERT_THAT(IsTrue(Text.Contains(TEXT("\"Extends\": \"Base\""))));

		// The file loads as a record of the folder's type that extends Base and inherits its value.
		ASSERT_THAT(IsTrue(Registry.AddSource(FName("Game"), TEXT("Shots/Bullet/Rifle.jsonc"), Text)));
		ASSERT_THAT(IsTrue(Registry.Build()));
		const FLithosRecord* Record = Registry.FindRecord(FName("Shot"), FName("Rifle"));
		ASSERT_THAT(IsNotNull(Record));
		ASSERT_THAT(AreEqual(FName("Base"), Record->Parent));
		const FLithosTestDef* Definition = Registry.FindDefinition<FLithosTestDef>(FName("Shot"), FName("Rifle"));
		ASSERT_THAT(IsNotNull(Definition));
		ASSERT_THAT(AreEqual(4, Definition->Count));
	}

	TEST_METHOD(Create_WithoutAParent_WritesNoExtends)
	{
		ASSERT_THAT(IsTrue(Create(TEXT("Shots"), TEXT("Alone"), NAME_None)));
		ASSERT_THAT(IsFalse(SavedText(TEXT("Shots/Alone.jsonc")).Contains(TEXT("Extends"))));
	}

	TEST_METHOD(Create_IsOnlyOfferedInATypeFolder)
	{
		ContentBrowserFileData::FFileConfigData Config = LithosEditor::MakeFileConfig(Registry);
		const TSharedPtr<const ContentBrowserFileData::FFileActions> Actions = Config.FindFileActionsForExtension(TEXT("jsonc"));
		ASSERT_THAT(IsTrue(Actions->CanCreate.Execute(FName("/LithosTest/Data/Shots"), Directory, nullptr)));
		ASSERT_THAT(IsTrue(Actions->CanCreate.Execute(FName("/LithosTest/Data/Shots/Bullet"), Directory, nullptr)));
		ASSERT_THAT(IsFalse(Actions->CanCreate.Execute(FName("/LithosTest/Data"), Directory, nullptr)));
		ASSERT_THAT(IsFalse(Actions->CanCreate.Execute(FName("/LithosTest/Data/Schema"), Directory, nullptr)));
		TestRunner->AddExpectedMessagePlain(TEXT("A record must sit in a type folder"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
		ASSERT_THAT(IsFalse(Create(TEXT("Text"), TEXT("Nope"), NAME_None)));
		ASSERT_THAT(IsFalse(IFileManager::Get().FileExists(*(Directory / TEXT("Data/Text/Nope.jsonc")))));
	}

	TEST_METHOD(Create_RefusesNamesThatAreNotIDsOrAreTaken)
	{
		ASSERT_THAT(IsTrue(Registry.AddSource(FName("Game"), TEXT("Shots/Bullet/9x19.jsonc"), TEXT("{ }"))));
		ASSERT_THAT(IsTrue(Registry.Build()));
		const FString Internal = TEXT("/LithosTest/Data/Shots/Other/X.jsonc");
		const FString Disk = Directory / TEXT("Data/Shots/Other/X.jsonc");
		FText Error;
		ASSERT_THAT(IsTrue(LithosEditor::CheckNewRecordName(Registry, Internal, Disk, TEXT("Fresh_name-2"), &Error)));
		ASSERT_THAT(IsFalse(LithosEditor::CheckNewRecordName(Registry, Internal, Disk, TEXT(""), &Error)));
		ASSERT_THAT(IsFalse(LithosEditor::CheckNewRecordName(Registry, Internal, Disk, TEXT("has space"), &Error)));
		ASSERT_THAT(IsFalse(LithosEditor::CheckNewRecordName(Registry, Internal, Disk, TEXT("dot.name"), &Error)));
		// 9x19 exists in the type, in another folder: IDs are unique per type whatever the folder.
		ASSERT_THAT(IsFalse(LithosEditor::CheckNewRecordName(Registry, Internal, Disk, TEXT("9x19"), &Error)));
		ASSERT_THAT(IsTrue(Error.ToString().Contains(TEXT("9x19"))));
		// The same name in another type is fine.
		ASSERT_THAT(IsTrue(LithosEditor::CheckNewRecordName(Registry, TEXT("/LithosTest/Data/Examples/X.jsonc"), Directory / TEXT("Data/Examples/X.jsonc"), TEXT("9x19"), &Error)));
		// A file already on disk in the folder.
		ASSERT_THAT(IsFalse(LithosEditor::CheckNewRecordName(Registry, TEXT("/LithosTest/Data/Examples/X.jsonc"), Directory / TEXT("Data/Examples/X.jsonc"), TEXT("Base"), &Error)));
		// Create applies the same check.
		TestRunner->AddExpectedMessagePlain(TEXT("A Shot record named 9x19 already exists"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
		ASSERT_THAT(IsFalse(Create(TEXT("Shots/Other"), TEXT("9x19"), NAME_None)));
	}

	// ---- T-158: Duplicate ----

	TEST_METHOD(Duplicate_CopiesTheRecordUnderTheNameTheUserGives)
	{
		FFileHelper::SaveStringToFile(TEXT("{ \"Count\": 7 }"), *(Directory / TEXT("Data/Shots/Bullet/9x19.jsonc")));
		const TMap<FName, FContentBrowserItemData> Files = List(true);
		const FContentBrowserItemData& Item = Files[FName("/LithosTest/Data/Shots/Bullet/9x19.jsonc")];
		ASSERT_THAT(IsTrue(Source->CanDuplicateItem(Item, nullptr)));

		FContentBrowserItemDataTemporaryContext Pending;
		ASSERT_THAT(IsTrue(Source->DuplicateItem(Item, Pending)));
		ASSERT_THAT(IsTrue(Pending.IsValid()));
		FText Error;
		ASSERT_THAT(IsFalse(Pending.ValidateItem(TEXT("not valid"), &Error)));
		ASSERT_THAT(IsTrue(Pending.ValidateItem(TEXT("9x19_copy"), &Error)));
		const FContentBrowserItemData Created = Pending.FinalizeItem(TEXT("9x19_copy"), &Error);
		ASSERT_THAT(IsTrue(Created.IsValid()));
		ASSERT_THAT(AreEqual(FString(TEXT("{ \"Count\": 7 }")), SavedText(TEXT("Shots/Bullet/9x19_copy.jsonc"))));
		// The original is untouched.
		ASSERT_THAT(AreEqual(FString(TEXT("{ \"Count\": 7 }")), SavedText(TEXT("Shots/Bullet/9x19.jsonc"))));
	}

	TEST_METHOD(Duplicate_OfAFileOutsideATypeFolderIsRefused)
	{
		const TMap<FName, FContentBrowserItemData> Files = List(true);
		ASSERT_THAT(IsFalse(Source->CanDuplicateItem(Files[FName("/LithosTest/Data/Text/en.jsonc")], nullptr)));
		ASSERT_THAT(IsFalse(Source->CanDuplicateItem(Files[FName("/LithosTest/Data/Schema/Example.schema.jsonc")], nullptr)));
	}

	TEST_METHOD(Duplicate_RefusesAnIDTheTypeAlreadyHas)
	{
		ASSERT_THAT(IsTrue(Registry.AddSource(FName("Game"), TEXT("Shots/Other/Taken.jsonc"), TEXT("{ }"))));
		ASSERT_THAT(IsTrue(Registry.Build()));
		const TMap<FName, FContentBrowserItemData> Files = List(true);
		FContentBrowserItemDataTemporaryContext Pending;
		ASSERT_THAT(IsTrue(Source->DuplicateItem(Files[FName("/LithosTest/Data/Shots/Bullet/9x19.jsonc")], Pending)));
		FText Error;
		ASSERT_THAT(IsFalse(Pending.ValidateItem(TEXT("Taken"), &Error)));
	}
};
#endif
