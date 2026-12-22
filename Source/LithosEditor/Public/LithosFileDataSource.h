// Copyright Broken Rock Studios LLC. All Rights Reserved.

#pragma once

#include "ContentBrowserFileDataSource.h"
#include "LithosRename.h"
#include "LithosFileDataSource.generated.h"

class FLithosRegistry;

/**
 * The Content Browser source for the Data folders (T-231). The engine's file source asks the actions' CanCopy and CanMove delegates nowhere (it checks only the
 * destination folder on disk), so a drag in the Content Browser would copy or move record files. This subclass refuses copies, and allows a move only between
 * the folders of the record's own type (the ID is the file name, so that changes nothing; another type would be another record).
 * Rename rewrites the records that name the old ID before the file is renamed, and Delete is refused for a record others name (T-232). Both ask the user first.
 * Folders stay read-only. Without Configure every change is refused.
 */
UCLASS(MinimalAPI)
class ULithosFileDataSource : public UContentBrowserFileDataSource
{
	GENERATED_BODY()

public:
	/**
	 * Registry must outlive the source. Access reads and writes the files; Confirm shows a question and returns whether the user said yes (null: a modal Yes/No dialog).
	 */
	LITHOSEDITOR_API void Configure(const FLithosRegistry* InRegistry, const Lithos::FLithosFileAccess& InAccess, TFunction<bool(const FText& Title, const FText& Message)> InConfirm = nullptr);

	virtual bool RenameItem(const FContentBrowserItemData& InItem, const FString& InNewName, FContentBrowserItemData& OutNewItem) override;
	virtual bool DeleteItem(const FContentBrowserItemData& InItem) override;
	virtual bool BulkDeleteItems(TArrayView<const FContentBrowserItemData> InItems) override;
	virtual bool CanCopyItem(const FContentBrowserItemData& InItem, const FName InDestPath, FText* OutErrorMsg) override;
	virtual bool CopyItem(const FContentBrowserItemData& InItem, const FName InDestPath) override;
	virtual bool BulkCopyItems(TArrayView<const FContentBrowserItemData> InItems, const FName InDestPath) override;
	virtual bool CanMoveItem(const FContentBrowserItemData& InItem, const FName InDestPath, FText* OutErrorMsg) override;
	virtual bool MoveItem(const FContentBrowserItemData& InItem, const FName InDestPath) override;
	virtual bool BulkMoveItems(TArrayView<const FContentBrowserItemData> InItems, const FName InDestPath) override;

private:
	bool Ask(const FText& Title, const FText& Message) const;
	/** The record a file item is, or false (a folder, a file that is not a loaded record). */
	bool FindRecord(const FContentBrowserItemData& InItem, FLithosKey& OutKey, FString& OutFilename);
	bool ConfirmDelete(TArrayView<const FContentBrowserItemData> InItems);

	const FLithosRegistry* Registry = nullptr;
	Lithos::FLithosFileAccess Access;
	TFunction<bool(const FText&, const FText&)> Confirm;
};
