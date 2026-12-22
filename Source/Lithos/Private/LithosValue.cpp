// Copyright Broken Rock Studios LLC. All Rights Reserved.

#include "LithosValue.h"

float FLithosValue::Evaluate(float X) const
{
	const int32 Num = Keys.Num();
	if (Num == 0)
	{
		return Constant;
	}
	if (X <= Keys[0].X)
	{
		return Keys[0].Y;
	}
	if (X >= Keys[Num - 1].X)
	{
		return Keys[Num - 1].Y;
	}
	for (int32 i = 1; i < Num; ++i)
	{
		if (X < Keys[i].X)
		{
			const FLithosCurveKey& A = Keys[i - 1];
			const FLithosCurveKey& B = Keys[i];
			if (Interpolation == ELithosCurveInterp::Constant)
			{
				return A.Y;
			}
			return FMath::Lerp(A.Y, B.Y, (X - A.X) / (B.X - A.X));
		}
	}
	return Keys[Num - 1].Y;
}

namespace LithosValuePrivate
{
	/** Function-local so it exists whichever static initializer runs first. */
	TArray<const Lithos::FValueInputsDecl*>& Declarations()
	{
		static TArray<const Lithos::FValueInputsDecl*> List;
		return List;
	}

	void CheckStruct(const UStruct* Struct, const void* Instance, const FString& Prefix, TArray<FString>& OutMessages, bool& bOk)
	{
		for (TFieldIterator<FProperty> It(Struct); It; ++It)
		{
			const FProperty* Property = *It;
			const FArrayProperty* ArrayProperty = CastField<FArrayProperty>(Property);
			const FMapProperty* MapProperty = CastField<FMapProperty>(Property);
			const FStructProperty* StructProperty = CastField<FStructProperty>(ArrayProperty ? ArrayProperty->Inner : MapProperty ? MapProperty->ValueProp : Property);
			if (!StructProperty)
			{
				continue;
			}
			// An inherited field is declared under the struct that owns it, as the schema looks it up.
			const bool bValue = StructProperty->Struct == FLithosValue::StaticStruct();
			TArray<FName> Allowed;
			if (bValue && !Lithos::GetValueInputs(Property->GetOwnerStruct(), Property->GetFName(), Allowed))
			{
				continue;
			}
			const FString Path = Prefix + Property->GetName();
			auto Visit = [&](const void* Element, const FString& ElementPath)
			{
				if (bValue)
				{
					bOk &= Lithos::CheckValueInput(*static_cast<const FLithosValue*>(Element), ElementPath, Allowed, OutMessages);
				}
				else
				{
					CheckStruct(StructProperty->Struct, Element, ElementPath + TEXT("."), OutMessages, bOk);
				}
			};
			if (ArrayProperty)
			{
				FScriptArrayHelper Helper(ArrayProperty, ArrayProperty->ContainerPtrToValuePtr<void>(Instance));
				for (int32 i = 0; i < Helper.Num(); ++i)
				{
					Visit(Helper.GetRawPtr(i), FString::Printf(TEXT("%s[%d]"), *Path, i));
				}
			}
			else if (MapProperty)
			{
				// A string-keyed map (T-360): the key names the element, quoted because it may hold dots.
				FScriptMapHelper Helper(MapProperty, MapProperty->ContainerPtrToValuePtr<void>(Instance));
				for (FScriptMapHelper::FIterator Pair(Helper); Pair; ++Pair)
				{
					const void* Key = Helper.GetKeyPtr(Pair);
					const FString KeyText = CastField<FNameProperty>(MapProperty->KeyProp)
						? static_cast<const FName*>(Key)->ToString() : *static_cast<const FString*>(Key);
					Visit(Helper.GetValuePtr(Pair), FString::Printf(TEXT("%s[\"%s\"]"), *Path, *KeyText));
				}
			}
			else
			{
				Visit(Property->ContainerPtrToValuePtr<void>(Instance), Path);
			}
		}
	}
}

namespace Lithos
{
	FValueInputsRegistrar::FValueInputsRegistrar(const FValueInputsDecl& InDecl)
		: Decl(InDecl)
	{
		LithosValuePrivate::Declarations().Add(&Decl);
	}

	FValueInputsRegistrar::~FValueInputsRegistrar()
	{
		LithosValuePrivate::Declarations().Remove(&Decl);
	}

	bool GetValueInputs(const UStruct* Struct, FName Field, TArray<FName>& OutInputs)
	{
		OutInputs.Reset();
		for (const FValueInputsDecl* Decl : LithosValuePrivate::Declarations())
		{
			if (Field == Decl->Field && Struct == Decl->GetStruct())
			{
				TArray<FString> Parts;
				FString(Decl->InputsCsv).ParseIntoArray(Parts, TEXT(","));
				for (FString& Part : Parts)
				{
					Part.TrimStartAndEndInline();
					if (!Part.IsEmpty())
					{
						OutInputs.Add(FName(*Part));
					}
				}
				return OutInputs.Num() > 0;
			}
		}
		return false;
	}

	bool CheckDeclaredValueInputs(const UStruct* Struct, const void* Instance, TArray<FString>& OutMessages)
	{
		bool bOk = true;
		LithosValuePrivate::CheckStruct(Struct, Instance, FString(), OutMessages, bOk);
		return bOk;
	}

	bool CheckValueInput(const FLithosValue& Value, const FString& Field, const TArray<FName>& Allowed, TArray<FString>& OutMessages)
	{
		if (!Value.IsCurve())
		{
			return true;
		}
		if (Value.Input.IsNone())
		{
			OutMessages.Add(FString::Printf(TEXT("%s: a curve needs an \"Input\" (one of: %s)"), *Field, *FString::JoinBy(Allowed, TEXT(", "), [](const FName& Name) { return Name.ToString(); })));
			return false;
		}
		if (!Allowed.Contains(Value.Input))
		{
			OutMessages.Add(FString::Printf(TEXT("%s: input \"%s\" is not allowed here (allowed: %s)"), *Field, *Value.Input.ToString(), *FString::JoinBy(Allowed, TEXT(", "), [](const FName& Name) { return Name.ToString(); })));
			return false;
		}
		return true;
	}
}
