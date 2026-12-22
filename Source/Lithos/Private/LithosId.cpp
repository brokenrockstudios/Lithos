// Copyright Broken Rock Studios LLC. All Rights Reserved.

#include "LithosId.h"

namespace Lithos
{
	TArray<FName> GetIdOptions(const FLithosRegistry& Registry, FName Type)
	{
		return Registry.GetIDs(Type);
	}

	FString ValidateId(const FLithosRegistry& Registry, FName ExpectedType, const FLithosId& Id, bool bAllowNone)
	{
		if (Id.IsNone())
		{
			return bAllowNone ? FString() : TEXT("no record chosen");
		}
		if (!ExpectedType.IsNone() && !Id.Type.IsNone() && Id.Type != ExpectedType)
		{
			return FString::Printf(TEXT("'%s' is typed %s, but this property takes %s records"), *Id.ID.ToString(), *Id.Type.ToString(), *ExpectedType.ToString());
		}
		const FName Type = Id.Type.IsNone() ? ExpectedType : Id.Type;
		if (Type.IsNone())
		{
			return FString::Printf(TEXT("'%s' has no record type: set meta=(LithosType=\"...\") on the property or Type on the ID"), *Id.ID.ToString());
		}
		if (!Registry.FindType(Type))
		{
			return FString::Printf(TEXT("'%s' names an unknown record type %s"), *Id.ID.ToString(), *Type.ToString());
		}

		const FLithosKey Key(Type, Id.ID);
		if (Registry.FindDefinitionScope(Key))
		{
			return FString();
		}
		if (const FLithosRecord* Record = Registry.FindRecord(Key))
		{
			if (Record->bAbstract)
			{
				return FString::Printf(TEXT("%s '%s' is abstract (it only gives values to records that extend it)"), *Type.ToString(), *Id.ID.ToString());
			}
			return FString::Printf(TEXT("%s '%s' failed to build; see the Lithos errors in the log"), *Type.ToString(), *Id.ID.ToString());
		}
		for (const FName OtherType : Registry.GetTypeNames())
		{
			if (OtherType != Type && Registry.FindRecord(OtherType, Id.ID))
			{
				return FString::Printf(TEXT("'%s' is a %s record, not a %s"), *Id.ID.ToString(), *OtherType.ToString(), *Type.ToString());
			}
		}
		return FString::Printf(TEXT("no %s record named '%s'"), *Type.ToString(), *Id.ID.ToString());
	}
}
