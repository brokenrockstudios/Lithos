// Copyright Broken Rock Studios LLC. All Rights Reserved.

#include "LithosIdCustomization.h"

#include "DetailWidgetRow.h"
#include "HAL/FileManager.h"
#include "IDetailChildrenBuilder.h"
#include "PropertyHandle.h"
#include "LithosContentSource.h"
#include "LithosId.h"
#include "LithosRegistry.h"
#include "Styling/AppStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SSearchableComboBox.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"
#include "DetailLayoutBuilder.h"

#define LOCTEXT_NAMESPACE "LithosIdCustomization"

namespace LithosIdCustomizationPrivate
{
	const TCHAR* const NoneLabel = TEXT("(none)");

	TArray<TSharedPtr<FString>> ToOptions(const TArray<FName>& Names)
	{
		TArray<TSharedPtr<FString>> Out;
		Out.Add(MakeShared<FString>(NoneLabel));
		for (const FName Name : Names)
		{
			Out.Add(MakeShared<FString>(Name.ToString()));
		}
		return Out;
	}

	FName FromLabel(const FString& Label)
	{
		return Label == NoneLabel ? NAME_None : FName(*Label);
	}
}
using namespace LithosIdCustomizationPrivate;

TSharedRef<IPropertyTypeCustomization> FLithosIdCustomization::MakeInstance()
{
	return MakeShared<FLithosIdCustomization>();
}

void FLithosIdCustomization::CustomizeHeader(TSharedRef<IPropertyHandle> StructHandle, FDetailWidgetRow& HeaderRow, IPropertyTypeCustomizationUtils& Utils)
{
	TypeHandle = StructHandle->GetChildHandle(GET_MEMBER_NAME_CHECKED(FLithosId, Type));
	IdHandle = StructHandle->GetChildHandle(GET_MEMBER_NAME_CHECKED(FLithosId, ID));
	// For an array element the engine answers with the array property's meta.
	MetaType = FName(*StructHandle->GetMetaData(TEXT("LithosType")));

	RefreshIdOptions();
	RefreshTypeOptions();

	const FSlateFontInfo Font = IDetailLayoutBuilder::GetDetailFont();

	TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);

	// A list that names no type in its meta picks the type per entry.
	if (MetaType.IsNone())
	{
		Row->AddSlot().AutoWidth().Padding(0, 0, 4, 0)
		[
			SNew(SBox).WidthOverride(110.f)
			[
				SAssignNew(TypeCombo, SSearchableComboBox)
				.OptionsSource(&TypeOptions)
				.OnGenerateWidget_Lambda([Font](TSharedPtr<FString> Item) { return SNew(STextBlock).Text(FText::FromString(*Item)).Font(Font); })
				.OnComboBoxOpening_Lambda([this]() { RefreshTypeOptions(); if (TypeCombo) { TypeCombo->RefreshOptions(); } })
				.OnSelectionChanged_Lambda([this](TSharedPtr<FString> Item, ESelectInfo::Type)
				{
					if (Item.IsValid() && TypeHandle.IsValid())
					{
						TypeHandle->SetValue(FromLabel(*Item));
						RefreshIdOptions();
						if (IdCombo) { IdCombo->RefreshOptions(); }
					}
				})
				[
					SNew(STextBlock)
					.Font(Font)
					.Text_Lambda([this]() { const FName Type = GetTypeValue(); return Type.IsNone() ? FText::FromString(NoneLabel) : FText::FromName(Type); })
				]
			]
		];
	}

	Row->AddSlot().FillWidth(1.f)
	[
		SAssignNew(IdCombo, SSearchableComboBox)
		.OptionsSource(&IdOptions)
		.OnGenerateWidget_Lambda([Font](TSharedPtr<FString> Item) { return SNew(STextBlock).Text(FText::FromString(*Item)).Font(Font); })
		.OnComboBoxOpening_Lambda([this]() { RefreshIdOptions(); if (IdCombo) { IdCombo->RefreshOptions(); } })
		.OnSelectionChanged_Lambda([this](TSharedPtr<FString> Item, ESelectInfo::Type)
		{
			if (Item.IsValid() && IdHandle.IsValid())
			{
				IdHandle->SetValue(FromLabel(*Item));
			}
		})
		[
			SNew(STextBlock).Font(Font).Text(this, &FLithosIdCustomization::GetIdText)
		]
	];

	Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(4, 0, 0, 0)
	[
		SNew(SImage)
		.Image(FAppStyle::GetBrush("Icons.Warning"))
		.ToolTipText(this, &FLithosIdCustomization::GetWarningText)
		.Visibility(this, &FLithosIdCustomization::GetWarningVisibility)
	];

	Row->AddSlot().AutoWidth().Padding(4, 0, 0, 0)
	[
		SNew(SButton)
		.Text(LOCTEXT("Open", "Open"))
		.ToolTipText(LOCTEXT("OpenTip", "Open this record's file"))
		.IsEnabled_Lambda([this]() { return CanOpenFile(); })
		.OnClicked(this, &FLithosIdCustomization::OnOpenFile)
	];

	HeaderRow
		.NameContent()[StructHandle->CreatePropertyNameWidget()]
		.ValueContent().MinDesiredWidth(250.f).MaxDesiredWidth(600.f)[Row];
}

FName FLithosIdCustomization::GetTypeValue() const
{
	FName Value;
	if (TypeHandle.IsValid())
	{
		TypeHandle->GetValue(Value);
	}
	return Value;
}

FName FLithosIdCustomization::GetIdValue() const
{
	FName Value;
	if (IdHandle.IsValid() && IdHandle->GetValue(Value) != FPropertyAccess::Success)
	{
		return NAME_None;
	}
	return Value;
}

FName FLithosIdCustomization::GetEffectiveType() const
{
	const FName Own = GetTypeValue();
	return Own.IsNone() ? MetaType : Own;
}

FText FLithosIdCustomization::GetIdText() const
{
	FName Value;
	if (IdHandle.IsValid() && IdHandle->GetValue(Value) == FPropertyAccess::MultipleValues)
	{
		return LOCTEXT("Multiple", "Multiple Values");
	}
	return Value.IsNone() ? FText::FromString(NoneLabel) : FText::FromName(Value);
}

FText FLithosIdCustomization::GetWarningText() const
{
	return FText::FromString(Lithos::ValidateId(FLithosRegistry::Get(), MetaType, FLithosId(GetTypeValue(), GetIdValue()), /*bAllowNone*/ true));
}

EVisibility FLithosIdCustomization::GetWarningVisibility() const
{
	return GetWarningText().IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible;
}

bool FLithosIdCustomization::CanOpenFile() const
{
	const FLithosRecord* Record = FLithosRegistry::Get().FindRecord(GetEffectiveType(), GetIdValue());
	return Record && IFileManager::Get().FileExists(*Record->SourceFile);
}

FReply FLithosIdCustomization::OnOpenFile() const
{
	if (const FLithosRecord* Record = FLithosRegistry::Get().FindRecord(GetEffectiveType(), GetIdValue()))
	{
		LithosEditor::OpenInVSCode(Record->SourceFile);
	}
	return FReply::Handled();
}

void FLithosIdCustomization::RefreshIdOptions()
{
	IdOptions = ToOptions(Lithos::GetIdOptions(FLithosRegistry::Get(), GetEffectiveType()));
}

void FLithosIdCustomization::RefreshTypeOptions()
{
	TArray<FName> Types = FLithosRegistry::Get().GetTypeNames();
	Types.Sort([](const FName& A, const FName& B) { return A.LexicalLess(B); });
	TypeOptions = ToOptions(Types);
}

#undef LOCTEXT_NAMESPACE
