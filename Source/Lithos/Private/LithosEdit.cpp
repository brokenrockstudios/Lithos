// Copyright Broken Rock Studios LLC. All Rights Reserved.

#include "LithosEdit.h"

#include "GameplayTagContainer.h"
#include "RockAssetRef.h"
#include "LithosConvert.h"
#include "LithosJsonBuild.h"
#include "LithosRegistry.h"
#include "LithosValue.h"
#include "StructUtils/InstancedStruct.h"
#include "UObject/UnrealType.h"

namespace Lithos
{
	namespace LithosEditPrivate {}
	using namespace LithosEditPrivate;

	namespace LithosEditPrivate
	{
		using EType = FRockJsonNode::EType;

		/** The shortest decimal that reads back as the same float, as a double (0.1f -> 0.1). */
		double ShortestFloat(float Value)
		{
			for (int32 Precision = 1; Precision <= 9; ++Precision)
			{
				ANSICHAR Buffer[32];
				FCStringAnsi::Snprintf(Buffer, UE_ARRAY_COUNT(Buffer), "%.*g", Precision, static_cast<double>(Value));
				const double Candidate = FCStringAnsi::Atod(Buffer);
				if (static_cast<float>(Candidate) == Value)
				{
					return Candidate;
				}
			}
			return Value;
		}

		FString QuoteText(const FString& In)
		{
			FString Out = TEXT("\"");
			for (const TCHAR C : In)
			{
				switch (C)
				{
				case TEXT('"'): Out += TEXT("\\\""); break;
				case TEXT('\\'): Out += TEXT("\\\\"); break;
				case TEXT('\n'): Out += TEXT("\\n"); break;
				case TEXT('\r'): Out += TEXT("\\r"); break;
				case TEXT('\t'): Out += TEXT("\\t"); break;
				default: Out.AppendChar(C); break;
				}
			}
			return Out + TEXT("\"");
		}

		FRockJsonNode PropertyToNode(const FProperty* Property, const void* Value);

		FRockJsonNode StructFieldsToNode(const UScriptStruct* Struct, const void* Data)
		{
			FRockJsonNode Object = MakeNode(EType::Object);
			for (TFieldIterator<FProperty> It(Struct); It; ++It)
			{
				AddField(Object, It->GetName(), PropertyToNode(*It, It->ContainerPtrToValuePtr<void>(Data)));
			}
			return Object;
		}

		FRockJsonNode ValueToNode(const FLithosValue& Value)
		{
			if (!Value.IsCurve())
			{
				return MakeNumber(ShortestFloat(Value.Constant));
			}
			FRockJsonNode Object = MakeNode(EType::Object);
			FRockJsonNode Curve = MakeNode(EType::Array);
			for (const FLithosCurveKey& Key : Value.Keys)
			{
				FRockJsonNode Pair = MakeNode(EType::Array);
				Pair.Items.Add(MakeNumber(ShortestFloat(Key.X)));
				Pair.Items.Add(MakeNumber(ShortestFloat(Key.Y)));
				Curve.Items.Add(MoveTemp(Pair));
			}
			AddField(Object, TEXT("Curve"), MoveTemp(Curve));
			if (!Value.Input.IsNone())
			{
				AddField(Object, TEXT("Input"), MakeString(Value.Input.ToString()));
			}
			if (Value.Interpolation != ELithosCurveInterp::Linear)
			{
				AddField(Object, TEXT("Interpolation"), MakeString(StaticEnum<ELithosCurveInterp>()->GetNameStringByValue(static_cast<int64>(Value.Interpolation))));
			}
			return Object;
		}

		FRockJsonNode PropertyToNode(const FProperty* Property, const void* Value)
		{
			if (const FBoolProperty* Bool = CastField<FBoolProperty>(Property))
			{
				FRockJsonNode Node = MakeNode(EType::Bool);
				Node.bBool = Bool->GetPropertyValue(Value);
				return Node;
			}
			if (const FEnumProperty* Enum = CastField<FEnumProperty>(Property))
			{
				return MakeString(Enum->GetEnum()->GetNameStringByValue(Enum->GetUnderlyingProperty()->GetSignedIntPropertyValue(Value)));
			}
			if (const FNumericProperty* Numeric = CastField<FNumericProperty>(Property))
			{
				if (const UEnum* ByteEnum = Numeric->GetIntPropertyEnum())
				{
					return MakeString(ByteEnum->GetNameStringByValue(Numeric->GetSignedIntPropertyValue(Value)));
				}
				if (CastField<FFloatProperty>(Property))
				{
					return MakeNumber(ShortestFloat(static_cast<float>(Numeric->GetFloatingPointPropertyValue(Value))));
				}
				if (Numeric->IsFloatingPoint())
				{
					return MakeNumber(Numeric->GetFloatingPointPropertyValue(Value));
				}
				return MakeNumber(static_cast<double>(Numeric->GetSignedIntPropertyValue(Value)));
			}
			if (const FStrProperty* String = CastField<FStrProperty>(Property))
			{
				return MakeString(String->GetPropertyValue(Value));
			}
			if (const FNameProperty* Name = CastField<FNameProperty>(Property))
			{
				return MakeString(Name->GetPropertyValue(Value).ToString());
			}
			if (const FArrayProperty* Array = CastField<FArrayProperty>(Property))
			{
				FRockJsonNode Node = MakeNode(EType::Array);
				FScriptArrayHelper Helper(Array, Value);
				if (IsInstancedList(Array))
				{
					FString Ignored;
					const UScriptStruct* Base = ResolveInstancedBase(Array, Ignored);
					for (int32 i = 0; i < Helper.Num(); ++i)
					{
						const FInstancedStruct& Instance = *reinterpret_cast<const FInstancedStruct*>(Helper.GetRawPtr(i));
						if (!Instance.IsValid())
						{
							continue;
						}
						FRockJsonNode Entry = MakeNode(EType::Object);
						AddField(Entry, TEXT("Type"), MakeString(InstancedTypeName(Base, Instance.GetScriptStruct())));
						const FRockJsonNode Fields = StructFieldsToNode(Instance.GetScriptStruct(), Instance.GetMemory());
						for (int32 f = 0; f < Fields.Keys.Num(); ++f)
						{
							AddField(Entry, Fields.Keys[f], Fields.Items[f]);
						}
						Node.Items.Add(MoveTemp(Entry));
					}
					return Node;
				}
				for (int32 i = 0; i < Helper.Num(); ++i)
				{
					Node.Items.Add(PropertyToNode(Array->Inner, Helper.GetRawPtr(i)));
				}
				return Node;
			}
			if (const FMapProperty* Map = CastField<FMapProperty>(Property))
			{
				// A string-keyed map (T-360) is an object, key to value, in the map's order.
				FRockJsonNode Node = MakeNode(EType::Object);
				FScriptMapHelper Helper(Map, Value);
				for (FScriptMapHelper::FIterator It(Helper); It; ++It)
				{
					const void* Key = Helper.GetKeyPtr(It);
					const FString KeyText = CastField<FNameProperty>(Map->KeyProp) ? static_cast<const FName*>(Key)->ToString() : *static_cast<const FString*>(Key);
					AddField(Node, KeyText, PropertyToNode(Map->ValueProp, Helper.GetValuePtr(It)));
				}
				return Node;
			}
			if (const FStructProperty* StructProperty = CastField<FStructProperty>(Property))
			{
				if (StructProperty->Struct == TBaseStructure<FGameplayTag>::Get())
				{
					const FGameplayTag& Tag = *static_cast<const FGameplayTag*>(Value);
					return MakeString(Tag.IsValid() ? Tag.GetTagName().ToString() : FString());
				}
				if (StructProperty->Struct == FRockAssetRef::StaticStruct())
				{
					return MakeString(static_cast<const FRockAssetRef*>(Value)->Source);
				}
				switch (GetMathStruct(StructProperty->Struct))
				{
				case EMathStruct::Vector:
				{
					const FVector& Vector = *static_cast<const FVector*>(Value);
					FRockJsonNode Node = MakeNode(EType::Array);
					Node.Items = { MakeNumber(Vector.X), MakeNumber(Vector.Y), MakeNumber(Vector.Z) };
					return Node;
				}
				case EMathStruct::Rotator:
				{
					const FRotator& Rotator = *static_cast<const FRotator*>(Value);
					FRockJsonNode Node = MakeNode(EType::Array);
					Node.Items = { MakeNumber(Rotator.Pitch), MakeNumber(Rotator.Yaw), MakeNumber(Rotator.Roll) };
					return Node;
				}
				case EMathStruct::LinearColor:
					return MakeString(ColorToHex(static_cast<const FLinearColor*>(Value)->ToFColorSRGB()));
				case EMathStruct::Color:
					return MakeString(ColorToHex(*static_cast<const FColor*>(Value)));
				default:
					break;
				}
				if (StructProperty->Struct == FLithosValue::StaticStruct())
				{
					return ValueToNode(*static_cast<const FLithosValue*>(Value));
				}
				return StructFieldsToNode(StructProperty->Struct, Value);
			}
			return MakeNode(EType::Null);
		}

		/** What an object in the record tree is, where a save depends on it: a struct's fields or a map's keys (T-360). Empty when unknown. */
		struct FShape
		{
			const UStruct* Struct = nullptr;
			const FMapProperty* Map = nullptr;
		};

		FShape ShapeOf(const FProperty* Property)
		{
			if (const FMapProperty* Map = CastField<FMapProperty>(Property))
			{
				return { nullptr, Map };
			}
			if (const FStructProperty* StructProperty = CastField<FStructProperty>(Property))
			{
				return { StructProperty->Struct, nullptr };
			}
			return {};
		}

		/** The shape of the value under Key of an object of Shape. */
		FShape ChildShape(const FShape& Shape, const FString& Key)
		{
			if (Shape.Map)
			{
				return ShapeOf(Shape.Map->ValueProp);
			}
			const FProperty* Property = Shape.Struct ? Shape.Struct->FindPropertyByName(FName(*Key, FNAME_Find)) : nullptr;
			return Property ? ShapeOf(Property) : FShape();
		}

		/**
		 * Only the parts of Desired that differ from Base (objects field by field, everything else whole). A map key Base has and Desired
		 * lacks becomes null, which removes it from the parent's map (T-360).
		 */
		FRockJsonNode Delta(const FRockJsonNode& Desired, const FRockJsonNode& Base, const FShape& Shape = FShape())
		{
			if (!Desired.IsObject() || !Base.IsObject())
			{
				return Desired;
			}
			FRockJsonNode Out = MakeNode(EType::Object);
			for (int32 i = 0; i < Desired.Keys.Num(); ++i)
			{
				const FRockJsonNode* Other = Base.FindField(Desired.Keys[i]);
				if (!Other)
				{
					AddField(Out, Desired.Keys[i], Desired.Items[i]);
				}
				else if (!NodesEqual(Desired.Items[i], *Other))
				{
					AddField(Out, Desired.Keys[i], Delta(Desired.Items[i], *Other, ChildShape(Shape, Desired.Keys[i])));
				}
			}
			for (int32 i = 0; Shape.Map && i < Base.Keys.Num(); ++i)
			{
				if (!Desired.FindField(Base.Keys[i]))
				{
					AddField(Out, Base.Keys[i], MakeNode(EType::Null));
				}
			}
			return Out;
		}

		struct FSplice
		{
			int32 Begin = 0;
			int32 End = 0;
			FString Text;
		};

		/** Collects the edits of one PatchRecordText call, in terms of the original text. */
		class FPatcher
		{
		public:
			explicit FPatcher(const FString& InText)
				: Text(InText), NewLine(InText.Contains(TEXT("\r\n")) ? TEXT("\r\n") : TEXT("\n")) {}

			/** Walks one object; returns how many of O's fields it removed. Shape tells a map (whose keys can go) from a struct. */
			int32 PatchObject(const FRockJsonNode& D, const FRockJsonNode& B, const FRockJsonNode* P, const FRockJsonNode& O, TArray<FSplice>& Out, const FShape& Shape = FShape())
			{
				int32 Removed = 0;
				TSet<int32> RemovedIndex;
				TArray<FSplice> Local;
				for (int32 i = 0; i < D.Keys.Num(); ++i)
				{
					const FString& Key = D.Keys[i];
					const FRockJsonNode& Wanted = D.Items[i];
					const FRockJsonNode* Before = B.FindField(Key);
					if (Before && NodesEqual(Wanted, *Before))
					{
						continue;
					}
					const FRockJsonNode* FromParent = P ? P->FindField(Key) : nullptr;
					const int32 Existing = O.FindFieldIndex(Key);
					if (Existing == INDEX_NONE)
					{
						const FRockJsonNode Value = (Before && Wanted.IsObject() && Before->IsObject()) ? Delta(Wanted, *Before, ChildShape(Shape, Key)) : Wanted;
						AddFieldTo(O, QuoteText(Key), NodeToCompactText(Value));
						continue;
					}
					const FRockJsonNode& InFile = O.Items[Existing];
					if (FromParent && NodesEqual(Wanted, *FromParent))
					{
						Local.Add(MakeRemoval(O, Existing));
						RemovedIndex.Add(Existing);
						++Removed;
					}
					else if (Before && Wanted.IsObject() && Before->IsObject() && InFile.IsObject())
					{
						TArray<FSplice> Sub;
						const int32 SubRemoved = PatchObject(Wanted, *Before, FromParent && FromParent->IsObject() ? FromParent : nullptr, InFile, Sub, ChildShape(Shape, Key));
						if (InFile.Keys.Num() > 0 && SubRemoved == InFile.Keys.Num() && !HasAdds(InFile) && !HasComment(InFile))
						{
							Local.Add(MakeRemoval(O, Existing));
							RemovedIndex.Add(Existing);
							++Removed;
						}
						else
						{
							Local.Append(Sub);
						}
					}
					else
					{
						PatchValue(Wanted, Before, InFile, Local);
					}
				}
				// A map key the edit removed (T-360): gone from the file when only this file had it, null when the parent has it.
				for (int32 i = 0; Shape.Map && i < B.Keys.Num(); ++i)
				{
					const FString& Key = B.Keys[i];
					if (D.FindField(Key))
					{
						continue;
					}
					const int32 Existing = O.FindFieldIndex(Key);
					if (P && P->FindField(Key))
					{
						if (Existing != INDEX_NONE)
						{
							Local.Add({ O.Items[Existing].Begin, O.Items[Existing].End, TEXT("null") });
						}
						else
						{
							AddFieldTo(O, QuoteText(Key), TEXT("null"));
						}
					}
					else if (Existing != INDEX_NONE)
					{
						Local.Add(MakeRemoval(O, Existing));
						RemovedIndex.Add(Existing);
						++Removed;
					}
				}
				if (O.Keys.Num() > 0 && RemovedIndex.Contains(O.Keys.Num() - 1))
				{
					FindAdd(O).bLastRemoved = true;
				}
				Out.Append(Local);
				return Removed;
			}

			/** Turns the recorded additions into splices. */
			void ResolveAdds(TArray<FSplice>& Out)
			{
				for (const FAdd& Add : Adds)
				{
					if (Add.Fields.IsEmpty())
					{
						continue;
					}
					const FRockJsonNode& Object = *Add.Object;
					const int32 Close = Object.End - 1;
					int32 CloseLineStart = 0;
					if (OnlyBlankBefore(Close, CloseLineStart))
					{
						const FString CloseIndent = Text.Mid(CloseLineStart, Close - CloseLineStart);
						FString Indent = CloseIndent + TEXT("\t");
						int32 FirstKeyLineStart = 0;
						if (Object.KeyBegins.Num() > 0 && OnlyBlankBefore(Object.KeyBegins[0], FirstKeyLineStart))
						{
							Indent = Text.Mid(FirstKeyLineStart, Object.KeyBegins[0] - FirstKeyLineStart);
						}
						if (Object.Items.Num() > 0 && !Add.bLastRemoved)
						{
							const int32 ValueEnd = Object.Items.Last().End;
							const int32 Next = NextSignificant(ValueEnd);
							if (Next < Text.Len() && Text[Next] != TEXT(','))
							{
								Out.Add({ ValueEnd, ValueEnd, TEXT(",") });
							}
						}
						FString Block;
						for (const TPair<FString, FString>& Field : Add.Fields)
						{
							Block += Indent + Field.Key + TEXT(": ") + Field.Value + TEXT(",") + NewLine;
						}
						Out.Add({ CloseLineStart, CloseLineStart, Block });
					}
					else
					{
						// A one-line object: add inside it, before the closing brace.
						int32 At = Close;
						while (At > Object.Begin + 1 && FChar::IsWhitespace(Text[At - 1]))
						{
							--At;
						}
						FString Joined;
						for (const TPair<FString, FString>& Field : Add.Fields)
						{
							Joined += (Joined.IsEmpty() ? TEXT("") : TEXT(", ")) + Field.Key + TEXT(": ") + Field.Value;
						}
						const bool bHasItems = Object.Keys.Num() > 0;
						const bool bTrailingComma = bHasItems && Text[At - 1] == TEXT(',');
						Out.Add({ At, At, bHasItems ? (bTrailingComma ? TEXT(" ") + Joined + TEXT(",") : TEXT(", ") + Joined) : TEXT(" ") + Joined + TEXT(" ") });
					}
				}
			}

		private:
			struct FAdd
			{
				const FRockJsonNode* Object = nullptr;
				TArray<TPair<FString, FString>> Fields;
				bool bLastRemoved = false;
			};

			const FString& Text;
			FString NewLine;
			TArray<FAdd> Adds;

			FAdd& FindAdd(const FRockJsonNode& Object)
			{
				for (FAdd& Add : Adds)
				{
					if (Add.Object == &Object)
					{
						return Add;
					}
				}
				FAdd& Added = Adds.AddDefaulted_GetRef();
				Added.Object = &Object;
				return Added;
			}

			void AddFieldTo(const FRockJsonNode& Object, const FString& QuotedKey, const FString& ValueText)
			{
				FindAdd(Object).Fields.Emplace(QuotedKey, ValueText);
			}

			bool HasAdds(const FRockJsonNode& Object)
			{
				for (const FAdd& Add : Adds)
				{
					if (Add.Object == &Object && !Add.Fields.IsEmpty())
					{
						return true;
					}
				}
				return false;
			}

			bool HasComment(const FRockJsonNode& Node) const
			{
				const FString Inside = Text.Mid(Node.Begin, Node.End - Node.Begin);
				return Inside.Contains(TEXT("//")) || Inside.Contains(TEXT("/*"));
			}

			/** The value at InFile replaced by Wanted: an array of the same length (a curve) element by element, everything else whole. */
			void PatchValue(const FRockJsonNode& Wanted, const FRockJsonNode* Before, const FRockJsonNode& InFile, TArray<FSplice>& Out)
			{
				if (Before && Wanted.Type == EType::Array && Before->Type == EType::Array && InFile.Type == EType::Array
					&& Wanted.Items.Num() == Before->Items.Num() && Wanted.Items.Num() == InFile.Items.Num())
				{
					for (int32 i = 0; i < Wanted.Items.Num(); ++i)
					{
						if (NodesEqual(Wanted.Items[i], Before->Items[i]))
						{
							continue;
						}
						if (Wanted.Items[i].IsObject() && Before->Items[i].IsObject() && InFile.Items[i].IsObject())
						{
							PatchObject(Wanted.Items[i], Before->Items[i], nullptr, InFile.Items[i], Out);
						}
						else
						{
							PatchValue(Wanted.Items[i], &Before->Items[i], InFile.Items[i], Out);
						}
					}
					return;
				}
				Out.Add({ InFile.Begin, InFile.End, NodeToCompactText(Wanted) });
			}

			bool OnlyBlankBefore(int32 Pos, int32& OutLineStart) const
			{
				int32 Start = Pos;
				while (Start > 0 && Text[Start - 1] != TEXT('\n'))
				{
					--Start;
				}
				OutLineStart = Start;
				for (int32 i = Start; i < Pos; ++i)
				{
					if (Text[i] != TEXT(' ') && Text[i] != TEXT('\t'))
					{
						return false;
					}
				}
				return true;
			}

			int32 SkipBlanks(int32 Pos) const
			{
				while (Pos < Text.Len() && (Text[Pos] == TEXT(' ') || Text[Pos] == TEXT('\t')))
				{
					++Pos;
				}
				return Pos;
			}

			bool AtLineEnd(int32 Pos) const { return Pos >= Text.Len() || Text[Pos] == TEXT('\n') || Text[Pos] == TEXT('\r'); }

			/** The position of the next character that is not whitespace or inside a comment. */
			int32 NextSignificant(int32 Pos) const
			{
				while (Pos < Text.Len())
				{
					if (FChar::IsWhitespace(Text[Pos]))
					{
						++Pos;
					}
					else if (Text[Pos] == TEXT('/') && Pos + 1 < Text.Len() && Text[Pos + 1] == TEXT('/'))
					{
						while (Pos < Text.Len() && Text[Pos] != TEXT('\n'))
						{
							++Pos;
						}
					}
					else if (Text[Pos] == TEXT('/') && Pos + 1 < Text.Len() && Text[Pos + 1] == TEXT('*'))
					{
						const int32 Close = Text.Find(TEXT("*/"), ESearchCase::CaseSensitive, ESearchDir::FromStart, Pos + 2);
						Pos = Close == INDEX_NONE ? Text.Len() : Close + 2;
					}
					else
					{
						break;
					}
				}
				return Pos;
			}

			/** The text of one field of an object to cut: its line when it has the line to itself, else just the field and one comma. */
			FSplice MakeRemoval(const FRockJsonNode& Object, int32 Index) const
			{
				const int32 KeyBegin = Object.KeyBegins[Index];
				int32 LineStart = 0;
				const bool bOwnLine = OnlyBlankBefore(KeyBegin, LineStart);
				const int32 ValueEnd = Object.Items[Index].End;
				int32 End = SkipBlanks(ValueEnd);
				bool bComma = false;
				if (End < Text.Len() && Text[End] == TEXT(','))
				{
					bComma = true;
					End = SkipBlanks(End + 1);
				}
				else if (!bOwnLine)
				{
					End = ValueEnd; // the last field of a one-line object keeps the space before the closing brace
				}
				if (bOwnLine && End + 1 < Text.Len() && Text[End] == TEXT('/') && Text[End + 1] == TEXT('/'))
				{
					while (!AtLineEnd(End))
					{
						++End;
					}
				}
				int32 Start = KeyBegin;
				if (bOwnLine && AtLineEnd(End))
				{
					Start = LineStart;
					if (End < Text.Len() && Text[End] == TEXT('\r'))
					{
						++End;
					}
					if (End < Text.Len() && Text[End] == TEXT('\n'))
					{
						++End;
					}
				}
				else if (!bOwnLine && !bComma)
				{
					int32 Before = KeyBegin;
					while (Before > 0 && FChar::IsWhitespace(Text[Before - 1]))
					{
						--Before;
					}
					if (Before > 0 && Text[Before - 1] == TEXT(','))
					{
						Start = Before - 1;
					}
				}
				return { Start, End, FString() };
			}
		};
	}

	bool NodesEqual(const FRockJsonNode& A, const FRockJsonNode& B)
	{
		if (A.Type != B.Type)
		{
			return false;
		}
		switch (A.Type)
		{
		case EType::Null: return true;
		case EType::Bool: return A.bBool == B.bBool;
		case EType::Number: return A.Number == B.Number;
		case EType::String: return A.String == B.String;
		case EType::Array:
			if (A.Items.Num() != B.Items.Num())
			{
				return false;
			}
			for (int32 i = 0; i < A.Items.Num(); ++i)
			{
				if (!NodesEqual(A.Items[i], B.Items[i]))
				{
					return false;
				}
			}
			return true;
		case EType::Object:
			if (A.Keys.Num() != B.Keys.Num())
			{
				return false;
			}
			for (int32 i = 0; i < A.Keys.Num(); ++i)
			{
				const FRockJsonNode* Other = B.FindField(A.Keys[i]);
				if (!Other || !NodesEqual(A.Items[i], *Other))
				{
					return false;
				}
			}
			return true;
		}
		return false;
	}

	FString NodeToCompactText(const FRockJsonNode& Node)
	{
		switch (Node.Type)
		{
		case EType::Null: return TEXT("null");
		case EType::Bool: return Node.bBool ? TEXT("true") : TEXT("false");
		case EType::Number: return FString::SanitizeFloat(Node.Number, 0);
		case EType::String: return QuoteText(Node.String);
		case EType::Array:
		{
			FString Out = TEXT("[");
			for (int32 i = 0; i < Node.Items.Num(); ++i)
			{
				Out += (i > 0 ? TEXT(", ") : TEXT("")) + NodeToCompactText(Node.Items[i]);
			}
			return Out + TEXT("]");
		}
		case EType::Object:
		{
			if (Node.Items.IsEmpty())
			{
				return TEXT("{}");
			}
			FString Out = TEXT("{ ");
			for (int32 i = 0; i < Node.Items.Num(); ++i)
			{
				Out += (i > 0 ? TEXT(", ") : TEXT("")) + QuoteText(Node.Keys[i]) + TEXT(": ") + NodeToCompactText(Node.Items[i]);
			}
			return Out + TEXT(" }");
		}
		}
		return TEXT("null");
	}

	FRockJsonNode StructToNode(const UScriptStruct* Struct, const void* Data)
	{
		return StructFieldsToNode(Struct, Data);
	}

	bool PatchRecordText(const FString& Text, const FRockJsonNode& Baseline, const FRockJsonNode& Desired, const FRockJsonNode& ParentBaseline, FString& OutText, FString& OutError,
		const UScriptStruct* Struct)
	{
		OutText = Text;
		if (NodesEqual(Desired, Baseline))
		{
			return true;
		}
		FRockJsonNode Own;
		TArray<FLithosError> ParseErrors;
		if (!ParseJsonc(Text, TEXT("record"), Own, ParseErrors))
		{
			OutError = ParseErrors.IsEmpty() ? FString(TEXT("the file does not parse")) : ParseErrors[0].ToString();
			return false;
		}

		FPatcher Patcher(Text);
		TArray<FSplice> Splices;
		Patcher.PatchObject(Desired, Baseline, &ParentBaseline, Own, Splices, FShape{ Struct, nullptr });
		Patcher.ResolveAdds(Splices);
		Splices.StableSort([](const FSplice& A, const FSplice& B) { return A.Begin < B.Begin; });

		FString Result;
		int32 Cursor = 0;
		for (const FSplice& Splice : Splices)
		{
			if (Splice.Begin < Cursor || Splice.End < Splice.Begin || Splice.End > Text.Len())
			{
				OutError = TEXT("the edits overlap in the file; edit it by hand");
				return false;
			}
			Result += Text.Mid(Cursor, Splice.Begin - Cursor);
			Result += Splice.Text;
			Cursor = Splice.End;
		}
		Result += Text.Mid(Cursor);

		FRockJsonNode Check;
		TArray<FLithosError> CheckErrors;
		if (!ParseJsonc(Result, TEXT("record"), Check, CheckErrors))
		{
			OutError = FString::Printf(TEXT("the edited text does not parse (%s); nothing was changed"), CheckErrors.IsEmpty() ? TEXT("?") : *CheckErrors[0].ToString());
			return false;
		}
		OutText = Result;
		return true;
	}
}

namespace LithosEditPrivate
{
	struct FPathEntry
	{
		const void* Address = nullptr;
		const FProperty* Property = nullptr;
		FString Path;
	};

	void CollectPaths(const FProperty* Property, const void* Value, const FString& Path, TArray<FPathEntry>& Out)
	{
		Out.Add({ Value, Property, Path });
		if (const FArrayProperty* Array = CastField<FArrayProperty>(Property))
		{
			FScriptArrayHelper Helper(Array, Value);
			for (int32 i = 0; i < Helper.Num(); ++i)
			{
				CollectPaths(Array->Inner, Helper.GetRawPtr(i), FString::Printf(TEXT("%s[%d]"), *Path, i), Out);
			}
		}
		else if (const FStructProperty* StructProperty = CastField<FStructProperty>(Property))
		{
			for (TFieldIterator<FProperty> It(StructProperty->Struct); It; ++It)
			{
				CollectPaths(*It, It->ContainerPtrToValuePtr<void>(Value), Path + TEXT(".") + It->GetName(), Out);
			}
		}
	}

	/** Walks a dotted path ("A.B[2].C") in Data; false when a step does not exist. */
	bool ResolvePath(const UScriptStruct* Struct, void* Data, const FString& Path, const FProperty*& OutProperty, void*& OutValue)
	{
		TArray<FString> Steps;
		Path.ParseIntoArray(Steps, TEXT("."));
		if (Steps.IsEmpty())
		{
			return false;
		}
		const UStruct* Current = Struct;
		void* Memory = Data;
		for (int32 s = 0; s < Steps.Num(); ++s)
		{
			FString Name = Steps[s];
			int32 Index = INDEX_NONE;
			int32 Bracket = INDEX_NONE;
			if (Name.FindChar(TEXT('['), Bracket))
			{
				Index = FCString::Atoi(*Name.Mid(Bracket + 1));
				Name.LeftInline(Bracket);
			}
			const FProperty* Property = Current ? Current->FindPropertyByName(FName(*Name, FNAME_Find)) : nullptr;
			if (!Property)
			{
				return false;
			}
			void* Value = Property->ContainerPtrToValuePtr<void>(Memory);
			if (Index != INDEX_NONE)
			{
				const FArrayProperty* Array = CastField<FArrayProperty>(Property);
				if (!Array)
				{
					return false;
				}
				FScriptArrayHelper Helper(Array, Value);
				if (!Helper.IsValidIndex(Index))
				{
					return false;
				}
				Property = Array->Inner;
				Value = Helper.GetRawPtr(Index);
			}
			if (s + 1 == Steps.Num())
			{
				OutProperty = Property;
				OutValue = Value;
				return true;
			}
			const FStructProperty* StructProperty = CastField<FStructProperty>(Property);
			if (!StructProperty)
			{
				return false;
			}
			Current = StructProperty->Struct;
			Memory = Value;
		}
		return false;
	}
}

using namespace LithosEditPrivate;

TSharedPtr<FLithosRecordEdit> FLithosRecordEdit::CreateFromNodes(const UScriptStruct* Struct, const FRockJsonNode& Merged, const FRockJsonNode* ParentMerged, const FString& FileText,
	const Lithos::IAssetResolver* Resolver, FString& OutError)
{
	if (!Struct)
	{
		OutError = TEXT("no struct given");
		return nullptr;
	}
	TSharedPtr<FLithosRecordEdit> Edit = MakeShareable(new FLithosRecordEdit());
	Edit->Struct = Struct;
	Edit->FileText = FileText;
	Edit->Edited = MakeShared<FStructOnScope>(Struct);
	Edit->Original = MakeShared<FStructOnScope>(Struct);
	Edit->ParentValues = MakeShared<FStructOnScope>(Struct);

	TArray<FLithosError> Errors;
	if (!Lithos::ConvertNodeToStruct(Merged, Struct, Edit->Edited->GetStructMemory(), TEXT("edit"), Errors, Resolver))
	{
		OutError = Errors.IsEmpty() ? FString(TEXT("the record does not convert")) : Errors[0].ToString();
		return nullptr;
	}
	if (ParentMerged && !Lithos::ConvertNodeToStruct(*ParentMerged, Struct, Edit->ParentValues->GetStructMemory(), TEXT("edit parent"), Errors, Resolver))
	{
		OutError = Errors.IsEmpty() ? FString(TEXT("the parent record does not convert")) : Errors[0].ToString();
		return nullptr;
	}
	Struct->CopyScriptStruct(Edit->Original->GetStructMemory(), Edit->Edited->GetStructMemory());
	Edit->Baseline = Lithos::StructToNode(Struct, Edit->Edited->GetStructMemory());
	Edit->ParentBaseline = Lithos::StructToNode(Struct, Edit->ParentValues->GetStructMemory());
	return Edit;
}

TSharedPtr<FLithosRecordEdit> FLithosRecordEdit::Create(const FLithosRegistry& Registry, const FLithosKey& Key, const FString& FileText, FString& OutError)
{
	const FLithosRecord* Record = Registry.FindRecord(Key);
	const FLithosTypeDesc* Desc = Registry.FindType(Key.Type);
	if (!Record || !Desc)
	{
		OutError = FString::Printf(TEXT("%s is not a loaded record (it has a load error, or the type is not registered)"), *Key.ToString());
		return nullptr;
	}
	if (Record->bPatch)
	{
		OutError = FString::Printf(TEXT("%s is a patch file (\"Patch\": true) merged onto a record below it; edit the file by hand"), *Key.ToString());
		return nullptr;
	}
	const FLithosRecord* ParentRecord = nullptr;
	if (!Record->Parent.IsNone())
	{
		ParentRecord = Registry.FindRecord(Key.Type, Record->Parent);
		if (!ParentRecord)
		{
			OutError = FString::Printf(TEXT("the parent %s is not a loaded record"), *Record->Parent.ToString());
			return nullptr;
		}
	}
	TSharedPtr<FLithosRecordEdit> Edit = CreateFromNodes(Desc->Struct, Record->Merged, ParentRecord ? &ParentRecord->Merged : nullptr, FileText, Registry.GetAssetResolver(), OutError);
	if (Edit)
	{
		Edit->Parent = Record->Parent;
	}
	return Edit;
}

bool FLithosRecordEdit::IsDirty() const
{
	return !Lithos::NodesEqual(Lithos::StructToNode(Struct, Edited->GetStructMemory()), Baseline);
}

bool FLithosRecordEdit::BuildText(FString& OutText, FString& OutError) const
{
	return Lithos::PatchRecordText(FileText, Baseline, Lithos::StructToNode(Struct, Edited->GetStructMemory()), ParentBaseline, OutText, OutError, Struct);
}

void FLithosRecordEdit::RevertEdits()
{
	Struct->CopyScriptStruct(Edited->GetStructMemory(), Original->GetStructMemory());
}

void FLithosRecordEdit::MarkSaved(const FString& SavedText)
{
	FileText = SavedText;
	Struct->CopyScriptStruct(Original->GetStructMemory(), Edited->GetStructMemory());
	Baseline = Lithos::StructToNode(Struct, Edited->GetStructMemory());
}

FString FLithosRecordEdit::FindPath(const void* Address, const FProperty* Property) const
{
	TArray<FPathEntry> Entries;
	for (TFieldIterator<FProperty> It(Struct); It; ++It)
	{
		CollectPaths(*It, It->ContainerPtrToValuePtr<void>(Edited->GetStructMemory()), It->GetName(), Entries);
	}
	for (const FPathEntry& Entry : Entries)
	{
		if (Entry.Address == Address && Entry.Property == Property)
		{
			return Entry.Path;
		}
	}
	return FString();
}

bool FLithosRecordEdit::DiffersFromParent(const FString& Path) const
{
	const FProperty* Property = nullptr;
	void* Mine = nullptr;
	if (!ResolvePath(Struct, Edited->GetStructMemory(), Path, Property, Mine))
	{
		return false;
	}
	const FProperty* ParentProperty = nullptr;
	void* Theirs = nullptr;
	if (!ResolvePath(Struct, ParentValues->GetStructMemory(), Path, ParentProperty, Theirs))
	{
		return true;
	}
	return !Property->Identical(Mine, Theirs);
}

bool FLithosRecordEdit::ResetToParent(const FString& Path)
{
	FString Target = Path;
	const FProperty* Property = nullptr;
	void* Mine = nullptr;
	if (!ResolvePath(Struct, Edited->GetStructMemory(), Target, Property, Mine))
	{
		return false;
	}
	const FProperty* ParentProperty = nullptr;
	void* Theirs = nullptr;
	if (!ResolvePath(Struct, ParentValues->GetStructMemory(), Target, ParentProperty, Theirs))
	{
		// The parent has no such element: its array is the thing to copy.
		int32 Bracket = INDEX_NONE;
		if (!Target.FindLastChar(TEXT('['), Bracket))
		{
			return false;
		}
		Target.LeftInline(Bracket);
		if (!ResolvePath(Struct, Edited->GetStructMemory(), Target, Property, Mine) || !ResolvePath(Struct, ParentValues->GetStructMemory(), Target, ParentProperty, Theirs))
		{
			return false;
		}
	}
	Property->CopyCompleteValue(Mine, Theirs);
	return true;
}
