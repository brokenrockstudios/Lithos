// Copyright Broken Rock Studios LLC. All Rights Reserved.

#include "LithosText.h"

#include "LithosRegistry.h"

namespace Lithos
{
	FName TextKey(FName TypeName, FName RecordID, FName Field)
	{
		return FName(*(TypeName.ToString() + TEXT(".") + RecordID.ToString() + TEXT(".") + Field.ToString()));
	}

	FText Text(FName Key)
	{
		return FLithosRegistry::Get().FindText(Key);
	}

	FText FieldText(FName TypeName, FName RecordID, FName Field)
	{
		return Text(FLithosRegistry::Get().GetTextKey(TypeName, RecordID, Field));
	}
}
