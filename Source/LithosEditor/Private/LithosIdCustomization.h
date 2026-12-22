// Copyright Broken Rock Studios LLC. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "IPropertyTypeCustomization.h"

class IPropertyHandle;
class SSearchableComboBox;

/**
 * Draws an FLithosId (T-222): a dropdown of the records of the property's `LithosType` (a second dropdown for the type when the
 * property names none), a warning icon with the reason when the ID is unknown or of another type, and a button that opens the
 * record's file. The option list and the warning text come from Lithos::GetIdOptions and Lithos::ValidateId, which have the tests.
 */
class FLithosIdCustomization : public IPropertyTypeCustomization
{
public:
	static TSharedRef<IPropertyTypeCustomization> MakeInstance();

	virtual void CustomizeHeader(TSharedRef<IPropertyHandle> StructHandle, FDetailWidgetRow& HeaderRow, IPropertyTypeCustomizationUtils& Utils) override;
	virtual void CustomizeChildren(TSharedRef<IPropertyHandle> StructHandle, IDetailChildrenBuilder& ChildBuilder, IPropertyTypeCustomizationUtils& Utils) override {}

private:
	/** The type this property takes: the Type child if set, else the `LithosType` meta, else None. */
	FName GetEffectiveType() const;
	FName GetTypeValue() const;
	FName GetIdValue() const;
	FText GetIdText() const;
	FText GetWarningText() const;
	EVisibility GetWarningVisibility() const;
	bool CanOpenFile() const;
	FReply OnOpenFile() const;
	void RefreshIdOptions();
	void RefreshTypeOptions();

	TSharedPtr<IPropertyHandle> TypeHandle;
	TSharedPtr<IPropertyHandle> IdHandle;
	/** The property's `LithosType` meta, empty when the list mixes types. */
	FName MetaType;

	TArray<TSharedPtr<FString>> IdOptions;
	TArray<TSharedPtr<FString>> TypeOptions;
	TSharedPtr<SSearchableComboBox> IdCombo;
	TSharedPtr<SSearchableComboBox> TypeCombo;
};
