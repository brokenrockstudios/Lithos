// Copyright Broken Rock Studios LLC. All Rights Reserved.

#include "Framework/Application/SlateApplication.h"
#include "LithosContentSource.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SUniformGridPanel.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SWindow.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Views/SListView.h"

#define LOCTEXT_NAMESPACE "LithosEditor"

bool LithosEditor::PickParent(FName TypeName, const TArray<FName>& Candidates, FName& OutParent)
{
	OutParent = NAME_None;
	if (!FSlateApplication::IsInitialized())
	{
		return true;
	}

	TArray<TSharedPtr<FName>> Items;
	Items.Add(MakeShared<FName>(NAME_None));
	for (const FName Candidate : Candidates)
	{
		Items.Add(MakeShared<FName>(Candidate));
	}

	struct FState
	{
		bool bAccepted = false;
		TSharedPtr<FName> Selected;
	};
	const TSharedRef<FState> State = MakeShared<FState>();
	State->Selected = Items[0];

	const TSharedRef<SWindow> Window = SNew(SWindow)
		.Title(FText::Format(LOCTEXT("PickParentTitle", "New {0} record"), FText::FromName(TypeName)))
		.ClientSize(FVector2D(360.0, 420.0))
		.SupportsMaximize(false)
		.SupportsMinimize(false);

	auto Accept = [State, Weak = TWeakPtr<SWindow>(Window)]()
	{
		State->bAccepted = true;
		if (const TSharedPtr<SWindow> Pinned = Weak.Pin())
		{
			Pinned->RequestDestroyWindow();
		}
		return FReply::Handled();
	};

	TSharedPtr<SListView<TSharedPtr<FName>>> List;
	Window->SetContent(
		SNew(SBorder)
		.Padding(8.0f)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 6.0f)
			[
				SNew(STextBlock).Text(LOCTEXT("PickParentPrompt", "Parent record (the new record starts as a copy of it):"))
			]
			+ SVerticalBox::Slot().FillHeight(1.0f)
			[
				SAssignNew(List, SListView<TSharedPtr<FName>>)
				.ListItemsSource(&Items)
				.SelectionMode(ESelectionMode::Single)
				.OnGenerateRow_Lambda([](TSharedPtr<FName> Item, const TSharedRef<STableViewBase>& Owner)
				{
					return SNew(STableRow<TSharedPtr<FName>>, Owner)
						[
							SNew(STextBlock).Text(Item->IsNone() ? LOCTEXT("NoParent", "(no parent)") : FText::FromName(*Item))
						];
				})
				.OnSelectionChanged_Lambda([State](TSharedPtr<FName> Item, ESelectInfo::Type) { if (Item) { State->Selected = Item; } })
				.OnMouseButtonDoubleClick_Lambda([Accept](TSharedPtr<FName>) { Accept(); })
			]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right).Padding(0.0f, 6.0f, 0.0f, 0.0f)
			[
				SNew(SUniformGridPanel).SlotPadding(4.0f)
				+ SUniformGridPanel::Slot(0, 0)
				[
					SNew(SButton).HAlign(HAlign_Center).Text(LOCTEXT("CreateRecord", "Create")).OnClicked_Lambda(Accept)
				]
				+ SUniformGridPanel::Slot(1, 0)
				[
					SNew(SButton).HAlign(HAlign_Center).Text(LOCTEXT("Cancel", "Cancel")).OnClicked_Lambda([Weak = TWeakPtr<SWindow>(Window)]()
					{
						if (const TSharedPtr<SWindow> Pinned = Weak.Pin())
						{
							Pinned->RequestDestroyWindow();
						}
						return FReply::Handled();
					})
				]
			]
		]);
	List->SetSelection(Items[0]);

	FSlateApplication::Get().AddModalWindow(Window, nullptr);

	if (State->bAccepted && State->Selected)
	{
		OutParent = *State->Selected;
	}
	return State->bAccepted;
}

#undef LOCTEXT_NAMESPACE
