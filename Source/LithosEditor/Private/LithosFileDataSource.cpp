// Copyright Broken Rock Studios LLC. All Rights Reserved.

#include "LithosFileDataSource.h"

#include "ContentBrowserFileDataCore.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Notifications/NotificationManager.h"
#include "HAL/FileManager.h"
#include "Misc/MessageDialog.h"
#include "Misc/Paths.h"
#include "LithosContentSource.h"
#include "LithosRecordEditor.h"
#include "LithosRegistry.h"
#include "Widgets/Notifications/SNotificationList.h"

#define LOCTEXT_NAMESPACE "LithosEditor"

DEFINE_LOG_CATEGORY_STATIC(LogLithosFileSource, Log, All);

namespace LithosFileDataSourcePrivate
{
	const FText& ReadOnlyError()
	{
		static const FText Error = LOCTEXT("ReadOnly", "Data records cannot be changed here until the Data source is set up (Configure)");
		return Error;
	}

	/** A refusal the user must see: logged, and shown as a notification when Slate runs. */
	void ReportProblem(const FText& Message)
	{
		UE_LOG(LogLithosFileSource, Warning, TEXT("%s"), *Message.ToString());
		if (FSlateApplication::IsInitialized())
		{
			FNotificationInfo Info(Message);
			Info.ExpireDuration = 8.0f;
			FSlateNotificationManager::Get().AddNotification(Info);
		}
	}
}

void ULithosFileDataSource::Configure(const FLithosRegistry* InRegistry, const Lithos::FLithosFileAccess& InAccess, TFunction<bool(const FText& Title, const FText& Message)> InConfirm)
{
	Registry = InRegistry;
	Access = InAccess;
	Confirm = MoveTemp(InConfirm);
}

bool ULithosFileDataSource::Ask(const FText& Title, const FText& Message) const
{
	if (Confirm)
	{
		return Confirm(Title, Message);
	}
	return FMessageDialog::Open(EAppMsgType::YesNo, Message, Title) == EAppReturnType::Yes;
}

bool ULithosFileDataSource::FindRecord(const FContentBrowserItemData& InItem, FLithosKey& OutKey, FString& OutFilename)
{
	return Registry && InItem.IsFile() && GetItemPhysicalPath(InItem, OutFilename) && LithosEditor::FindRecordForFile(*Registry, OutFilename, OutKey);
}

bool ULithosFileDataSource::RenameItem(const FContentBrowserItemData& InItem, const FString& InNewName, FContentBrowserItemData& OutNewItem)
{
	using namespace LithosFileDataSourcePrivate;
	FLithosKey Key;
	FString Filename;
	if (!FindRecord(InItem, Key, Filename))
	{
		return false;
	}

	Lithos::FLithosRenamePlan Plan;
	FText Error;
	if (!Lithos::PlanRename(*Registry, Key, FName(*InNewName), Access, Plan, Error))
	{
		ReportProblem(Error);
		return false;
	}

	TArray<FText> Lines;
	Lines.Add(Plan.References.IsEmpty()
		? LOCTEXT("RenameNoReferences", "No other record names it.")
		: FText::Format(LOCTEXT("RenameReferences", "These {0} references in {1} files are rewritten to the new name:\n{2}"),
			FText::AsNumber(Plan.References.Num()), FText::AsNumber(Plan.NewTexts.Num()), Lithos::DescribeReferences(Plan.References)));
	Lines.Append(Plan.Warnings);
	if (!Ask(LOCTEXT("RenameTitle", "Rename record"), FText::Format(LOCTEXT("RenameQuestion", "Rename {0} to {1}?\n\n{2}"),
		FText::FromString(Key.ToString()), FText::FromName(Plan.NewID), FText::Join(FText::FromString(TEXT("\n\n")), Lines))))
	{
		return false;
	}

	if (!Lithos::ApplyReferenceEdits(Plan, Access, Error))
	{
		ReportProblem(Error);
		return false;
	}
	if (!Super::RenameItem(InItem, InNewName, OutNewItem))
	{
		Lithos::RevertReferenceEdits(Plan, Access);
		ReportProblem(FText::Format(LOCTEXT("RenameFailed", "Could not rename {0}; the records that name it were put back."), FText::FromString(Filename)));
		return false;
	}
	return true;
}

bool ULithosFileDataSource::ConfirmDelete(TArrayView<const FContentBrowserItemData> InItems)
{
	using namespace LithosFileDataSourcePrivate;
	TArray<FText> Names;
	for (const FContentBrowserItemData& Item : InItems)
	{
		FLithosKey Key;
		FString Filename;
		Lithos::FLithosDeletePlan Plan;
		FText Error;
		if (!FindRecord(Item, Key, Filename) || !Lithos::PlanDelete(*Registry, Key, Access, Plan, Error))
		{
			ReportProblem(LOCTEXT("DeleteNotARecord", "Only loaded records can be deleted"));
			return false;
		}
		if (!Lithos::CheckDelete(Plan, /*bForce*/ false, Error))
		{
			ReportProblem(Error);
			return false;
		}
		Names.Add(FText::FromString(Key.ToString()));
	}
	return Ask(LOCTEXT("DeleteTitle", "Delete records"), FText::Format(LOCTEXT("DeleteQuestion", "Delete {0}?\n\nThe files are marked for delete in source control (default changelist). {1}"),
		FText::Join(FText::FromString(TEXT(", ")), Names), Lithos::AssetReferenceWarning()));
}

bool ULithosFileDataSource::DeleteItem(const FContentBrowserItemData& InItem)
{
	return ConfirmDelete(MakeArrayView(&InItem, 1)) && Super::DeleteItem(InItem);
}

bool ULithosFileDataSource::BulkDeleteItems(TArrayView<const FContentBrowserItemData> InItems)
{
	return ConfirmDelete(InItems) && Super::BulkDeleteItems(InItems);
}

bool ULithosFileDataSource::CanCopyItem(const FContentBrowserItemData&, const FName, FText* OutErrorMsg)
{
	ContentBrowserFileData::SetOptionalErrorMessage(OutErrorMsg, LOCTEXT("CopyRefused", "Records are copied with Duplicate"));
	return false;
}

bool ULithosFileDataSource::CopyItem(const FContentBrowserItemData&, const FName)
{
	return false;
}

bool ULithosFileDataSource::BulkCopyItems(TArrayView<const FContentBrowserItemData>, const FName)
{
	return false;
}

bool ULithosFileDataSource::CanMoveItem(const FContentBrowserItemData& InItem, const FName InDestPath, FText* OutErrorMsg)
{
	using namespace ContentBrowserFileData;
	FLithosKey Key;
	FString Filename;
	if (!Registry)
	{
		SetOptionalErrorMessage(OutErrorMsg, LithosFileDataSourcePrivate::ReadOnlyError());
		return false;
	}
	if (!FindRecord(InItem, Key, Filename))
	{
		SetOptionalErrorMessage(OutErrorMsg, LOCTEXT("MoveNotARecord", "Only loaded records can be moved, not folders or other files"));
		return false;
	}
	FName InternalDest;
	FString DestDisk;
	if (!TryConvertVirtualPathToInternal(InDestPath, InternalDest) || !IsKnownFileMount(InternalDest, &DestDisk))
	{
		SetOptionalErrorMessage(OutErrorMsg, LOCTEXT("MoveUnknownFolder", "That folder is not in the Data folders"));
		return false;
	}
	if (LithosEditor::FindTypeForPath(*Registry, InternalDest.ToString() / TEXT("x")) != Key.Type)
	{
		SetOptionalErrorMessage(OutErrorMsg, FText::Format(LOCTEXT("MoveOtherType", "A {0} record stays in the {0} folder: another type would make it a different record"), FText::FromName(Key.Type)));
		return false;
	}
	if (IFileManager::Get().FileExists(*(DestDisk / FPaths::GetCleanFilename(Filename))) && !FPaths::IsSamePath(DestDisk, FPaths::GetPath(Filename)))
	{
		SetOptionalErrorMessage(OutErrorMsg, LOCTEXT("MoveFileExists", "That folder already has a file of that name"));
		return false;
	}
	return Super::CanMoveItem(InItem, InDestPath, OutErrorMsg);
}

bool ULithosFileDataSource::MoveItem(const FContentBrowserItemData& InItem, const FName InDestPath)
{
	return CanMoveItem(InItem, InDestPath, nullptr) && Super::MoveItem(InItem, InDestPath);
}

bool ULithosFileDataSource::BulkMoveItems(TArrayView<const FContentBrowserItemData> InItems, const FName InDestPath)
{
	for (const FContentBrowserItemData& Item : InItems)
	{
		if (!CanMoveItem(Item, InDestPath, nullptr))
		{
			return false;
		}
	}
	return Super::BulkMoveItems(InItems, InDestPath);
}

#undef LOCTEXT_NAMESPACE
