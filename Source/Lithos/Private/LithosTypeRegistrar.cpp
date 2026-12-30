// Copyright Broken Rock Studios LLC. All Rights Reserved.

#include "LithosTypeRegistrar.h"

namespace LithosTypeRegistrarPrivate
{
	/** Function-local so it exists whichever static initializer runs first. Plain data, no UObject access. */
	TArray<const Lithos::FSelfRegisteredType*>& Pending()
	{
		static TArray<const Lithos::FSelfRegisteredType*> List;
		return List;
	}

	/** As Pending: exists whichever static initializer runs first. */
	TArray<const Lithos::FListBaseDecl*>& ListBases()
	{
		static TArray<const Lithos::FListBaseDecl*> List;
		return List;
	}
}

namespace Lithos
{
	FTypeRegistrar::FTypeRegistrar(const FSelfRegisteredType& InType)
		: Type(InType)
	{
		LithosTypeRegistrarPrivate::Pending().Add(&Type);
	}

	FTypeRegistrar::~FTypeRegistrar()
	{
		LithosTypeRegistrarPrivate::Pending().Remove(&Type);
	}

	TArray<FSelfRegisteredType> GetSelfRegisteredTypes()
	{
		TArray<FSelfRegisteredType> Result;
		for (const FSelfRegisteredType* Type : LithosTypeRegistrarPrivate::Pending())
		{
			Result.Add(*Type);
		}
		return Result;
	}

	FListBaseRegistrar::FListBaseRegistrar(const FListBaseDecl& InDecl)
		: Decl(InDecl)
	{
		LithosTypeRegistrarPrivate::ListBases().Add(&Decl);
	}

	FListBaseRegistrar::~FListBaseRegistrar()
	{
		LithosTypeRegistrarPrivate::ListBases().Remove(&Decl);
	}

	const UScriptStruct* GetDeclaredListBase(const UStruct* Struct, FName Field)
	{
		for (const FListBaseDecl* Decl : LithosTypeRegistrarPrivate::ListBases())
		{
			if (Field == Decl->Field && Struct == Decl->GetStruct())
			{
				return Decl->GetBase();
			}
		}
		return nullptr;
	}

	bool SyncSelfRegisteredTypes(FLithosRegistry& Registry, TSet<FName>& InOutOwned, FString& OutError)
	{
		bool bChanged = false;
		TSet<FName> Live;
		for (const FSelfRegisteredType& Type : GetSelfRegisteredTypes())
		{
			const FName TypeName(Type.TypeName);
			Live.Add(TypeName);
			if (InOutOwned.Contains(TypeName) || Registry.IsTypeRegistered(TypeName))
			{
				continue;
			}
			FLithosTypeDesc Desc;
			Desc.TypeName = TypeName;
			Desc.Folder = Type.Folder;
			if (Type.TextFields)
			{
				TArray<FString> Names;
				FString(Type.TextFields).ParseIntoArray(Names, TEXT(","));
				for (const FString& Name : Names)
				{
					Desc.TextFields.Add(FName(*Name));
				}
			}
			Desc.Struct = Type.GetStruct ? Type.GetStruct() : nullptr;
			if (Type.Bake)
			{
				Desc.Bake = Type.Bake;
			}
			if (Type.Describe)
			{
				Desc.Describe = Type.Describe;
			}
			if (Registry.RegisterType(Desc, OutError))
			{
				InOutOwned.Add(TypeName);
				bChanged = true;
			}
			else
			{
				UE_LOG(LogTemp, Error, TEXT("Lithos: record type \"%s\" refused: %s"), Type.TypeName, *OutError);
			}
		}
		for (auto It = InOutOwned.CreateIterator(); It; ++It)
		{
			if (!Live.Contains(*It))
			{
				Registry.RemoveType(*It);
				It.RemoveCurrent();
				bChanged = true;
			}
		}
		return bChanged;
	}
}
