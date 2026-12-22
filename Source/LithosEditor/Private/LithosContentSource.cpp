// Copyright Broken Rock Studios LLC. All Rights Reserved.

#include "LithosContentSource.h"

#include "ContentBrowserDataSource.h"
#include "ContentBrowserFileDataCore.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "ISourceControlModule.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "LithosNewRecord.h"
#include "LithosRecordEditor.h"
#include "LithosRegistry.h"
#include "LithosSchema.h"
#include "SourceControlHelpers.h"
#include "UObject/StructOnScope.h"

#define LOCTEXT_NAMESPACE "LithosEditor"

DEFINE_LOG_CATEGORY_STATIC(LogLithosEditor, Log, All);

const TCHAR* const LithosEditor::OtherFilesTypeName = TEXT("Data File");

namespace LithosEditor
{
	FName FindTypeForPath(const FLithosRegistry& Registry, FStringView Path)
	{
		static const FStringView Marker(TEXT("/Data/"));
		const int32 At = Path.Find(Marker);
		if (At == INDEX_NONE)
		{
			return NAME_None;
		}
		const FStringView Rest = Path.RightChop(At + Marker.Len());
		int32 Slash = INDEX_NONE;
		if (!Rest.FindChar(TEXT('/'), Slash))
		{
			return NAME_None; // a file directly in Data
		}
		const FStringView Folder = Rest.Left(Slash);
		for (const FName TypeName : Registry.GetTypeNames())
		{
			const FLithosTypeDesc* Desc = Registry.FindType(TypeName);
			if (Desc && Folder.Equals(Desc->Folder, ESearchCase::IgnoreCase))
			{
				return TypeName;
			}
		}
		return NAME_None;
	}

	bool FindDataMount(const FString& AssetPath, const FString& FileSystemPath, FName& OutMountPath, FString& OutDiskPath)
	{
		if (AssetPath.StartsWith(TEXT("/Game")) || AssetPath.StartsWith(TEXT("/Engine")) || AssetPath.StartsWith(TEXT("/Temp")))
		{
			return false;
		}
		const FString DataDirectory = FPaths::ConvertRelativePathToFull(FileSystemPath / TEXT("Data"));
		if (!IFileManager::Get().DirectoryExists(*DataDirectory))
		{
			return false;
		}
		FString Root = AssetPath;
		Root.RemoveFromEnd(TEXT("/"));
		OutMountPath = FName(*(Root / TEXT("Data")));
		OutDiskPath = DataDirectory;
		return true;
	}

	FLinearColor ColorForType(FName TypeName)
	{
		const uint32 Hash = GetTypeHash(TypeName.ToString().ToLower());
		return FLinearColor::MakeFromHSV8(static_cast<uint8>(Hash % 256), 140, 220);
	}

	namespace LithosContentSourcePrivate
	{
		/** The type of a folder path: FindTypeForPath wants something below the type folder, so a folder gets a placeholder name. */
		FName FindTypeForFolder(const FLithosRegistry& Registry, const FString& Folder)
		{
			return FindTypeForPath(Registry, Folder / TEXT("x"));
		}

		/** The path below the Data folder ("Hitscan/Bullet/Rifle.jsonc"), or empty when the path has no Data folder. */
		FString RelativeToData(const FString& InternalPath)
		{
			static const FStringView Marker(TEXT("/Data/"));
			const int32 At = FStringView(InternalPath).Find(Marker);
			return At == INDEX_NONE ? FString() : InternalPath.RightChop(At + Marker.Len());
		}
	}
	using namespace LithosContentSourcePrivate;

	FString NewRecordText(const FLithosTypeDesc& Desc, const FString& RelativePath, FName Parent)
	{
		FString Text = TEXT("{\n");
		Text += FString::Printf(TEXT("\t\"$schema\": \"%s\",\n"), *Lithos::SchemaReference(Desc, RelativePath));
		if (!Parent.IsNone())
		{
			Text += FString::Printf(TEXT("\t\"Extends\": \"%s\",\n"), *Parent.ToString());
		}
		Text += TEXT("}\n");
		return Text;
	}

	bool CheckNewRecordName(const FLithosRegistry& Registry, const FString& InternalPath, const FString& Filename, const FString& Name, FText* OutError)
	{
		const FName TypeName = FindTypeForPath(Registry, InternalPath);
		if (TypeName.IsNone())
		{
			ContentBrowserFileData::SetOptionalErrorMessage(OutError, LOCTEXT("NotInTypeFolder", "A record must sit in a type folder (for example Hitscan)"));
			return false;
		}
		bool bValidName = !Name.IsEmpty();
		for (const TCHAR Char : Name)
		{
			bValidName &= (Char < 128 && FChar::IsAlnum(Char)) || Char == TEXT('_') || Char == TEXT('-');
		}
		if (!bValidName)
		{
			ContentBrowserFileData::SetOptionalErrorMessage(OutError, LOCTEXT("BadRecordName", "A record name is its ID: letters, digits, '_' and '-' only"));
			return false;
		}
		const FLithosRecord* Existing = Registry.FindRecord(TypeName, FName(*Name));
		if (Existing || IFileManager::Get().FileExists(*(FPaths::GetPath(Filename) / Name + TEXT(".jsonc"))))
		{
			ContentBrowserFileData::SetOptionalErrorMessage(OutError, FText::Format(LOCTEXT("RecordExists", "A {0} record named {1} already exists{2}"), FText::FromName(TypeName), FText::FromString(Name),
				Existing ? FText::FromString(TEXT(" (") + Existing->SourceFile + TEXT(")")) : FText::GetEmpty()));
			return false;
		}
		return true;
	}

	bool CreateRecordFile(const FLithosRegistry& Registry, const FString& InternalPath, const FString& Filename, FName Parent, FText* OutError)
	{
		if (!CheckNewRecordName(Registry, InternalPath, Filename, FPaths::GetBaseFilename(Filename), OutError))
		{
			return false;
		}
		const FLithosTypeDesc* Desc = Registry.FindType(FindTypeForPath(Registry, InternalPath));
		if (!Desc)
		{
			return false;
		}
		const FString Text = NewRecordText(*Desc, RelativeToData(InternalPath), Parent);
		if (!FFileHelper::SaveStringToFile(Text, *Filename, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
		{
			ContentBrowserFileData::SetOptionalErrorMessage(OutError, LOCTEXT("WriteFailed", "Could not write the record file"));
			return false;
		}
		if (!USourceControlHelpers::MarkFileForAdd(Filename, /*bSilent*/ true))
		{
			UE_LOG(LogLithosEditor, Log, TEXT("%s was created on disk but not marked for add (source control %s)"), *Filename, ISourceControlModule::Get().IsEnabled() ? TEXT("could not add it") : TEXT("is off"));
		}
		return true;
	}

	bool OpenInVSCode(const FString& Filename)
	{
#if PLATFORM_WINDOWS
		// `code` is a .cmd shim on Windows, so it needs a shell.
		const FString Params = FString::Printf(TEXT("/c code \"%s\""), *Filename);
		FProcHandle Handle = FPlatformProcess::CreateProc(TEXT("cmd.exe"), *Params, true, true, true, nullptr, 0, nullptr, nullptr);
#else
		const FString Params = FString::Printf(TEXT("\"%s\""), *Filename);
		FProcHandle Handle = FPlatformProcess::CreateProc(TEXT("code"), *Params, true, true, true, nullptr, 0, nullptr, nullptr);
#endif
		if (Handle.IsValid())
		{
			FPlatformProcess::CloseProc(Handle);
			return true;
		}
		FPlatformProcess::LaunchFileInDefaultExternalApplication(*Filename);
		return true;
	}

	Lithos::FLithosFileAccess MakeSourceControlFileAccess()
	{
		Lithos::FLithosFileAccess Access = Lithos::FLithosFileAccess::Disk();
		Access.CheckOut = [](const FString& File, FString& OutError)
		{
			if (ISourceControlModule::Get().IsEnabled())
			{
				USourceControlHelpers::CheckOutOrAddFile(File, /*bSilent*/ true);
			}
			if (IFileManager::Get().IsReadOnly(*File))
			{
				OutError = TEXT("it is read-only and could not be checked out (is Perforce connected?)");
				return false;
			}
			return true;
		};
		Access.Write = [](const FString& File, const FString& Text, FString& OutError)
		{
			TArray<uint8> Bytes;
			FFileHelper::LoadFileToArray(Bytes, *File);
			const bool bHadBom = Bytes.Num() >= 3 && Bytes[0] == 0xEF && Bytes[1] == 0xBB && Bytes[2] == 0xBF;
			if (!FFileHelper::SaveStringToFile(Text, *File, bHadBom ? FFileHelper::EEncodingOptions::ForceUTF8 : FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
			{
				OutError = TEXT("could not write the file");
				return false;
			}
			return true;
		};
		Access.Delete = [](const FString& File, FString& OutError)
		{
			if (!USourceControlHelpers::MarkFileForDelete(File, /*bSilent*/ true) && !IFileManager::Get().Delete(*File, true, true))
			{
				OutError = TEXT("could not delete the file");
				return false;
			}
			return true;
		};
		return Access;
	}

	ContentBrowserFileData::FFileConfigData MakeFileConfig(const FLithosRegistry& Registry)
	{
		return MakeFileConfig(Registry, MakeSourceControlFileAccess());
	}

	ContentBrowserFileData::FFileConfigData MakeFileConfig(const FLithosRegistry& Registry, const Lithos::FLithosFileAccess& InAccess)
	{
		using namespace ContentBrowserFileData;

		static const FText ReadOnlyError = LOCTEXT("ReadOnly", "Data records cannot be changed this way in the Content Browser");

		auto CanCreateFolder = [](const FName, const FString&, FText* OutErrorMsg) { SetOptionalErrorMessage(OutErrorMsg, ReadOnlyError); return false; };
		auto CanDeleteFolder = [](const FName, const FString&, FText* OutErrorMsg) { SetOptionalErrorMessage(OutErrorMsg, ReadOnlyError); return false; };
		auto CanRename = [](const FName, const FString&, const FString*, FText* OutErrorMsg) { SetOptionalErrorMessage(OutErrorMsg, ReadOnlyError); return false; };
		const FLithosRegistry* RegistryPtr = &Registry;
		const TSharedRef<const Lithos::FLithosFileAccess> Access = MakeShared<const Lithos::FLithosFileAccess>(InAccess);

		// A record is created or duplicated as a pending item the user names in the Content Browser; the engine asks CanRename for that name before it commits.
		// The pending file does not exist yet. A file that exists is a rename of a record (T-232): the name must be a free ID of its type; ULithosFileDataSource rewrites the referrers.
		auto CanRenameRecord = [RegistryPtr](const FName InternalPath, const FString& Filename, const FString* NewName, FText* OutErrorMsg)
		{
			if (IFileManager::Get().FileExists(*Filename))
			{
				FLithosKey Key;
				if (!FindRecordForFile(*RegistryPtr, Filename, Key))
				{
					SetOptionalErrorMessage(OutErrorMsg, LOCTEXT("RenameNotARecord", "Only loaded records can be renamed; fix the file's load errors first"));
					return false;
				}
			}
			return !NewName || CheckNewRecordName(*RegistryPtr, InternalPath.ToString(), Filename, *NewName, OutErrorMsg);
		};
		// A record that other records name is not deleted (T-232); anything that is not a loaded record is not deleted here.
		auto CanDeleteRecord = [RegistryPtr, Access](const FName, const FString& Filename, FText* OutErrorMsg)
		{
			FLithosKey Key;
			Lithos::FLithosDeletePlan Plan;
			FText Error;
			if (!FindRecordForFile(*RegistryPtr, Filename, Key) || !Lithos::PlanDelete(*RegistryPtr, Key, *Access, Plan, Error))
			{
				SetOptionalErrorMessage(OutErrorMsg, Error.IsEmpty() ? LOCTEXT("DeleteNotARecord", "Only loaded records can be deleted") : Error);
				return false;
			}
			if (!Lithos::CheckDelete(Plan, /*bForce*/ false, Error))
			{
				SetOptionalErrorMessage(OutErrorMsg, Error);
				return false;
			}
			return true;
		};
		auto CanCreateRecord = [RegistryPtr](const FName Folder, const FString&, FText* OutErrorMsg)
		{
			if (FindTypeForFolder(*RegistryPtr, Folder.ToString()).IsNone())
			{
				SetOptionalErrorMessage(OutErrorMsg, LOCTEXT("CreateOutsideType", "Records are created in a type folder (for example Hitscan)"));
				return false;
			}
			return true;
		};
		auto CanDuplicateRecord = [RegistryPtr](const FName InternalPath, const FString&, FText* OutErrorMsg)
		{
			if (FindTypeForPath(*RegistryPtr, InternalPath.ToString()).IsNone())
			{
				SetOptionalErrorMessage(OutErrorMsg, LOCTEXT("DuplicateOutsideType", "Only records in a type folder can be duplicated"));
				return false;
			}
			return true;
		};
		// The engine's ConfigureCreation gets no folder, so the folder CanCreate last approved (it runs when the menu opens, right before the click) says which type to pick a parent from.
		const TSharedRef<FString> CreateFolder = MakeShared<FString>();
		auto CanCreateRememberFolder = [CanCreateRecord, CreateFolder](const FName Folder, const FString& Disk, FText* OutErrorMsg)
		{
			*CreateFolder = Folder.ToString();
			return CanCreateRecord(Folder, Disk, OutErrorMsg);
		};
		auto ConfigureCreation = [RegistryPtr, CreateFolder](FString& OutBaseName, FStructOnScope& OutConfig)
		{
			const FName TypeName = FindTypeForFolder(*RegistryPtr, *CreateFolder);
			FName Parent;
			if (TypeName.IsNone() || !PickParent(TypeName, RegistryPtr->GetIDs(TypeName), Parent))
			{
				return false;
			}
			OutConfig = FStructOnScope(FLithosNewRecordConfig::StaticStruct());
			reinterpret_cast<FLithosNewRecordConfig*>(OutConfig.GetStructMemory())->Parent = Parent;
			OutBaseName = TEXT("NewRecord");
			return true;
		};
		auto CreateRecord = [RegistryPtr](const FName InternalPath, const FString& Filename, const FStructOnScope& Config)
		{
			const bool bHasConfig = Config.IsValid() && Config.GetStruct() == FLithosNewRecordConfig::StaticStruct();
			const FName Parent = bHasConfig ? reinterpret_cast<const FLithosNewRecordConfig*>(Config.GetStructMemory())->Parent : NAME_None;
			FText Error;
			if (!CreateRecordFile(*RegistryPtr, InternalPath.ToString(), Filename, Parent, &Error))
			{
				UE_LOG(LogLithosEditor, Warning, TEXT("Could not create %s: %s"), *Filename, *Error.ToString());
				return false;
			}
			return true;
		};
		auto CanCopyOrMove = [](const FName, const FString&, const FString&, FText* OutErrorMsg) { SetOptionalErrorMessage(OutErrorMsg, ReadOnlyError); return false; };

		// Type, display name and color come from the folder; this delegate runs before the file actions' own values.
		auto GetAttribute = [RegistryPtr](const FName InFilePath, const FString& InFilename, const bool InIncludeMetaData, const FName InAttributeKey, FContentBrowserItemDataAttributeValue& OutValue)
		{
			if (InAttributeKey == ContentBrowserItemAttributes::ItemTypeName || InAttributeKey == ContentBrowserItemAttributes::ItemTypeDisplayName || InAttributeKey == ContentBrowserItemAttributes::ItemColor)
			{
				const FName TypeName = FindTypeForPath(*RegistryPtr, FNameBuilder(InFilePath));
				if (InAttributeKey == ContentBrowserItemAttributes::ItemTypeName)
				{
					OutValue.SetValue(FString::Printf(TEXT("/Script/Lithos.%s"), TypeName.IsNone() ? TEXT("DataFile") : *TypeName.ToString()));
				}
				else if (InAttributeKey == ContentBrowserItemAttributes::ItemTypeDisplayName)
				{
					OutValue.SetValue(FText::FromString(TypeName.IsNone() ? FString(OtherFilesTypeName) : TypeName.ToString()));
				}
				else
				{
					OutValue.SetValue(ColorForType(TypeName).ToString());
				}
				return true;
			}
			return FDefaultFileActions::GetItemAttribute(InFilePath, InFilename, InIncludeMetaData, InAttributeKey, OutValue);
		};

		FFileConfigData Config;

		FDirectoryActions DirectoryActions;
		DirectoryActions.CanCreate.BindLambda(CanCreateFolder);
		DirectoryActions.CanDelete.BindLambda(CanDeleteFolder);
		DirectoryActions.CanRename.BindLambda(CanRename);
		DirectoryActions.CanCopy.BindLambda(CanCopyOrMove);
		DirectoryActions.CanMove.BindLambda(CanCopyOrMove);
		DirectoryActions.PassesFilter.BindStatic(&FDefaultFileActions::ItemPassesFilter, false);
		DirectoryActions.GetAttribute.BindStatic(&FDefaultFileActions::GetItemAttribute);
		Config.SetDirectoryActions(DirectoryActions);

		FFileActions FileActions;
		FileActions.TypeExtension = TEXT("jsonc");
		FileActions.TypeName = FTopLevelAssetPath(TEXT("/Script/Lithos.DataFile")); // fake path; the real type shows through GetAttribute
		FileActions.TypeDisplayName = LOCTEXT("TypeName", "Data Record");
		FileActions.TypeShortDescription = LOCTEXT("TypeShort", "Data Record");
		FileActions.TypeFullDescription = LOCTEXT("TypeFull", "Lithos record (JSONC)");
		FileActions.TypeColor = FLinearColor(0.6f, 0.6f, 0.6f);
		FileActions.CanCreate.BindLambda(CanCreateRememberFolder);
		FileActions.ConfigureCreation.BindLambda(ConfigureCreation);
		FileActions.Create.BindLambda(CreateRecord);
		FileActions.CanDelete.BindLambda(CanDeleteRecord);
		FileActions.CanRename.BindLambda(CanRenameRecord);
		FileActions.CanCopy.BindLambda(CanCopyOrMove);
		FileActions.CanMove.BindLambda(CanCopyOrMove);
		FileActions.CanDuplicate.BindLambda(CanDuplicateRecord);
		// Edit opens the record editor (T-159); a file that is not a loaded record (load error, no type folder) still opens in VS Code, where the error can be fixed.
		FileActions.Edit.BindLambda([](const FName, const FString& InFilename)
		{
			FText Error;
			if (OpenRecordEditor(InFilename, Error))
			{
				return true;
			}
			UE_LOG(LogLithosEditor, Log, TEXT("%s: %s; opening it in VS Code instead"), *InFilename, *Error.ToString());
			return OpenInVSCode(InFilename);
		});
		FileActions.PassesFilter.BindStatic(&FDefaultFileActions::ItemPassesFilter, true);
		FileActions.GetAttribute.BindLambda(GetAttribute);
		Config.RegisterFileActions(FileActions);

		return Config;
	}
}

#undef LOCTEXT_NAMESPACE
