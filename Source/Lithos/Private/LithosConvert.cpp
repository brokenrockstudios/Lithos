// Copyright Broken Rock Studios LLC. All Rights Reserved.

#include "LithosConvert.h"

#include "Algo/AllOf.h"
#include "GameplayTagContainer.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "RockAssetRef.h"
#include "LithosTypeRegistrar.h"
#include "LithosValue.h"
#include "GameplayTagsManager.h"
#include "StructUtils/InstancedStruct.h"
#include "UObject/UnrealType.h"

namespace Lithos
{
	namespace LithosConvertPrivate {}
	using namespace LithosConvertPrivate;

	EMathStruct GetMathStruct(const UScriptStruct* Struct)
	{
		if (Struct == TBaseStructure<FVector>::Get())
		{
			return EMathStruct::Vector;
		}
		if (Struct == TBaseStructure<FRotator>::Get())
		{
			return EMathStruct::Rotator;
		}
		if (Struct == TBaseStructure<FLinearColor>::Get())
		{
			return EMathStruct::LinearColor;
		}
		if (Struct == TBaseStructure<FColor>::Get())
		{
			return EMathStruct::Color;
		}
		return EMathStruct::None;
	}

	bool ParseHexColor(const FString& Text, FColor& Out)
	{
		if ((Text.Len() != 6 && Text.Len() != 8) || !Algo::AllOf(Text, [](TCHAR Char) { return FChar::IsHexDigit(Char); }))
		{
			return false;
		}
		const uint32 Value = FParse::HexNumber(*Text);
		if (Text.Len() == 6)
		{
			Out = FColor((Value >> 16) & 0xFF, (Value >> 8) & 0xFF, Value & 0xFF, 255);
		}
		else
		{
			Out = FColor((Value >> 24) & 0xFF, (Value >> 16) & 0xFF, (Value >> 8) & 0xFF, Value & 0xFF);
		}
		return true;
	}

	FString ColorToHex(const FColor& Color)
	{
		return Color.A == 255 ? FString::Printf(TEXT("%02X%02X%02X"), Color.R, Color.G, Color.B)
			: FString::Printf(TEXT("%02X%02X%02X%02X"), Color.R, Color.G, Color.B, Color.A);
	}

	namespace LithosConvertPrivate
	{
		/** Empty in a game build, which has no property metadata: whatever a record needs at runtime must not depend on it alone. */
		FString MetaOf(const FProperty* Property, const TCHAR* Key)
		{
#if WITH_METADATA
			if (Property->HasMetaData(FName(Key)))
			{
				return Property->GetMetaData(FName(Key));
			}
#endif
			return FString();
		}

		/** "FMyStruct" for the struct MyStruct. */
		FString CppName(const UStruct* Struct)
		{
			return Struct ? Struct->GetPrefixCPP() + Struct->GetName() : FString();
		}

		bool IsInstancedStructProperty(const FProperty* Property)
		{
			const FStructProperty* StructProperty = CastField<FStructProperty>(Property);
			return StructProperty && StructProperty->Struct == FInstancedStruct::StaticStruct();
		}
	}

	bool IsInstancedList(const FProperty* Property)
	{
		const FArrayProperty* Array = CastField<FArrayProperty>(Property);
		return Array && IsInstancedStructProperty(Array->Inner);
	}

	const UScriptStruct* ResolveInstancedBase(const FProperty* List, FString& OutError)
	{
		const FString Name = MetaOf(List, TEXT("BaseStruct"));
		if (Name.IsEmpty())
		{
			return GetDeclaredListBase(List->GetOwnerStruct(), List->GetFName());
		}
		const UScriptStruct* Found = Name.Contains(TEXT("/")) ? FindObject<UScriptStruct>(nullptr, *Name) : UClass::TryFindTypeSlow<UScriptStruct>(Name);
		if (!Found)
		{
			OutError = FString::Printf(TEXT("%s: BaseStruct \"%s\" is not a known struct"), *List->GetName(), *Name);
		}
		return Found;
	}

	TArray<const UScriptStruct*> GetInstancedChoices(const UScriptStruct* Base)
	{
		TArray<const UScriptStruct*> Out;
		for (TObjectIterator<UScriptStruct> It; It; ++It)
		{
			FString IgnoredError;
			// A child that holds something a record cannot (a hard object pointer) is not offered: naming it in a record is an error,
			// but it does not stop the other children from being used.
			if (It->IsChildOf(Base) && ValidateStructType(*It, IgnoredError))
			{
				Out.Add(*It);
			}
		}
		Out.Sort([](const UScriptStruct& A, const UScriptStruct& B) { return A.GetName() < B.GetName(); });
		return Out;
	}

	FString InstancedTypeName(const UScriptStruct* Base, const UScriptStruct* Struct)
	{
		const FString Prefix = Base ? Base->GetName() + TEXT("_") : FString();
		FString Name = Struct->GetName();
		if (!Prefix.IsEmpty() && Name.Len() > Prefix.Len() && Name.StartsWith(Prefix))
		{
			Name.RightChopInline(Prefix.Len());
		}
		return Name;
	}

	const UScriptStruct* FindInstancedStruct(const UScriptStruct* Base, const FString& TypeName)
	{
		if (TypeName.IsEmpty())
		{
			return nullptr;
		}
		if (Base)
		{
			if (const UScriptStruct* Short = FindFirstObject<UScriptStruct>(*(Base->GetName() + TEXT("_") + TypeName), EFindFirstObjectOptions::NativeFirst))
			{
				return Short;
			}
		}
		return FindFirstObject<UScriptStruct>(*TypeName, EFindFirstObjectOptions::NativeFirst);
	}

	FString InstancedEntryName(const FRockJsonNode& Entry)
	{
		const FRockJsonNode* NameNode = Entry.IsObject() ? Entry.FindField(TEXT("Name")) : nullptr;
		return NameNode && NameNode->Type == FRockJsonNode::EType::String ? NameNode->String : FString();
	}

	namespace LithosConvertPrivate
	{
		bool ValidateProperty(const FProperty* Property, int32 Depth, FString& OutError)
		{
			if (Depth > MaxJsonDepth)
			{
				OutError = FString::Printf(TEXT("%s: nested too deep"), *Property->GetName());
				return false;
			}
			if (IsInstancedList(Property))
			{
				FString BaseError;
				const UScriptStruct* Base = ResolveInstancedBase(Property, BaseError);
				if (!BaseError.IsEmpty())
				{
					OutError = BaseError;
					return false;
				}
				if (!Base)
				{
					OutError = FString::Printf(TEXT("%s: a list of FInstancedStruct needs meta=(BaseStruct=...) naming the structs it allows, and LITHOS_LIST_BASE for game builds"), *Property->GetName());
					return false;
				}
				// The meta is all the editor needs, so a missing declaration would first show in a packaged game (T-1390).
				if (GetDeclaredListBase(Property->GetOwnerStruct(), Property->GetFName()) != Base)
				{
					OutError = FString::Printf(TEXT("%s: BaseStruct is not there in a game build; add LITHOS_LIST_BASE(%s, %s, %s) to the struct's .cpp"),
						*Property->GetName(), *CppName(Property->GetOwnerStruct()), *Property->GetName(), *CppName(Base));
					return false;
				}
				// The choices are checked one by one by GetInstancedChoices, which leaves out those a record cannot hold.
				return true;
			}
			if (IsInstancedStructProperty(Property))
			{
				OutError = FString::Printf(TEXT("%s: an FInstancedStruct is only allowed in a TArray with meta=(BaseStruct=...)"), *Property->GetName());
				return false;
			}
			if (CastField<FBoolProperty>(Property) || CastField<FNumericProperty>(Property) || CastField<FEnumProperty>(Property)
				|| CastField<FStrProperty>(Property) || CastField<FNameProperty>(Property))
			{
				return true;
			}
			if (const FArrayProperty* Array = CastField<FArrayProperty>(Property))
			{
				return ValidateProperty(Array->Inner, Depth + 1, OutError);
			}
			if (const FMapProperty* Map = CastField<FMapProperty>(Property))
			{
				// A JSON object's keys are strings, so only string-like keys (T-360).
				if (!CastField<FNameProperty>(Map->KeyProp) && !CastField<FStrProperty>(Map->KeyProp))
				{
					OutError = FString::Printf(TEXT("%s: a map's key must be an FName or an FString (a record writes a map as a JSON object), not a %s"),
						*Property->GetName(), *Map->KeyProp->GetClass()->GetName());
					return false;
				}
				if (IsInstancedStructProperty(Map->ValueProp))
				{
					OutError = FString::Printf(TEXT("%s: an FInstancedStruct is only allowed in a TArray with meta=(BaseStruct=...), not as a map value"), *Property->GetName());
					return false;
				}
				if (!ValidateProperty(Map->ValueProp, Depth + 1, OutError))
				{
					OutError = Property->GetName() + TEXT(" (map value): ") + OutError;
					return false;
				}
				return true;
			}
			if (const FStructProperty* StructProperty = CastField<FStructProperty>(Property))
			{
				if (StructProperty->Struct == TBaseStructure<FGameplayTag>::Get() || StructProperty->Struct == FRockAssetRef::StaticStruct()
					|| GetMathStruct(StructProperty->Struct) != EMathStruct::None)
				{
					return true;
				}
				for (TFieldIterator<FProperty> It(StructProperty->Struct); It; ++It)
				{
					if (!ValidateProperty(*It, Depth + 1, OutError))
					{
						return false;
					}
				}
				return true;
			}
			OutError = FString::Printf(TEXT("%s: a %s is not allowed in a record (text names tags and IDs, never assets or objects)"),
				*Property->GetName(), *Property->GetClass()->GetName());
			return false;
		}

		DEFINE_LOG_CATEGORY_STATIC(LogLithosAssetRef, Log, All);

		struct FConvertContext
		{
			const FString& Record;
			TArray<FLithosError>& Errors;
			const IAssetResolver* Resolver = nullptr;
			bool bOk = true;

			void Error(const FRockJsonNode& At, const FString& Path, const FString& Message)
			{
				FLithosError& Error = Errors.AddDefaulted_GetRef();
				Error.File = At.File.ToString();
				Error.Line = At.Line;
				Error.Record = Record;
				Error.Message = Path.IsEmpty() ? Message : Path + TEXT(": ") + Message;
				bOk = false;
			}
		};

		bool Expect(FConvertContext& Context, const FRockJsonNode& Node, const FString& Path, FRockJsonNode::EType Type)
		{
			if (Node.Type == Type)
			{
				return true;
			}
			Context.Error(Node, Path, FString::Printf(TEXT("expected %s, got %s"), FRockJsonNode::TypeName(Type), FRockJsonNode::TypeName(Node.Type)));
			return false;
		}

		/** @param SkipKey A key that is not a member (an instanced entry's "Type"). */
		void ConvertStruct(FConvertContext& Context, const FRockJsonNode& Node, const UScriptStruct* Struct, void* Data, const FString& Path, const TCHAR* SkipKey = nullptr);

		/** FLithosValue is "a number, or an object with one form key" (T-139), which reflection cannot express. */
		void ConvertValue(FConvertContext& Context, const FRockJsonNode& Node, FLithosValue& Out, const FString& Path)
		{
			if (Node.Type == FRockJsonNode::EType::Number)
			{
				Out.Constant = static_cast<float>(Node.Number);
				return;
			}
			if (!Expect(Context, Node, Path, FRockJsonNode::EType::Object))
			{
				return;
			}
			const int32 CurveIndex = Node.FindFieldIndex(TEXT("Curve"));
			if (CurveIndex == INDEX_NONE)
			{
				Context.Error(Node, Path, TEXT("expected a number or an object with a \"Curve\" (the only form so far)"));
				return;
			}
			for (int32 i = 0; i < Node.Keys.Num(); ++i)
			{
				const FString& Key = Node.Keys[i];
				const FString FieldPath = Path + TEXT(".") + Key;
				if (Key == TEXT("Curve"))
				{
					const FRockJsonNode& Curve = Node.Items[i];
					if (!Expect(Context, Curve, FieldPath, FRockJsonNode::EType::Array))
					{
						continue;
					}
					if (Curve.Items.IsEmpty())
					{
						Context.Error(Curve, FieldPath, TEXT("a curve needs at least one key"));
					}
					for (int32 k = 0; k < Curve.Items.Num(); ++k)
					{
						const FRockJsonNode& KeyNode = Curve.Items[k];
						const FString KeyPath = FString::Printf(TEXT("%s[%d]"), *FieldPath, k);
						if (!Expect(Context, KeyNode, KeyPath, FRockJsonNode::EType::Array))
						{
							continue;
						}
						if (KeyNode.Items.Num() != 2 || KeyNode.Items[0].Type != FRockJsonNode::EType::Number || KeyNode.Items[1].Type != FRockJsonNode::EType::Number)
						{
							Context.Error(KeyNode, KeyPath, TEXT("a key is [input, value], two numbers"));
							continue;
						}
						FLithosCurveKey& NewKey = Out.Keys.AddDefaulted_GetRef();
						NewKey.X = static_cast<float>(KeyNode.Items[0].Number);
						NewKey.Y = static_cast<float>(KeyNode.Items[1].Number);
						if (Out.Keys.Num() > 1 && NewKey.X <= Out.Keys[Out.Keys.Num() - 2].X)
						{
							Context.Error(KeyNode, KeyPath, TEXT("keys must be sorted by input, each larger than the one before"));
						}
					}
				}
				else if (Key == TEXT("Input"))
				{
					if (Expect(Context, Node.Items[i], FieldPath, FRockJsonNode::EType::String))
					{
						Out.Input = FName(*Node.Items[i].String);
					}
				}
				else if (Key == TEXT("Interpolation"))
				{
					if (Expect(Context, Node.Items[i], FieldPath, FRockJsonNode::EType::String))
					{
						const int64 Found = StaticEnum<ELithosCurveInterp>()->GetValueByNameString(Node.Items[i].String);
						if (Found == INDEX_NONE)
						{
							Context.Error(Node.Items[i], FieldPath, FString::Printf(TEXT("\"%s\" is not a value of ELithosCurveInterp (Linear, Constant)"), *Node.Items[i].String));
						}
						else
						{
							Out.Interpolation = static_cast<ELithosCurveInterp>(Found);
						}
					}
				}
				else
				{
					Context.Error(Node.Items[i], FieldPath, TEXT("unknown field (a value is a number or { \"Curve\", \"Input\", \"Interpolation\" })"));
				}
			}
		}

		/** A vector is `[X, Y, Z]`, a rotator `[Pitch, Yaw, Roll]` in degrees, a color "RRGGBB" or "RRGGBBAA" (sRGB; a linear color converts) (T-1018). */
		void ConvertMath(FConvertContext& Context, const FRockJsonNode& Node, EMathStruct Kind, void* Value, const FString& Path)
		{
			if (Kind == EMathStruct::Color || Kind == EMathStruct::LinearColor)
			{
				if (!Expect(Context, Node, Path, FRockJsonNode::EType::String))
				{
					return;
				}
				FColor Parsed;
				if (!ParseHexColor(Node.String, Parsed))
				{
					Context.Error(Node, Path, FString::Printf(TEXT("\"%s\" is not a color (expected \"RRGGBB\" or \"RRGGBBAA\", hex digits, no #)"), *Node.String));
				}
				else if (Kind == EMathStruct::Color)
				{
					*static_cast<FColor*>(Value) = Parsed;
				}
				else
				{
					*static_cast<FLinearColor*>(Value) = FLinearColor::FromSRGBColor(Parsed);
				}
				return;
			}
			if (!Expect(Context, Node, Path, FRockJsonNode::EType::Array))
			{
				return;
			}
			const TCHAR* Names = Kind == EMathStruct::Vector ? TEXT("[X, Y, Z]") : TEXT("[Pitch, Yaw, Roll]");
			bool bNumbers = Node.Items.Num() == 3;
			for (const FRockJsonNode& Item : Node.Items)
			{
				bNumbers &= Item.Type == FRockJsonNode::EType::Number;
			}
			if (!bNumbers)
			{
				Context.Error(Node, Path, FString::Printf(TEXT("expected three numbers %s"), Names));
				return;
			}
			if (Kind == EMathStruct::Vector)
			{
				*static_cast<FVector*>(Value) = FVector(Node.Items[0].Number, Node.Items[1].Number, Node.Items[2].Number);
			}
			else
			{
				*static_cast<FRotator*>(Value) = FRotator(Node.Items[0].Number, Node.Items[1].Number, Node.Items[2].Number);
			}
		}

		/** FRockAssetRef is a string (full path or `@Set.Alias`), resolved and class-checked here (T-783). MetaOwner holds the `RockAssetClass` meta (the array for an array's items). */
		void ConvertAssetRef(FConvertContext& Context, const FRockJsonNode& Node, FRockAssetRef& Out, const FString& Path, const FProperty* MetaOwner)
		{
			if (!Expect(Context, Node, Path, FRockJsonNode::EType::String))
			{
				return;
			}
			FAssetRefConstraint Constraint;
			Constraint.bInferKind = !WITH_METADATA;
			const FString ClassName = MetaOf(MetaOwner, TEXT("RockAssetClass"));
			if (!ClassName.IsEmpty())
			{
				Constraint.RequiredClass = FindAssetClass(ClassName);
				if (!Constraint.RequiredClass)
				{
					Context.Error(Node, Path, FString::Printf(TEXT("the field's RockAssetClass \"%s\" is not a known class"), *ClassName));
					return;
				}
				Constraint.bAsClass = MetaOf(MetaOwner, TEXT("RockAssetAsClass")).ToBool();
			}
			FAssetRefResult Result;
			FString Error;
			if (!ResolveAssetRef(Context.Resolver, Node.String, Constraint, Out, Result, Error))
			{
				Context.Error(Node, Path, Error);
				return;
			}
			if (Result.bRaw)
			{
				UE_LOG(LogLithosAssetRef, Warning, TEXT("%s(%d): %s: %s is in /Game/RAW (experiment, promote before release)"),
					*Node.File.ToString(), Node.Line, *Context.Record, *Out.Path.ToString());
			}
		}

		/** A list of `{ "Type": "Sound", ...fields }`, at most one entry per struct (T-985). */
		void ConvertInstancedList(FConvertContext& Context, const FRockJsonNode& Node, const FArrayProperty* Array, void* Value, const FString& Path)
		{
			if (!Expect(Context, Node, Path, FRockJsonNode::EType::Array))
			{
				return;
			}
			FString BaseError;
			const UScriptStruct* Base = ResolveInstancedBase(Array, BaseError);
			if (!BaseError.IsEmpty())
			{
				Context.Error(Node, Path, BaseError);
				return;
			}
			FScriptArrayHelper Helper(Array, Value);
			Helper.Resize(Node.Items.Num());
			TSet<TPair<const UScriptStruct*, FString>> Seen;
			for (int32 i = 0; i < Node.Items.Num(); ++i)
			{
				const FRockJsonNode& Entry = Node.Items[i];
				const FString EntryPath = FString::Printf(TEXT("%s[%d]"), *Path, i);
				if (!Expect(Context, Entry, EntryPath, FRockJsonNode::EType::Object))
				{
					continue;
				}
				if (const FRockJsonNode* Remove = Entry.FindField(TEXT("$remove")))
				{
					Context.Error(*Remove, EntryPath + TEXT(".$remove"), TEXT("nothing to remove: the parent record has no entry of this type"));
					continue;
				}
				const FRockJsonNode* TypeNode = Entry.FindField(TEXT("Type"));
				if (!TypeNode || TypeNode->Type != FRockJsonNode::EType::String)
				{
					Context.Error(Entry, EntryPath, TEXT("an entry needs a \"Type\" (the struct name, for example \"Sound\")"));
					continue;
				}
				const UScriptStruct* Struct = FindInstancedStruct(Base, TypeNode->String);
				if (!Struct)
				{
					Context.Error(*TypeNode, EntryPath + TEXT(".Type"), FString::Printf(TEXT("unknown struct \"%s\""), *TypeNode->String));
					continue;
				}
				if (Base)
				{
					if (!Struct->IsChildOf(Base))
					{
						Context.Error(*TypeNode, EntryPath + TEXT(".Type"), FString::Printf(TEXT("%s is not a %s, so this list does not allow it"), *Struct->GetName(), *Base->GetName()));
						continue;
					}
				}
				// Keeps out a child of the base that holds what a record cannot.
				FString StructError;
				if (!ValidateStructType(Struct, StructError))
				{
					Context.Error(*TypeNode, EntryPath + TEXT(".Type"), StructError);
					continue;
				}
				bool bAlready = false;
				const FString EntryName = InstancedEntryName(Entry);
				Seen.Add(TPair<const UScriptStruct*, FString>(Struct, EntryName), &bAlready);
				if (bAlready)
				{
					Context.Error(*TypeNode, EntryPath + TEXT(".Type"), EntryName.IsEmpty()
						? FString::Printf(TEXT("a list holds one %s at most; this is a second (give each a \"Name\" to keep several)"), *InstancedTypeName(Base, Struct))
						: FString::Printf(TEXT("a list holds one %s named \"%s\" at most; this is a second"), *InstancedTypeName(Base, Struct), *EntryName));
					continue;
				}
				FInstancedStruct& Instance = *reinterpret_cast<FInstancedStruct*>(Helper.GetRawPtr(i));
				Instance.InitializeAs(Struct);
				ConvertStruct(Context, Entry, Struct, Instance.GetMutableMemory(), EntryPath, TEXT("Type"));
			}
		}

		void ConvertProperty(FConvertContext& Context, const FProperty* Property, void* Value, const FRockJsonNode& Node, const FString& Path, const FProperty* MetaOwner);

		/**
		 * A string-keyed map is a JSON object, key to value (T-360). FName and FString keys compare without case, so two keys that differ
		 * only in case are an error naming the first. A null value that is still here after the merge removed nothing (no parent key).
		 */
		void ConvertMap(FConvertContext& Context, const FRockJsonNode& Node, const FMapProperty* Map, void* Value, const FString& Path, const FProperty* MetaOwner)
		{
			if (!Expect(Context, Node, Path, FRockJsonNode::EType::Object))
			{
				return;
			}
			FScriptMapHelper Helper(Map, Value);
			Helper.EmptyValues(Node.Keys.Num());
			TMap<FString, int32> Seen; // FString keys hash and compare without case, as FName and the engine's FString map keys do
			for (int32 i = 0; i < Node.Keys.Num(); ++i)
			{
				const FString& Key = Node.Keys[i];
				const FRockJsonNode& Item = Node.Items[i];
				const FString EntryPath = FString::Printf(TEXT("%s[\"%s\"]"), *Path, *Key);
				if (Key.IsEmpty())
				{
					Context.Error(Item, EntryPath, TEXT("a map key must not be empty"));
					continue;
				}
				if (const int32* First = Seen.Find(Key))
				{
					const FRockJsonNode& Earlier = Node.Items[*First];
					Context.Error(Item, EntryPath, FString::Printf(TEXT("same key as \"%s\" (%s line %d): map keys ignore case"),
						*Node.Keys[*First], *FPaths::GetCleanFilename(Earlier.File.ToString()), Earlier.Line));
					continue;
				}
				Seen.Add(Key, i);
				if (Item.Type == FRockJsonNode::EType::Null)
				{
					Context.Error(Item, EntryPath, TEXT("null removes a key of the parent record, and the parent has none of this name"));
					continue;
				}
				const int32 Index = Helper.AddDefaultValue_Invalid_NeedsRehash();
				void* KeyPtr = Helper.GetKeyPtr(Index);
				if (const FNameProperty* NameKey = CastField<FNameProperty>(Map->KeyProp))
				{
					NameKey->SetPropertyValue(KeyPtr, FName(*Key));
				}
				else
				{
					CastFieldChecked<FStrProperty>(Map->KeyProp)->SetPropertyValue(KeyPtr, Key);
				}
				ConvertProperty(Context, Map->ValueProp, Helper.GetValuePtr(Index), Item, EntryPath, MetaOwner);
			}
			Helper.Rehash();
		}

		void ConvertProperty(FConvertContext& Context, const FProperty* Property, void* Value, const FRockJsonNode& Node, const FString& Path, const FProperty* MetaOwner)
		{
			if (IsInstancedList(Property))
			{
				ConvertInstancedList(Context, Node, CastFieldChecked<FArrayProperty>(Property), Value, Path);
			}
			else if (const FBoolProperty* Bool = CastField<FBoolProperty>(Property))
			{
				if (Expect(Context, Node, Path, FRockJsonNode::EType::Bool))
				{
					Bool->SetPropertyValue(Value, Node.bBool);
				}
			}
			else if (const FEnumProperty* Enum = CastField<FEnumProperty>(Property))
			{
				if (Expect(Context, Node, Path, FRockJsonNode::EType::String))
				{
					const int64 Found = Enum->GetEnum()->GetValueByNameString(Node.String);
					if (Found == INDEX_NONE)
					{
						Context.Error(Node, Path, FString::Printf(TEXT("\"%s\" is not a value of %s"), *Node.String, *Enum->GetEnum()->GetName()));
					}
					else
					{
						Enum->GetUnderlyingProperty()->SetIntPropertyValue(Value, Found);
					}
				}
			}
			else if (const FNumericProperty* Numeric = CastField<FNumericProperty>(Property))
			{
				if (const UEnum* ByteEnum = Numeric->GetIntPropertyEnum())
				{
					if (Expect(Context, Node, Path, FRockJsonNode::EType::String))
					{
						const int64 Found = ByteEnum->GetValueByNameString(Node.String);
						if (Found == INDEX_NONE)
						{
							Context.Error(Node, Path, FString::Printf(TEXT("\"%s\" is not a value of %s"), *Node.String, *ByteEnum->GetName()));
						}
						else
						{
							Numeric->SetIntPropertyValue(Value, Found);
						}
					}
				}
				else if (!Expect(Context, Node, Path, FRockJsonNode::EType::Number))
				{
				}
				else if (Numeric->IsFloatingPoint())
				{
					Numeric->SetFloatingPointPropertyValue(Value, Node.Number);
				}
				else
				{
					const int64 AsInt = static_cast<int64>(Node.Number);
					if (static_cast<double>(AsInt) != Node.Number)
					{
						Context.Error(Node, Path, FString::Printf(TEXT("expected a whole number, got %g"), Node.Number));
						return;
					}
					Numeric->SetIntPropertyValue(Value, AsInt);
					if (Numeric->GetSignedIntPropertyValue(Value) != AsInt && static_cast<int64>(Numeric->GetUnsignedIntPropertyValue(Value)) != AsInt)
					{
						Context.Error(Node, Path, FString::Printf(TEXT("%g does not fit a %s"), Node.Number, *Property->GetClass()->GetName()));
					}
				}
			}
			else if (const FStrProperty* String = CastField<FStrProperty>(Property))
			{
				if (Expect(Context, Node, Path, FRockJsonNode::EType::String))
				{
					String->SetPropertyValue(Value, Node.String);
				}
			}
			else if (const FNameProperty* Name = CastField<FNameProperty>(Property))
			{
				if (Expect(Context, Node, Path, FRockJsonNode::EType::String))
				{
					Name->SetPropertyValue(Value, FName(*Node.String));
				}
			}
			else if (const FArrayProperty* Array = CastField<FArrayProperty>(Property))
			{
				if (Expect(Context, Node, Path, FRockJsonNode::EType::Array))
				{
					FScriptArrayHelper Helper(Array, Value);
					Helper.Resize(Node.Items.Num());
					for (int32 i = 0; i < Node.Items.Num(); ++i)
					{
						ConvertProperty(Context, Array->Inner, Helper.GetRawPtr(i), Node.Items[i], FString::Printf(TEXT("%s[%d]"), *Path, i), MetaOwner);
					}
				}
			}
			else if (const FMapProperty* Map = CastField<FMapProperty>(Property))
			{
				ConvertMap(Context, Node, Map, Value, Path, MetaOwner);
			}
			else if (const FStructProperty* StructProperty = CastField<FStructProperty>(Property))
			{
				if (StructProperty->Struct == TBaseStructure<FGameplayTag>::Get())
				{
					if (Expect(Context, Node, Path, FRockJsonNode::EType::String))
					{
						FGameplayTag Tag;
						if (!Node.String.IsEmpty())
						{
							Tag = UGameplayTagsManager::Get().RequestGameplayTag(FName(*Node.String), false);
							if (!Tag.IsValid())
							{
								Context.Error(Node, Path, FString::Printf(TEXT("unknown gameplay tag \"%s\""), *Node.String));
								return;
							}
						}
						*static_cast<FGameplayTag*>(Value) = Tag;
					}
				}
				else if (StructProperty->Struct == FRockAssetRef::StaticStruct())
				{
					ConvertAssetRef(Context, Node, *static_cast<FRockAssetRef*>(Value), Path, MetaOwner);
				}
				else if (GetMathStruct(StructProperty->Struct) != EMathStruct::None)
				{
					ConvertMath(Context, Node, GetMathStruct(StructProperty->Struct), Value, Path);
				}
				else if (StructProperty->Struct == FLithosValue::StaticStruct())
				{
					ConvertValue(Context, Node, *static_cast<FLithosValue*>(Value), Path);
				}
				else
				{
					ConvertStruct(Context, Node, StructProperty->Struct, Value, Path);
				}
			}
			else
			{
				Context.Error(Node, Path, TEXT("unsupported property type"));
			}
		}

		/** Property was found by Key, ignoring case. Where names keep their case, a wrong one is refused; a game build cannot tell (`states` may print for `States`, T-1390). */
		bool IsFieldNamed(const FProperty& Property, const FString& Key)
		{
#if WITH_CASE_PRESERVING_NAME
			return Property.GetName().Equals(Key, ESearchCase::CaseSensitive);
#else
			return true;
#endif
		}

		void ConvertStruct(FConvertContext& Context, const FRockJsonNode& Node, const UScriptStruct* Struct, void* Data, const FString& Path, const TCHAR* SkipKey)
		{
			if (!Expect(Context, Node, Path, FRockJsonNode::EType::Object))
			{
				return;
			}
			for (int32 i = 0; i < Node.Keys.Num(); ++i)
			{
				const FString& Key = Node.Keys[i];
				if (SkipKey && Key == SkipKey)
				{
					continue;
				}
				const FString FieldPath = Path.IsEmpty() ? Key : Path + TEXT(".") + Key;
				const FProperty* Property = Struct->FindPropertyByName(FName(*Key, FNAME_Find));
				if (!Property || !IsFieldNamed(*Property, Key))
				{
					FString Hint;
					if (Property)
					{
						Hint = FString::Printf(TEXT(" (field names are case sensitive; did you mean \"%s\"?)"), *Property->GetName());
					}
					Context.Error(Node.Items[i], FieldPath, FString::Printf(TEXT("unknown field%s"), *Hint));
					continue;
				}
				ConvertProperty(Context, Property, Property->ContainerPtrToValuePtr<void>(Data), Node.Items[i], FieldPath, Property);
			}
		}
	}

	bool ValidateStructType(const UScriptStruct* Struct, FString& OutError)
	{
		if (!Struct)
		{
			OutError = TEXT("no struct given");
			return false;
		}
		for (TFieldIterator<FProperty> It(Struct); It; ++It)
		{
			if (!ValidateProperty(*It, 0, OutError))
			{
				OutError = Struct->GetName() + TEXT(".") + OutError;
				return false;
			}
		}
		return true;
	}

	namespace LithosConvertPrivate
	{
		bool IsPlainStruct(const FStructProperty* Property)
		{
			const UScriptStruct* Struct = Property->Struct;
			return Struct != TBaseStructure<FGameplayTag>::Get() && Struct != FRockAssetRef::StaticStruct() && Struct != FLithosValue::StaticStruct()
				&& GetMathStruct(Struct) == EMathStruct::None;
		}

		/** The merged JSON of the record the entry's "Base" names; false when there is no resolver, no Base, or the resolver reported a problem. */
		bool TakeEntryBase(const UScriptStruct* Struct, const FRockJsonNode& Entry, const FBaseLayerResolver* Resolver, FRockJsonNode& OutLayer)
		{
			const FRockJsonNode* BaseNode = Resolver ? Entry.FindField(KeyEntryBase) : nullptr;
			return BaseNode && (*Resolver)(Struct, *BaseNode, OutLayer) && OutLayer.IsObject();
		}

		/** True when Node, an object of Struct, names a base record. A struct with a member called Base of its own keeps it. */
		bool HasBaseKey(const UScriptStruct* Struct, const FRockJsonNode& Node)
		{
			return Struct && Node.IsObject() && Node.FindField(KeyEntryBase) && !Struct->FindPropertyByName(FName(KeyEntryBase));
		}

		/** MergeRecordJson for a nested object: with a resolver, a `Base` in Over goes under Base (the parent's object), then Over's own fields on top. */
		void MergeLayered(const UScriptStruct* Struct, FRockJsonNode& Base, const FRockJsonNode& Over, const FBaseLayerResolver* Resolver);

		/** Parent entry and child entry of one type: the child's fields win, nested lists merge the same way. With a resolver, a child entry's Base goes under the parent entry. */
		void MergeInstancedList(const UScriptStruct* Base, FRockJsonNode& Parent, const FRockJsonNode& Child, const FBaseLayerResolver* Resolver)
		{
			TSet<int32> Touched;
			for (const FRockJsonNode& Entry : Child.Items)
			{
				const FRockJsonNode* TypeNode = Entry.IsObject() ? Entry.FindField(TEXT("Type")) : nullptr;
				const UScriptStruct* Struct = TypeNode && TypeNode->Type == FRockJsonNode::EType::String ? FindInstancedStruct(Base, TypeNode->String) : nullptr;
				int32 Match = INDEX_NONE;
				for (int32 p = 0; Struct && p < Parent.Items.Num(); ++p)
				{
					const FRockJsonNode* ParentType = Parent.Items[p].IsObject() ? Parent.Items[p].FindField(TEXT("Type")) : nullptr;
					if (ParentType && FindInstancedStruct(Base, ParentType->String) == Struct && InstancedEntryName(Parent.Items[p]) == InstancedEntryName(Entry) && !Touched.Contains(p))
					{
						Match = p;
						break;
					}
				}
				if (Match == INDEX_NONE)
				{
					// A new type, or one the converter will report (unknown, a second of the same type, a $remove with nothing to remove).
					Parent.Items.Add(Entry);
					continue;
				}
				Touched.Add(Match);
				const FRockJsonNode* Remove = Entry.FindField(TEXT("$remove"));
				if (Remove && Remove->Type == FRockJsonNode::EType::Bool && Remove->bBool)
				{
					Parent.Items[Match].Type = FRockJsonNode::EType::Null; // dropped below, once the indices are done
					continue;
				}
				FRockJsonNode Layer = Entry;
				if (Remove)
				{
					const int32 At = Layer.FindFieldIndex(TEXT("$remove"));
					Layer.Keys.RemoveAt(At);
					Layer.Items.RemoveAt(At);
					Layer.KeyBegins.Reset();
				}
				MergeLayered(Struct, Parent.Items[Match], Layer, Resolver);
			}
			Parent.Items.RemoveAll([](const FRockJsonNode& Item) { return Item.Type == FRockJsonNode::EType::Null; });
		}

		/** The struct of a map's values when it is a plain struct (merged field by field, may carry Base), else null. */
		const UScriptStruct* PlainMapValueStruct(const FMapProperty* Map)
		{
			const FStructProperty* ValueStruct = CastField<FStructProperty>(Map->ValueProp);
			return ValueStruct && IsPlainStruct(ValueStruct) ? ValueStruct->Struct : nullptr;
		}

		/**
		 * A map member merges per key (T-360): a child's key is added or merged over the parent's (field by field for struct values, as
		 * members merge), `"Key": null` removes the parent's key. A null with no parent key to remove is kept for the converter to report.
		 */
		void MergeMap(const FMapProperty* Map, FRockJsonNode& Base, const FRockJsonNode& Over, const FBaseLayerResolver* Resolver)
		{
			if (!Base.IsObject() || !Over.IsObject())
			{
				MergeJson(Base, Over); // the converter reports a value that is not an object
				return;
			}
			const UScriptStruct* ValueStruct = PlainMapValueStruct(Map);
			for (int32 i = 0; i < Over.Keys.Num(); ++i)
			{
				const FString& Key = Over.Keys[i];
				const FRockJsonNode& Item = Over.Items[i];
				const int32 Existing = Base.FindFieldIndex(Key);
				if (Existing == INDEX_NONE)
				{
					Base.Keys.Add(Key);
					Base.Items.Add(Item);
					Base.KeyBegins.Reset();
				}
				else if (Item.Type == FRockJsonNode::EType::Null)
				{
					Base.RemoveField(Key);
				}
				else if (ValueStruct)
				{
					MergeLayered(ValueStruct, Base.Items[Existing], Item, Resolver);
				}
				else
				{
					MergeJson(Base.Items[Existing], Item);
				}
			}
		}
	}

	void MergeRecordJson(const UScriptStruct* Struct, FRockJsonNode& Base, const FRockJsonNode& Over, const FBaseLayerResolver* Resolver)
	{
		if (!Struct || !Base.IsObject() || !Over.IsObject())
		{
			MergeJson(Base, Over);
			return;
		}
		for (int32 i = 0; i < Over.Keys.Num(); ++i)
		{
			const int32 Existing = Base.FindFieldIndex(Over.Keys[i]);
			const FProperty* Property = Struct->FindPropertyByName(FName(*Over.Keys[i], FNAME_Find));
			if (Existing == INDEX_NONE)
			{
				Base.Keys.Add(Over.Keys[i]);
				Base.Items.Add(Over.Items[i]);
				Base.KeyBegins.Reset();
			}
			else if (Property && IsInstancedList(Property) && Base.Items[Existing].Type == FRockJsonNode::EType::Array && Over.Items[i].Type == FRockJsonNode::EType::Array)
			{
				FString Ignored;
				MergeInstancedList(ResolveInstancedBase(Property, Ignored), Base.Items[Existing], Over.Items[i], Resolver);
			}
			else if (const FMapProperty* Map = CastField<FMapProperty>(Property))
			{
				MergeMap(Map, Base.Items[Existing], Over.Items[i], Resolver);
			}
			else if (const FStructProperty* StructProperty = CastField<FStructProperty>(Property); StructProperty && IsPlainStruct(StructProperty))
			{
				MergeLayered(StructProperty->Struct, Base.Items[Existing], Over.Items[i], Resolver);
			}
			else
			{
				MergeJson(Base.Items[Existing], Over.Items[i]);
			}
		}
	}

	const TCHAR* const KeyEntryBase = TEXT("Base");

	namespace LithosConvertPrivate
	{
		void MergeLayered(const UScriptStruct* Struct, FRockJsonNode& Base, const FRockJsonNode& Over, const FBaseLayerResolver* Resolver)
		{
			if (!Resolver || !HasBaseKey(Struct, Over))
			{
				MergeRecordJson(Struct, Base, Over, Resolver);
				return;
			}
			// Base record, then the parent's object, then this object's own fields. Dropped from the layer either way so a failed base is reported once.
			FRockJsonNode Layer = Over;
			FRockJsonNode BaseLayer;
			const bool bFound = TakeEntryBase(Struct, Over, Resolver, BaseLayer);
			Layer.RemoveField(KeyEntryBase);
			if (bFound)
			{
				if (Base.IsObject())
				{
					MergeRecordJson(Struct, BaseLayer, Base, Resolver);
				}
				Base = MoveTemp(BaseLayer);
			}
			MergeRecordJson(Struct, Base, Layer, Resolver);
		}

		void ExpandBases(const UScriptStruct* Struct, FRockJsonNode& Node, const FBaseLayerResolver& Resolver, bool bNested)
		{
			if (!Struct || !Node.IsObject())
			{
				return;
			}
			if (bNested && HasBaseKey(Struct, Node))
			{
				FRockJsonNode BaseLayer;
				FRockJsonNode Own = Node;
				Own.RemoveField(KeyEntryBase);
				if (TakeEntryBase(Struct, Node, &Resolver, BaseLayer))
				{
					MergeRecordJson(Struct, BaseLayer, Own, &Resolver);
					Node = MoveTemp(BaseLayer);
				}
				else
				{
					Node = MoveTemp(Own);
				}
			}
			for (int32 i = 0; i < Node.Keys.Num(); ++i)
			{
				const FProperty* Property = Struct->FindPropertyByName(FName(*Node.Keys[i], FNAME_Find));
				if (Property && IsInstancedList(Property))
				{
					if (Node.Items[i].Type != FRockJsonNode::EType::Array)
					{
						continue;
					}
					FString Ignored;
					const UScriptStruct* ListBase = ResolveInstancedBase(Property, Ignored);
					for (FRockJsonNode& Entry : Node.Items[i].Items)
					{
						const FRockJsonNode* TypeNode = Entry.IsObject() ? Entry.FindField(TEXT("Type")) : nullptr;
						const UScriptStruct* EntryStruct = TypeNode && TypeNode->Type == FRockJsonNode::EType::String ? FindInstancedStruct(ListBase, TypeNode->String) : nullptr;
						ExpandBases(EntryStruct, Entry, Resolver, true); // an unknown Type is left for the converter to report
					}
				}
				else if (const FMapProperty* Map = CastField<FMapProperty>(Property))
				{
					const UScriptStruct* ValueStruct = PlainMapValueStruct(Map);
					for (int32 v = 0; ValueStruct && Node.Items[i].IsObject() && v < Node.Items[i].Items.Num(); ++v)
					{
						ExpandBases(ValueStruct, Node.Items[i].Items[v], Resolver, true);
					}
				}
				else if (const FStructProperty* StructProperty = CastField<FStructProperty>(Property); StructProperty && IsPlainStruct(StructProperty))
				{
					ExpandBases(StructProperty->Struct, Node.Items[i], Resolver, true);
				}
			}
		}
	}

	void ExpandEntryBases(const UScriptStruct* Struct, FRockJsonNode& Node, const FBaseLayerResolver& Resolver)
	{
		LithosConvertPrivate::ExpandBases(Struct, Node, Resolver, false);
	}

	bool ConvertNodeToStruct(const FRockJsonNode& Node, const UScriptStruct* Struct, void* Data, const FString& Record, TArray<FLithosError>& OutErrors, const IAssetResolver* Resolver)
	{
		FConvertContext Context{ Record, OutErrors, Resolver };
		ConvertStruct(Context, Node, Struct, Data, FString());
		return Context.bOk;
	}
}
