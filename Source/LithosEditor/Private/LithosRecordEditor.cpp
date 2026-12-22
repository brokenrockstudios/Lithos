// Copyright Broken Rock Studios LLC. All Rights Reserved.

#include "LithosRecordEditor.h"

#include "Containers/Ticker.h"
#include "DetailLayoutBuilder.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/FileManager.h"
#include "IDetailCustomization.h"
#include "IDetailPropertyRow.h"
#include "IDetailsView.h"
#include "IPropertyTypeCustomization.h"
#include "ISourceControlModule.h"
#include "IStructureDetailsView.h"
#include "Misc/FileHelper.h"
#include "Misc/MessageDialog.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "PropertyEditorModule.h"
#include "IDetailChildrenBuilder.h"
#include "DetailWidgetRow.h"
#include "PropertyHandle.h"
#include "RockAssetRef.h"
#include "RockAssetRefDisplay.h"
#include "LithosContentSource.h"
#include "LithosEdit.h"
#include "LithosKey.h"
#include "LithosRegistry.h"
#include "LithosReload.h"
#include "SourceControlHelpers.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SWindow.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "LithosEditor"

DEFINE_LOG_CATEGORY_STATIC(LogLithosRecordEditor, Log, All);

namespace LithosEditor
{
	namespace LithosRecordEditorPrivate
	{
		FString NormalizePath(const FString& Path)
		{
			FString Full = FPaths::ConvertRelativePathToFull(Path);
			FPaths::NormalizeFilename(Full);
			return Full;
		}
	}
	using namespace LithosRecordEditorPrivate;

	bool FindRecordForFile(const FLithosRegistry& Registry, const FString& Filename, FLithosKey& OutKey)
	{
		const auto Normalize = NormalizePath;
		const FString Wanted = Normalize(Filename);
		const FName ID(*FPaths::GetBaseFilename(Filename));
		for (const FLithosKey& Key : Registry.GetRecordKeys())
		{
			if (Key.ID != ID)
			{
				continue;
			}
			const FLithosRecord* Record = Registry.FindRecord(Key);
			if (Record && Normalize(Record->SourceFile).Equals(Wanted, ESearchCase::IgnoreCase))
			{
				OutKey = Key;
				return true;
			}
		}
		return false;
	}

	bool FindRecordForLayerFile(const FLithosRegistry& Registry, const FString& Filename, FLithosKey& OutKey)
	{
		if (FindRecordForFile(Registry, Filename, OutKey))
		{
			return true;
		}
		const FString Wanted = NormalizePath(Filename);
		const FName ID(*FPaths::GetBaseFilename(Filename));
		for (const FLithosKey& Key : Registry.GetRecordKeys())
		{
			const FLithosRecord* Record = Key.ID == ID ? Registry.FindRecord(Key) : nullptr;
			if (Record && Record->Layers.ContainsByPredicate([&Wanted](const FLithosLayer& Layer) { return NormalizePath(Layer.File).Equals(Wanted, ESearchCase::IgnoreCase); }))
			{
				OutKey = Key;
				return true;
			}
		}
		return false;
	}

	bool IsOverridden(const FLithosRegistry& Registry, const FLithosKey& Key, const FString& Filename, FName& OutRoot)
	{
		const FLithosRecord* Record = Registry.FindRecord(Key);
		if (!Record || NormalizePath(Record->SourceFile).Equals(NormalizePath(Filename), ESearchCase::IgnoreCase))
		{
			return false;
		}
		OutRoot = Record->Root;
		return true;
	}

	bool SaveRecordText(const FString& Filename, const FString& ExpectedCurrent, const FString& NewText, FText& OutError, bool bUseSourceControl)
	{
		FString OnDisk;
		if (!FFileHelper::LoadFileToString(OnDisk, *Filename))
		{
			OutError = FText::Format(LOCTEXT("SaveReadFailed", "Could not read {0}"), FText::FromString(Filename));
			return false;
		}
		if (OnDisk != ExpectedCurrent)
		{
			OutError = LOCTEXT("SaveChangedOnDisk", "The file changed on disk since the editor read it. Use Reload (this discards your edits) or save a copy by hand.");
			return false;
		}
		if (NewText == OnDisk)
		{
			return true;
		}

		IFileManager& FileManager = IFileManager::Get();
		if (bUseSourceControl && ISourceControlModule::Get().IsEnabled())
		{
			USourceControlHelpers::CheckOutOrAddFile(Filename, /*bSilent*/ true);
		}
		if (FileManager.IsReadOnly(*Filename))
		{
			OutError = FText::Format(LOCTEXT("SaveReadOnly", "{0} is read-only and could not be checked out (is Perforce connected?). Check it out, then save again."), FText::FromString(Filename));
			return false;
		}

		TArray<uint8> Bytes;
		FFileHelper::LoadFileToArray(Bytes, *Filename);
		const bool bHadBom = Bytes.Num() >= 3 && Bytes[0] == 0xEF && Bytes[1] == 0xBB && Bytes[2] == 0xBF;
		if (!FFileHelper::SaveStringToFile(NewText, *Filename, bHadBom ? FFileHelper::EEncodingOptions::ForceUTF8 : FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
		{
			OutError = FText::Format(LOCTEXT("SaveWriteFailed", "Could not write {0}"), FText::FromString(Filename));
			return false;
		}
		return true;
	}

	namespace LithosRecordEditorPrivate
	{
		using FEditHolder = TSharedRef<TSharedPtr<FLithosRecordEdit>>;

		/** Gives every row of the definition a reset arrow that means "differs from the parent" and resets to the parent's value. */
		class FRecordCustomization : public IDetailCustomization
		{
		public:
			FRecordCustomization(FEditHolder InHolder, TFunction<void()> InRefresh) : Holder(InHolder), Refresh(MoveTemp(InRefresh)) {}

			virtual void CustomizeDetails(IDetailLayoutBuilder& DetailBuilder) override
			{
				const FEditHolder EditHolder = Holder;
				const TFunction<void()> RefreshView = Refresh;

				const auto PathOf = [](const FLithosRecordEdit& Edit, const TSharedPtr<IPropertyHandle>& Handle)
				{
					TArray<void*> Raw;
					if (Handle.IsValid())
					{
						Handle->AccessRawData(Raw);
					}
					if (Raw.Num() != 1)
					{
						return FString();
					}
					return Edit.FindPath(Raw[0], Handle->GetProperty());
				};

				const FResetToDefaultOverride Override = FResetToDefaultOverride::Create(
					FIsResetToDefaultVisible::CreateLambda([EditHolder, PathOf](TSharedPtr<IPropertyHandle> Handle)
					{
						const FString Path = EditHolder->IsValid() ? PathOf(**EditHolder, Handle) : FString();
						return !Path.IsEmpty() && (*EditHolder)->DiffersFromParent(Path);
					}),
					FResetToDefaultHandler::CreateLambda([EditHolder, PathOf, RefreshView](TSharedPtr<IPropertyHandle> Handle)
					{
						const FString Path = EditHolder->IsValid() ? PathOf(**EditHolder, Handle) : FString();
						if (!Path.IsEmpty() && (*EditHolder)->ResetToParent(Path))
						{
							RefreshView();
						}
					}),
					/*bPropagateToChildren*/ true);

				const UScriptStruct* Struct = (*Holder)->GetStruct();
				for (TFieldIterator<FProperty> It(Struct); It; ++It)
				{
					const TSharedRef<IPropertyHandle> Handle = DetailBuilder.GetProperty(It->GetFName(), Struct);
					if (Handle->IsValidHandle())
					{
						if (IDetailPropertyRow* Row = DetailBuilder.EditDefaultProperty(Handle))
						{
							Row->OverrideResetToDefault(Override);
						}
					}
				}
			}

		private:
			FEditHolder Holder;
			TFunction<void()> Refresh;
		};

		/**
		 * Draws an FRockAssetRef in the mode of the window's toggle (T-1270): Source or Path alone on the field's own row (no children, so no
		 * expand arrow), or both as child rows. Registered on the record editor's details view only, so other panels keep the default layout.
		 */
		class FAssetRefCustomization : public IPropertyTypeCustomization
		{
		public:
			virtual void CustomizeHeader(TSharedRef<IPropertyHandle> StructHandle, FDetailWidgetRow& HeaderRow, IPropertyTypeCustomizationUtils& Utils) override
			{
				Mode = GetAssetRefDisplay();
				HeaderRow.NameContent()[StructHandle->CreatePropertyNameWidget()];
				if (!IsSingleRow(Mode))
				{
					return;
				}
				const TSharedPtr<IPropertyHandle> Shown = Mode == ERockAssetRefDisplay::Path
					? StructHandle->GetChildHandle(GET_MEMBER_NAME_CHECKED(FRockAssetRef, Path))
					: StructHandle->GetChildHandle(GET_MEMBER_NAME_CHECKED(FRockAssetRef, Source));
				if (!Shown.IsValid())
				{
					return;
				}
				// Path: the engine's soft-object-path customization (the asset picker with its browse button), as the child row would draw it.
				HeaderRow.ValueContent().MinDesiredWidth(250.0f).MaxDesiredWidth(600.0f)
				[
					Mode == ERockAssetRefDisplay::Path ? Shown->CreatePropertyValueWidgetWithCustomization(nullptr) : Shown->CreatePropertyValueWidget()
				];
			}

			virtual void CustomizeChildren(TSharedRef<IPropertyHandle> StructHandle, IDetailChildrenBuilder& ChildBuilder, IPropertyTypeCustomizationUtils& Utils) override
			{
				if (IsSingleRow(Mode))
				{
					return;
				}
				uint32 Count = 0;
				StructHandle->GetNumChildren(Count);
				for (uint32 Index = 0; Index < Count; ++Index)
				{
					if (const TSharedPtr<IPropertyHandle> Child = StructHandle->GetChildHandle(Index))
					{
						ChildBuilder.AddProperty(Child.ToSharedRef());
					}
				}
			}

		private:
			ERockAssetRefDisplay Mode = ERockAssetRefDisplay::Both;
		};

		class SRecordEditor : public SCompoundWidget
		{
		public:
			SLATE_BEGIN_ARGS(SRecordEditor) {}
			SLATE_END_ARGS()

			void Construct(const FArguments&, const FString& InFilename, const FLithosKey& InKey, TSharedRef<FLithosRecordEdit> InEdit)
			{
				Filename = InFilename;
				Key = InKey;
				*Holder = InEdit;

				FPropertyEditorModule& PropertyEditor = FModuleManager::LoadModuleChecked<FPropertyEditorModule>("PropertyEditor");
				FDetailsViewArgs ViewArgs;
				ViewArgs.bAllowSearch = true;
				ViewArgs.bHideSelectionTip = true;
				ViewArgs.NameAreaSettings = FDetailsViewArgs::HideNameArea;
				const FStructureDetailsViewArgs StructArgs;
				Details = PropertyEditor.CreateStructureDetailView(ViewArgs, StructArgs, TSharedPtr<FStructOnScope>());

				const TWeakPtr<SRecordEditor> WeakSelf = StaticCastSharedRef<SRecordEditor>(AsShared());
				Details->GetDetailsView()->RegisterInstancedCustomPropertyLayout(const_cast<UScriptStruct*>(InEdit->GetStruct()),
					FOnGetDetailCustomizationInstance::CreateLambda([Holder = Holder, WeakSelf]() -> TSharedRef<IDetailCustomization>
					{
						return MakeShared<FRecordCustomization>(Holder, [WeakSelf]() { if (const TSharedPtr<SRecordEditor> Pinned = WeakSelf.Pin()) { Pinned->RefreshLater(); } });
					}));
				Details->GetDetailsView()->RegisterInstancedCustomPropertyTypeLayout(FRockAssetRef::StaticStruct()->GetFName(),
					FOnGetPropertyTypeCustomizationInstance::CreateLambda([]() -> TSharedRef<IPropertyTypeCustomization> { return MakeShared<FAssetRefCustomization>(); }));
				// The toggle in any record editor window redraws the rows of all of them.
				OnAssetRefDisplayChanged().AddSP(this, &SRecordEditor::RefreshNow);
				Details->SetStructureData(InEdit->GetEditedStruct());

				FName TopRoot;
				bReadOnly = IsOverridden(FLithosRegistry::Get(), Key, Filename, TopRoot);
				Details->GetDetailsView()->SetIsPropertyEditingEnabledDelegate(FIsPropertyEditingEnabled::CreateLambda([this]() { return !bReadOnly; }));
				const FText OverrideLine = bReadOnly
					? FText::Format(LOCTEXT("OverriddenBy", "Overridden by {0}: the values below do not count and this file cannot be saved.\n"), FText::FromName(TopRoot))
					: FText::GetEmpty();

				const FText Parent = InEdit->GetParent().IsNone() ? LOCTEXT("NoParentName", "no parent (the struct's defaults)") : FText::FromName(InEdit->GetParent());
				ChildSlot
				[
					SNew(SBorder)
					.Padding(8.0f)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 4.0f)
						[
							SNew(STextBlock).Text(FText::Format(LOCTEXT("Header", "{0} / {1}, extends {2}\n{4}{3}"), FText::FromName(Key.Type), FText::FromName(Key.ID), Parent, FText::FromString(Filename), OverrideLine))
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 6.0f)
						[
							SNew(STextBlock).AutoWrapText(true)
							.Text(LOCTEXT("Hint", "A reset arrow marks a value set here that differs from the parent; click it to inherit the parent's value again. Values without an arrow are inherited. Save writes only the changed values and keeps the file's comments."))
						]
						+ SVerticalBox::Slot().FillHeight(1.0f)
						[
							Details->GetWidget().ToSharedRef()
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 6.0f, 0.0f, 0.0f)
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().AutoWidth().Padding(0.0f, 0.0f, 6.0f, 0.0f)
							[
								SNew(SButton).Text(LOCTEXT("Save", "Save"))
								.ToolTipText(LOCTEXT("SaveTip", "Write the changed values into the file (checks it out in source control)"))
								.IsEnabled_Lambda([this]() { return (*Holder)->IsDirty(); })
								.OnClicked_Lambda([this]() { Save(); return FReply::Handled(); })
							]
							+ SHorizontalBox::Slot().AutoWidth().Padding(0.0f, 0.0f, 6.0f, 0.0f)
							[
								SNew(SButton).Text(LOCTEXT("Revert", "Revert"))
								.ToolTipText(LOCTEXT("RevertTip", "Throw away the edits made since the last save"))
								.IsEnabled_Lambda([this]() { return (*Holder)->IsDirty(); })
								.OnClicked_Lambda([this]() { (*Holder)->RevertEdits(); RefreshNow(); Status = FText::GetEmpty(); return FReply::Handled(); })
							]
							+ SHorizontalBox::Slot().AutoWidth().Padding(0.0f, 0.0f, 6.0f, 0.0f)
							[
								SNew(SButton).Text(LOCTEXT("Reload", "Reload"))
								.ToolTipText(LOCTEXT("ReloadTip", "Read the file again from disk (discards your edits)"))
								.OnClicked_Lambda([this]() { Reload(); return FReply::Handled(); })
							]
							+ SHorizontalBox::Slot().AutoWidth().Padding(0.0f, 0.0f, 6.0f, 0.0f)
							[
								SNew(SButton).Text(LOCTEXT("OpenInVSCode", "Open in VS Code"))
								.OnClicked_Lambda([this]() { OpenInVSCode(Filename); return FReply::Handled(); })
							]
							+ SHorizontalBox::Slot().AutoWidth().Padding(0.0f, 0.0f, 6.0f, 0.0f)
							[
								SNew(SButton)
								.Text_Lambda([]() { return FText::Format(LOCTEXT("AssetRefDisplay", "Asset refs: {0}"), FText::FromString(AssetRefDisplayName(GetAssetRefDisplay()))); })
								.ToolTipText(LOCTEXT("AssetRefDisplayTip", "How asset references are shown: Source (the text in the file), Path (the resolved asset), or Both. Click to switch; applies to every record editor window and is remembered."))
								.OnClicked_Lambda([]() { SetAssetRefDisplay(NextAssetRefDisplay(GetAssetRefDisplay())); return FReply::Handled(); })
							]
							+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
							[
								SNew(STextBlock).AutoWrapText(true).Text_Lambda([this]() { return Status; })
							]
						]
					]
				];
			}

			bool IsDirty() const { return (*Holder)->IsDirty(); }

		private:
			FString Filename;
			FLithosKey Key;
			FEditHolder Holder = MakeShared<TSharedPtr<FLithosRecordEdit>>();
			TSharedPtr<IStructureDetailsView> Details;
			FText Status;
			bool bReadOnly = false;

			void RefreshNow()
			{
				if (Details.IsValid())
				{
					Details->GetDetailsView()->ForceRefresh();
				}
			}

			/** A reset arrow is clicked inside the row it would rebuild, so the rebuild waits for the next tick. */
			void RefreshLater()
			{
				const TWeakPtr<SRecordEditor> WeakSelf = StaticCastSharedRef<SRecordEditor>(AsShared());
				FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([WeakSelf](float)
				{
					if (const TSharedPtr<SRecordEditor> Pinned = WeakSelf.Pin())
					{
						Pinned->RefreshNow();
					}
					return false;
				}));
			}

			void Save()
			{
				FName Top;
				if (IsOverridden(FLithosRegistry::Get(), Key, Filename, Top))
				{
					Status = FText::Format(LOCTEXT("SaveOverridden", "Not saved: this file is overridden by {0}, its values do not count. Edit the {0} file instead."), FText::FromName(Top));
					return;
				}
				FLithosRecordEdit& Edit = **Holder;
				FString NewText;
				FString Error;
				if (!Edit.BuildText(NewText, Error))
				{
					Status = FText::Format(LOCTEXT("BuildFailed", "Not saved: {0}"), FText::FromString(Error));
					return;
				}
				FText SaveError;
				if (!SaveRecordText(Filename, Edit.GetFileText(), NewText, SaveError))
				{
					Status = FText::Format(LOCTEXT("SaveFailed", "Not saved: {0}"), SaveError);
					return;
				}
				Edit.MarkSaved(NewText);
				// Live reload would notice the file anyway; doing it now makes a running PIE see the change at once.
				const TArray<FLithosKey> Changed = Lithos::ReloadAndLog(FLithosRegistry::Get());
				Status = FText::Format(LOCTEXT("Saved", "Saved. {0} record(s) reloaded."), FText::AsNumber(Changed.Num()));
			}

			void Reload()
			{
				FLithosRegistry& Registry = FLithosRegistry::Get();
				Registry.Reload();
				FString Text;
				FString Error;
				if (!FFileHelper::LoadFileToString(Text, *Filename))
				{
					Status = LOCTEXT("ReloadReadFailed", "Could not read the file.");
					return;
				}
				const TSharedPtr<FLithosRecordEdit> Fresh = FLithosRecordEdit::Create(Registry, Key, Text, Error);
				if (!Fresh.IsValid())
				{
					Status = FText::Format(LOCTEXT("ReloadFailed", "Not reloaded: {0}"), FText::FromString(Error));
					return;
				}
				*Holder = Fresh;
				Details->SetStructureData(Fresh->GetEditedStruct());
				Status = LOCTEXT("Reloaded", "Reloaded from disk.");
			}
		};
	}

	bool OpenRecordEditor(const FString& Filename, FText& OutError)
	{
		if (!FSlateApplication::IsInitialized())
		{
			OutError = LOCTEXT("NoSlate", "The record editor needs the editor UI");
			return false;
		}
		static TMap<FString, TWeakPtr<SWindow>> OpenWindows;
		FString Full = FPaths::ConvertRelativePathToFull(Filename);
		FPaths::NormalizeFilename(Full);
		if (const TWeakPtr<SWindow>* Existing = OpenWindows.Find(Full))
		{
			if (const TSharedPtr<SWindow> Window = Existing->Pin())
			{
				Window->BringToFront();
				return true;
			}
		}

		FLithosRegistry& Registry = FLithosRegistry::Get();
		FLithosKey Key;
		if (!FindRecordForLayerFile(Registry, Filename, Key))
		{
			OutError = LOCTEXT("NotARecord", "This file is not a loaded record (it has a load error, or is not in a type folder)");
			return false;
		}
		FString Text;
		FString Error;
		if (!FFileHelper::LoadFileToString(Text, *Filename))
		{
			OutError = LOCTEXT("OpenReadFailed", "Could not read the file");
			return false;
		}
		const TSharedPtr<FLithosRecordEdit> Edit = FLithosRecordEdit::Create(Registry, Key, Text, Error);
		if (!Edit.IsValid())
		{
			OutError = FText::FromString(Error);
			return false;
		}

		TSharedPtr<SRecordEditor> Editor;
		const TSharedRef<SWindow> Window = SNew(SWindow)
			.Title(FText::Format(LOCTEXT("WindowTitle", "{0} record: {1}"), FText::FromName(Key.Type), FText::FromName(Key.ID)))
			.ClientSize(FVector2D(560.0, 720.0))
			.SupportsMaximize(true)
			.SupportsMinimize(true)
			[
				SAssignNew(Editor, SRecordEditor, Filename, Key, Edit.ToSharedRef())
			];
		Window->SetRequestDestroyWindowOverride(FRequestDestroyWindowOverride::CreateLambda([WeakEditor = TWeakPtr<SRecordEditor>(Editor)](const TSharedRef<SWindow>& ToClose)
		{
			const TSharedPtr<SRecordEditor> Pinned = WeakEditor.Pin();
			if (!Pinned.IsValid() || !Pinned->IsDirty()
				|| FMessageDialog::Open(EAppMsgType::YesNo, LOCTEXT("DiscardEdits", "This record has unsaved edits. Close and discard them?")) == EAppReturnType::Yes)
			{
				FSlateApplication::Get().RequestDestroyWindow(ToClose);
			}
		}));
		OpenWindows.Add(Full, Window);
		FSlateApplication::Get().AddWindow(Window);
		return true;
	}
}

#undef LOCTEXT_NAMESPACE
