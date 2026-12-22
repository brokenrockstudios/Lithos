// Copyright Broken Rock Studios LLC. All Rights Reserved.

#include "LithosSchema.h"

#include "GameplayTagContainer.h"
#include "RockAssetRef.h"
#include "HAL/FileManager.h"
#include "Internationalization/Regex.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "LithosConvert.h"
#include "LithosJsonBuild.h"
#include "LithosRegistry.h"
#include "LithosValue.h"
#include "UObject/UnrealType.h"

namespace Lithos
{
	const TCHAR* const SchemaFolder = TEXT("Schema");

	namespace LithosSchemaPrivate {}
	using namespace LithosSchemaPrivate;

	namespace LithosSchemaPrivate
	{
		/** FRockAssetRef: a full package path (optionally with .ObjectName) or `@Set.Alias`. */
		const TCHAR* const AssetRefPattern = TEXT("^(/[A-Za-z0-9_-]+(/[A-Za-z0-9_-]+)+(\\.[A-Za-z0-9_-]+)?|@[A-Za-z0-9_]+\\.[A-Za-z0-9_]+)$");

		FRockJsonNode TypeOnly(const TCHAR* Type)
		{
			FRockJsonNode Node = MakeObject();
			Node.SetField(TEXT("type"), MakeString(Type));
			return Node;
		}

		/** A metadata string, empty when absent or when the build has no editor-only data. */
		FString Meta(const FField* Field, const TCHAR* Key)
		{
#if WITH_EDITORONLY_DATA
			if (Field->HasMetaData(FName(Key)))
			{
				return Field->GetMetaData(FName(Key));
			}
#endif
			return FString();
		}

		void AddDescription(FRockJsonNode& Out, const FField* Field)
		{
			FString Tip = Meta(Field, TEXT("ToolTip"));
			Tip.ReplaceInline(TEXT("\r\n"), TEXT("\n"));
			Tip.TrimStartAndEndInline();
			if (!Tip.IsEmpty())
			{
				Out.SetField(TEXT("description"), MakeString(Tip));
			}
		}

		FRockJsonNode EnumNames(const UEnum* Enum)
		{
			FRockJsonNode List = MakeArray();
			for (int32 i = 0; i < Enum->NumEnums(); ++i)
			{
				if (Enum->GetNameByIndex(i).ToString().EndsWith(TEXT("_MAX")))
				{
					continue;
				}
#if WITH_EDITORONLY_DATA
				if (Enum->HasMetaData(TEXT("Hidden"), i))
				{
					continue;
				}
#endif
				List.Items.Add(MakeString(Enum->GetNameStringByIndex(i)));
			}
			return List;
		}

		FRockJsonNode EnumSchema(const UEnum* Enum)
		{
			FRockJsonNode Node = TypeOnly(TEXT("string"));
			Node.SetField(TEXT("enum"), EnumNames(Enum));
			return Node;
		}

		void AddClamps(FRockJsonNode& Out, const FProperty* Property)
		{
			const FString Min = Meta(Property, TEXT("ClampMin"));
			const FString Max = Meta(Property, TEXT("ClampMax"));
			if (!Min.IsEmpty() && Min.IsNumeric())
			{
				Out.SetField(TEXT("minimum"), MakeNumber(FCString::Atod(*Min)));
			}
			if (!Max.IsEmpty() && Max.IsNumeric())
			{
				Out.SetField(TEXT("maximum"), MakeNumber(FCString::Atod(*Max)));
			}
		}

		/** `Categories="A.B,C"` as a pattern: empty (no tag) or a tag at or below one of the categories. */
		FString CategoryPattern(const FString& Categories)
		{
			TArray<FString> Parts;
			Categories.ParseIntoArray(Parts, TEXT(","));
			FString Alternatives;
			for (FString& Part : Parts)
			{
				Part.TrimStartAndEndInline();
				if (Part.IsEmpty())
				{
					continue;
				}
				Part.ReplaceInline(TEXT("."), TEXT("\\."));
				Alternatives += (Alternatives.IsEmpty() ? TEXT("") : TEXT("|")) + Part;
			}
			return Alternatives.IsEmpty() ? FString() : FString::Printf(TEXT("^$|^(%s)(\\..+)?$"), *Alternatives);
		}

		/** One definition per distinct input list, so two fields with the same inputs share it. */
		FString ValueDefinitionName(const TArray<FString>& Inputs)
		{
			return Inputs.IsEmpty() ? FString(TEXT("LithosValue")) : TEXT("LithosValue_") + FString::Join(Inputs, TEXT("_"));
		}

		struct FSchemaContext
		{
			/** FLithosValue definitions the schema needs: definition name to the inputs it allows (empty = any). */
			TMap<FString, TArray<FString>> ValueDefinitions;
		};

		FRockJsonNode StructSchema(FSchemaContext& Context, const UScriptStruct* Struct, bool bAllowBase = false);

		/** One branch per struct the list allows: `Type` names it, `Base` names a record under it (T-1013, see StructSchema), `$remove` drops the parent's entry of that type (T-985). */
		FRockJsonNode InstancedEntrySchema(FSchemaContext& Context, const FArrayProperty* List)
		{
			FString Ignored;
			const UScriptStruct* Base = ResolveInstancedBase(List, Ignored);
			if (!Base)
			{
				return TypeOnly(TEXT("object"));
			}
			FRockJsonNode OneOf = MakeArray();
			for (const UScriptStruct* Choice : GetInstancedChoices(Base))
			{
				FRockJsonNode Branch = StructSchema(Context, Choice, true);
				FRockJsonNode TypeName = TypeOnly(TEXT("string"));
				FRockJsonNode Names = MakeArray();
				Names.Items.Add(MakeString(InstancedTypeName(Base, Choice)));
				TypeName.SetField(TEXT("enum"), MoveTemp(Names));
				FRockJsonNode Remove = TypeOnly(TEXT("boolean"));
				Remove.SetField(TEXT("description"), MakeString(TEXT("true drops the parent record's entry of this type.")));

				// Type first, then Base, then the fields, then $remove.
				FRockJsonNode Properties = MakeObject();
				Properties.SetField(TEXT("Type"), MoveTemp(TypeName));
				const FRockJsonNode* Own = Branch.FindField(TEXT("properties"));
				for (int32 i = 0; Own && i < Own->Keys.Num(); ++i)
				{
					Properties.SetField(Own->Keys[i], Own->Items[i]);
				}
				Properties.SetField(TEXT("$remove"), MoveTemp(Remove));
				Branch.SetField(TEXT("properties"), MoveTemp(Properties));
				FRockJsonNode Required = MakeArray();
				Required.Items.Add(MakeString(TEXT("Type")));
				Branch.SetField(TEXT("required"), MoveTemp(Required));
				Branch.SetField(TEXT("description"), MakeString(FString::Printf(TEXT("A %s entry."), *Choice->GetName())));
				OneOf.Items.Add(MoveTemp(Branch));
			}
			FRockJsonNode Items = MakeObject();
			Items.SetField(TEXT("oneOf"), MoveTemp(OneOf));
			return Items;
		}

		/** @param MetaOwner The property whose metadata applies: the array for an array's items. */
		FRockJsonNode PropertySchema(FSchemaContext& Context, const FProperty* Property, const FProperty* MetaOwner)
		{
			FRockJsonNode Node;
			if (CastField<FBoolProperty>(Property))
			{
				Node = TypeOnly(TEXT("boolean"));
			}
			else if (const FEnumProperty* Enum = CastField<FEnumProperty>(Property))
			{
				Node = EnumSchema(Enum->GetEnum());
			}
			else if (const FNumericProperty* Numeric = CastField<FNumericProperty>(Property))
			{
				if (const UEnum* ByteEnum = Numeric->GetIntPropertyEnum())
				{
					Node = EnumSchema(ByteEnum);
				}
				else
				{
					Node = TypeOnly(Numeric->IsFloatingPoint() ? TEXT("number") : TEXT("integer"));
					AddClamps(Node, MetaOwner);
				}
			}
			else if (CastField<FStrProperty>(Property) || CastField<FNameProperty>(Property))
			{
				Node = TypeOnly(TEXT("string"));
			}
			else if (const FArrayProperty* Array = CastField<FArrayProperty>(Property))
			{
				Node = TypeOnly(TEXT("array"));
				if (IsInstancedList(Array))
				{
					Node.SetField(TEXT("items"), InstancedEntrySchema(Context, Array));
				}
				else
				{
					Node.SetField(TEXT("items"), PropertySchema(Context, Array->Inner, MetaOwner));
				}
			}
			else if (const FMapProperty* Map = CastField<FMapProperty>(Property))
			{
				// Any key; each value is the value type, or null to drop the key the parent record has (T-360).
				FRockJsonNode Remove = TypeOnly(TEXT("null"));
				Remove.SetField(TEXT("description"), MakeString(TEXT("null removes this key from the parent record's map.")));
				FRockJsonNode OneOf = MakeArray();
				OneOf.Items.Add(PropertySchema(Context, Map->ValueProp, MetaOwner));
				OneOf.Items.Add(MoveTemp(Remove));
				FRockJsonNode Entry = MakeObject();
				Entry.SetField(TEXT("oneOf"), MoveTemp(OneOf));
				Node = TypeOnly(TEXT("object"));
				Node.SetField(TEXT("additionalProperties"), MoveTemp(Entry));
			}
			else if (const FStructProperty* StructProperty = CastField<FStructProperty>(Property))
			{
				if (StructProperty->Struct == TBaseStructure<FGameplayTag>::Get())
				{
					Node = TypeOnly(TEXT("string"));
					const FString Pattern = CategoryPattern(Meta(MetaOwner, TEXT("Categories")));
					if (!Pattern.IsEmpty())
					{
						Node.SetField(TEXT("pattern"), MakeString(Pattern));
					}
				}
				else if (StructProperty->Struct == FRockAssetRef::StaticStruct())
				{
					Node = TypeOnly(TEXT("string"));
					Node.SetField(TEXT("pattern"), MakeString(AssetRefPattern));
					FString Description = Meta(MetaOwner, TEXT("ToolTip"));
					Description.ReplaceInline(TEXT("\r\n"), TEXT("\n"));
					Description.TrimStartAndEndInline();
					Description += (Description.IsEmpty() ? TEXT("") : TEXT(" ")) + FString(TEXT("An asset: a full package path (\"/Game/Folder/Asset\") or an alias (\"@Set.Alias\")."));
					const FString ClassName = Meta(MetaOwner, TEXT("RockAssetClass"));
					if (!ClassName.IsEmpty())
					{
						Description += FString::Printf(TEXT(" Must be %s %s."), Meta(MetaOwner, TEXT("RockAssetAsClass")).ToBool() ? TEXT("a Blueprint deriving from") : TEXT("a"), *ClassName);
					}
					if (Meta(MetaOwner, TEXT("RockAssetAsClass")).ToBool())
					{
						Description += TEXT(" A native class works too: \"/Script/Module.Class\".");
					}
					Node.SetField(TEXT("description"), MakeString(Description));
				}
				else if (const EMathStruct Math = GetMathStruct(StructProperty->Struct); Math != EMathStruct::None)
				{
					if (Math == EMathStruct::Color || Math == EMathStruct::LinearColor)
					{
						Node = TypeOnly(TEXT("string"));
						Node.SetField(TEXT("pattern"), MakeString(TEXT("^[0-9A-Fa-f]{6}([0-9A-Fa-f]{2})?$")));
						Node.SetField(TEXT("description"), MakeString(TEXT("A color: \"RRGGBB\" or \"RRGGBBAA\" (hex digits, sRGB, no #).")));
					}
					else
					{
						Node = TypeOnly(TEXT("array"));
						Node.SetField(TEXT("minItems"), MakeNumber(3));
						Node.SetField(TEXT("maxItems"), MakeNumber(3));
						Node.SetField(TEXT("items"), TypeOnly(TEXT("number")));
						Node.SetField(TEXT("description"), MakeString(Math == EMathStruct::Vector ? TEXT("A vector: [X, Y, Z].") : TEXT("A rotation in degrees: [Pitch, Yaw, Roll].")));
					}
				}
				else if (StructProperty->Struct == FLithosValue::StaticStruct())
				{
					TArray<FName> Declared;
					Lithos::GetValueInputs(MetaOwner->GetOwnerStruct(), MetaOwner->GetFName(), Declared);
					TArray<FString> Inputs;
					for (const FName& Input : Declared)
					{
						Inputs.Add(Input.ToString());
					}
					const FString DefinitionName = ValueDefinitionName(Inputs);
					Context.ValueDefinitions.Add(DefinitionName, Inputs);
					Node = MakeObject();
					Node.SetField(TEXT("$ref"), MakeString(FString(TEXT("#/definitions/")) + DefinitionName));
				}
				else
				{
					Node = StructSchema(Context, StructProperty->Struct, true);
				}
			}
			else
			{
				// RegisterType refuses everything else; an empty schema accepts anything rather than hiding a field.
				Node = MakeObject();
			}
			if (Property == MetaOwner && !Node.FindField(TEXT("description")))
			{
				AddDescription(Node, MetaOwner);
			}
			return Node;
		}

		/**
		 * @param bAllowBase A struct inside a record (a member or a list entry) may carry `Base` (T-1013). The generator does not know which
		 * structs are registered record types, so every such struct accepts it; the loader refuses it where no type is registered. A struct
		 * with a member of its own called Base keeps that member instead.
		 */
		FRockJsonNode StructSchema(FSchemaContext& Context, const UScriptStruct* Struct, bool bAllowBase)
		{
			FRockJsonNode Properties = MakeObject();
			if (bAllowBase && !Struct->FindPropertyByName(FName(KeyEntryBase)))
			{
				FRockJsonNode BaseId = TypeOnly(TEXT("string"));
				BaseId.SetField(TEXT("description"), MakeString(TEXT("The ID of a record of the type registered for this struct. Its fields are the lowest layer: the parent record's value and this object's own fields go on top.")));
				Properties.SetField(KeyEntryBase, MoveTemp(BaseId));
			}
			for (TFieldIterator<FProperty> It(Struct); It; ++It)
			{
				Properties.SetField(It->GetName(), PropertySchema(Context, *It, *It));
			}
			FRockJsonNode Node = TypeOnly(TEXT("object"));
			Node.SetField(TEXT("properties"), MoveTemp(Properties));
			Node.SetField(TEXT("additionalProperties"), MakeBool(false));
			return Node;
		}

		/** FLithosValue is a number, or an object with one form key (see FLithosValue). Inputs: the ones the field allows, empty = any. */
		FRockJsonNode ValueDefinition(const TArray<FString>& Inputs)
		{
			FRockJsonNode Key = TypeOnly(TEXT("array"));
			Key.SetField(TEXT("minItems"), MakeNumber(2));
			Key.SetField(TEXT("maxItems"), MakeNumber(2));
			Key.SetField(TEXT("items"), TypeOnly(TEXT("number")));

			FRockJsonNode Curve = TypeOnly(TEXT("array"));
			Curve.SetField(TEXT("minItems"), MakeNumber(1));
			Curve.SetField(TEXT("items"), MoveTemp(Key));
			Curve.SetField(TEXT("description"), MakeString(TEXT("Keys as [input, value], sorted by input. Outside the first and last key the curve holds the end value.")));

			FRockJsonNode Input = TypeOnly(TEXT("string"));
			Input.SetField(TEXT("description"), MakeString(TEXT("What the curve is read over (for example Distance or Charge); the field decides which are allowed.")));
			if (!Inputs.IsEmpty())
			{
				FRockJsonNode Names = MakeArray();
				for (const FString& Name : Inputs)
				{
					Names.Items.Add(MakeString(Name));
				}
				Input.SetField(TEXT("enum"), MoveTemp(Names));
			}

			FRockJsonNode Properties = MakeObject();
			Properties.SetField(TEXT("Curve"), MoveTemp(Curve));
			Properties.SetField(TEXT("Input"), MoveTemp(Input));
			Properties.SetField(TEXT("Interpolation"), EnumSchema(StaticEnum<ELithosCurveInterp>()));

			FRockJsonNode Required = MakeArray();
			Required.Items.Add(MakeString(TEXT("Curve")));

			FRockJsonNode Form = TypeOnly(TEXT("object"));
			Form.SetField(TEXT("properties"), MoveTemp(Properties));
			Form.SetField(TEXT("required"), MoveTemp(Required));
			Form.SetField(TEXT("additionalProperties"), MakeBool(false));

			FRockJsonNode OneOf = MakeArray();
			OneOf.Items.Add(TypeOnly(TEXT("number")));
			OneOf.Items.Add(MoveTemp(Form));

			FRockJsonNode Definition = MakeObject();
			Definition.SetField(TEXT("description"), MakeString(TEXT("A number, or { \"Curve\": [[x, y], ...], \"Input\": \"...\" }.")));
			Definition.SetField(TEXT("oneOf"), MoveTemp(OneOf));
			return Definition;
		}

		FRockJsonNode StringProperty(const TCHAR* Description)
		{
			FRockJsonNode Node = TypeOnly(TEXT("string"));
			Node.SetField(TEXT("description"), MakeString(Description));
			return Node;
		}
	}

	FString SchemaFileName(const FLithosTypeDesc& Desc)
	{
		return Desc.TypeName.ToString() + TEXT(".schema.jsonc");
	}

	FString BuildSchemaText(const FLithosTypeDesc& Desc)
	{
		FSchemaContext Context;
		FRockJsonNode Body = StructSchema(Context, Desc.Struct);

		FRockJsonNode Properties = MakeObject();
		Properties.SetField(TEXT("$schema"), StringProperty(TEXT("Path to this schema, relative to the record file. Ignored by the game; editors use it.")));
		Properties.SetField(TEXT("Extends"), StringProperty(TEXT("The record this one starts from: its name, within the same type. Objects merge, arrays and values replace.")));
		FRockJsonNode Patch = TypeOnly(TEXT("boolean"));
		Patch.SetField(TEXT("description"), MakeString(TEXT("Mod and user files only: true merges this file onto the record of the same name below it instead of replacing it. Needs a record below, and no different Extends.")));
		Properties.SetField(TEXT("Patch"), MoveTemp(Patch));
		FRockJsonNode Abstract = TypeOnly(TEXT("boolean"));
		Abstract.SetField(TEXT("description"), MakeString(TEXT("A base record: never built into a definition, and not inherited by children.")));
		Properties.SetField(TEXT("Abstract"), MoveTemp(Abstract));
		if (!Desc.TextFields.IsEmpty())
		{
			FRockJsonNode TextProperties = MakeObject();
			for (const FName Field : Desc.TextFields)
			{
				TextProperties.SetField(Field.ToString(), StringProperty(TEXT("Text key for this field, to share one string between records (default <Type>.<RecordID>.<Field>).")));
			}
			FRockJsonNode TextKeys = TypeOnly(TEXT("object"));
			TextKeys.SetField(TEXT("description"), MakeString(TEXT("Names the text key of a text field instead of the implicit <Type>.<RecordID>.<Field>.")));
			TextKeys.SetField(TEXT("properties"), MoveTemp(TextProperties));
			TextKeys.SetField(TEXT("additionalProperties"), MakeBool(false));
			Properties.SetField(TEXT("TextKeys"), MoveTemp(TextKeys));
		}
		const FRockJsonNode* StructProperties = Body.FindField(TEXT("properties"));
		for (int32 i = 0; StructProperties && i < StructProperties->Keys.Num(); ++i)
		{
			Properties.SetField(StructProperties->Keys[i], StructProperties->Items[i]);
		}

		FRockJsonNode Schema = MakeObject();
		Schema.SetField(TEXT("$schema"), MakeString(TEXT("http://json-schema.org/draft-07/schema#")));
		Schema.SetField(TEXT("title"), MakeString(FString::Printf(TEXT("Lithos %s record"), *Desc.TypeName.ToString())));
		Schema.SetField(TEXT("description"), MakeString(TEXT("Generated by Lithos.WriteSchemas from the C++ definition. Do not edit; change the struct and regenerate.")));
		Schema.SetField(TEXT("type"), MakeString(TEXT("object")));
		Schema.SetField(TEXT("properties"), MoveTemp(Properties));
		Schema.SetField(TEXT("additionalProperties"), MakeBool(false));
		if (!Context.ValueDefinitions.IsEmpty())
		{
			FRockJsonNode Definitions = MakeObject();
			TArray<FString> Names;
			Context.ValueDefinitions.GetKeys(Names);
			Names.Sort();
			for (const FString& Name : Names)
			{
				Definitions.SetField(Name, ValueDefinition(Context.ValueDefinitions[Name]));
			}
			Schema.SetField(TEXT("definitions"), MoveTemp(Definitions));
		}
		return ToJsonText(Schema) + TEXT("\n");
	}

	FString SchemaReference(const FLithosTypeDesc& Desc, const FString& RelativePath)
	{
		int32 Depth = 0;
		for (const TCHAR C : RelativePath)
		{
			Depth += C == TEXT('/') ? 1 : 0;
		}
		FString Out;
		for (int32 i = 0; i < Depth; ++i)
		{
			Out += TEXT("../");
		}
		return Out + SchemaFolder + TEXT("/") + SchemaFileName(Desc);
	}

	TArray<FString> WriteSchemas(const FLithosRegistry& Registry, const FString& Directory)
	{
		TArray<FString> Written;
		IFileManager::Get().MakeDirectory(*Directory, true);
		for (const FName TypeName : Registry.GetTypeNames())
		{
			const FLithosTypeDesc* Desc = Registry.FindType(TypeName);
			const FString File = FPaths::Combine(Directory, SchemaFileName(*Desc));
			if (FFileHelper::SaveStringToFile(BuildSchemaText(*Desc), *File, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
			{
				Written.Add(File);
			}
		}
		return Written;
	}

	namespace LithosSchemaPrivate
	{
		bool TypeMatches(const FString& Type, const FRockJsonNode& Value)
		{
			using EType = FRockJsonNode::EType;
			if (Type == TEXT("object")) { return Value.Type == EType::Object; }
			if (Type == TEXT("array")) { return Value.Type == EType::Array; }
			if (Type == TEXT("string")) { return Value.Type == EType::String; }
			if (Type == TEXT("boolean")) { return Value.Type == EType::Bool; }
			if (Type == TEXT("number")) { return Value.Type == EType::Number; }
			if (Type == TEXT("integer")) { return Value.Type == EType::Number && FMath::FloorToDouble(Value.Number) == Value.Number; }
			if (Type == TEXT("null")) { return Value.Type == EType::Null; }
			return false;
		}

		struct FValidator
		{
			const FRockJsonNode& Root;
			TArray<FLithosError>& Errors;
			bool bOk = true;

			void Error(const FRockJsonNode& At, const FString& Path, const FString& Message)
			{
				FLithosError& Out = Errors.AddDefaulted_GetRef();
				Out.File = At.File.ToString();
				Out.Line = At.Line;
				Out.Message = Path.IsEmpty() ? Message : Path + TEXT(": ") + Message;
				bOk = false;
			}

			const FRockJsonNode* Resolve(const FString& Ref) const
			{
				static const FString Prefix(TEXT("#/definitions/"));
				if (!Ref.StartsWith(Prefix))
				{
					return nullptr;
				}
				const FRockJsonNode* Definitions = Root.FindField(TEXT("definitions"));
				return Definitions ? Definitions->FindField(Ref.Mid(Prefix.Len())) : nullptr;
			}

			static bool Known(const FString& Keyword)
			{
				static const TSet<FString> Keywords = {
					TEXT("$schema"), TEXT("title"), TEXT("description"), TEXT("type"), TEXT("enum"), TEXT("properties"), TEXT("required"),
					TEXT("additionalProperties"), TEXT("items"), TEXT("minItems"), TEXT("maxItems"), TEXT("minimum"), TEXT("maximum"),
					TEXT("pattern"), TEXT("oneOf"), TEXT("$ref"), TEXT("definitions") };
				return Keywords.Contains(Keyword);
			}

			void Check(const FRockJsonNode& Schema, const FRockJsonNode& Value, const FString& Path, int32 Depth)
			{
				if (Depth > MaxJsonDepth || Schema.Type != FRockJsonNode::EType::Object)
				{
					Error(Value, Path, TEXT("the schema is nested too deep or is not an object"));
					return;
				}
				for (const FString& Keyword : Schema.Keys)
				{
					if (!Known(Keyword))
					{
						Error(Value, Path, FString::Printf(TEXT("the schema uses \"%s\", which this validator does not understand"), *Keyword));
					}
				}
				if (const FRockJsonNode* Ref = Schema.FindField(TEXT("$ref")))
				{
					const FRockJsonNode* Target = Resolve(Ref->String);
					if (!Target)
					{
						Error(Value, Path, FString::Printf(TEXT("the schema refers to \"%s\", which it does not define"), *Ref->String));
						return;
					}
					Check(*Target, Value, Path, Depth + 1);
				}
				if (const FRockJsonNode* OneOf = Schema.FindField(TEXT("oneOf")))
				{
					CheckOneOf(*OneOf, Value, Path, Depth);
				}
				if (const FRockJsonNode* Type = Schema.FindField(TEXT("type")))
				{
					if (!TypeMatches(Type->String, Value))
					{
						Error(Value, Path, FString::Printf(TEXT("expected %s, got %s"), *Type->String, FRockJsonNode::TypeName(Value.Type)));
						return;
					}
				}
				if (const FRockJsonNode* Enum = Schema.FindField(TEXT("enum")))
				{
					const bool bFound = Value.Type == FRockJsonNode::EType::String
						&& Enum->Items.ContainsByPredicate([&Value](const FRockJsonNode& Item) { return Item.String == Value.String; });
					if (!bFound)
					{
						FString Names;
						for (const FRockJsonNode& Item : Enum->Items)
						{
							Names += (Names.IsEmpty() ? TEXT("") : TEXT(", ")) + Item.String;
						}
						Error(Value, Path, FString::Printf(TEXT("%s is not one of: %s"), *ToJsonText(Value), *Names));
					}
				}
				if (Value.Type == FRockJsonNode::EType::Number)
				{
					const FRockJsonNode* Min = Schema.FindField(TEXT("minimum"));
					const FRockJsonNode* Max = Schema.FindField(TEXT("maximum"));
					if (Min && Value.Number < Min->Number)
					{
						Error(Value, Path, FString::Printf(TEXT("%g is below the minimum %g"), Value.Number, Min->Number));
					}
					if (Max && Value.Number > Max->Number)
					{
						Error(Value, Path, FString::Printf(TEXT("%g is above the maximum %g"), Value.Number, Max->Number));
					}
				}
				if (Value.Type == FRockJsonNode::EType::String)
				{
					if (const FRockJsonNode* Pattern = Schema.FindField(TEXT("pattern")))
					{
						FRegexPattern Regex(Pattern->String);
						FRegexMatcher Matcher(Regex, Value.String);
						if (!Matcher.FindNext())
						{
							Error(Value, Path, FString::Printf(TEXT("\"%s\" does not match %s"), *Value.String, *Pattern->String));
						}
					}
				}
				if (Value.Type == FRockJsonNode::EType::Array)
				{
					CheckArray(Schema, Value, Path, Depth);
				}
				if (Value.Type == FRockJsonNode::EType::Object)
				{
					CheckObject(Schema, Value, Path, Depth);
				}
			}

			void CheckOneOf(const FRockJsonNode& OneOf, const FRockJsonNode& Value, const FString& Path, int32 Depth)
			{
				const FRockJsonNode* Closest = nullptr;
				for (const FRockJsonNode& Branch : OneOf.Items)
				{
					TArray<FLithosError> Scratch;
					FValidator Trial{ Root, Scratch };
					Trial.Check(Branch, Value, Path, Depth + 1);
					if (Trial.bOk)
					{
						return;
					}
					const FRockJsonNode* Type = Branch.FindField(TEXT("type"));
					if (!Closest && Type && TypeMatches(Type->String, Value))
					{
						Closest = &Branch;
					}
				}
				if (Closest)
				{
					// Report why the form the value looks like does not fit.
					Check(*Closest, Value, Path, Depth + 1);
				}
				else
				{
					Error(Value, Path, FString::Printf(TEXT("expected %s, got %s"), *DescribeForms(OneOf), FRockJsonNode::TypeName(Value.Type)));
				}
			}

			static FString DescribeForms(const FRockJsonNode& OneOf)
			{
				FString Out;
				for (const FRockJsonNode& Branch : OneOf.Items)
				{
					const FRockJsonNode* Type = Branch.FindField(TEXT("type"));
					Out += (Out.IsEmpty() ? TEXT("") : TEXT(" or ")) + (Type ? Type->String : FString(TEXT("something else")));
				}
				return Out;
			}

			void CheckArray(const FRockJsonNode& Schema, const FRockJsonNode& Value, const FString& Path, int32 Depth)
			{
				const FRockJsonNode* Min = Schema.FindField(TEXT("minItems"));
				const FRockJsonNode* Max = Schema.FindField(TEXT("maxItems"));
				if (Min && Value.Items.Num() < Min->Number)
				{
					Error(Value, Path, FString::Printf(TEXT("needs at least %g item(s), has %d"), Min->Number, Value.Items.Num()));
				}
				if (Max && Value.Items.Num() > Max->Number)
				{
					Error(Value, Path, FString::Printf(TEXT("allows at most %g item(s), has %d"), Max->Number, Value.Items.Num()));
				}
				if (const FRockJsonNode* Items = Schema.FindField(TEXT("items")))
				{
					for (int32 i = 0; i < Value.Items.Num(); ++i)
					{
						Check(*Items, Value.Items[i], FString::Printf(TEXT("%s[%d]"), *Path, i), Depth + 1);
					}
				}
			}

			void CheckObject(const FRockJsonNode& Schema, const FRockJsonNode& Value, const FString& Path, int32 Depth)
			{
				const FRockJsonNode* Properties = Schema.FindField(TEXT("properties"));
				const FRockJsonNode* Additional = Schema.FindField(TEXT("additionalProperties"));
				const bool bClosed = Additional && Additional->Type == FRockJsonNode::EType::Bool && !Additional->bBool;
				const bool bAdditionalSchema = Additional && Additional->IsObject();
				for (int32 i = 0; i < Value.Keys.Num(); ++i)
				{
					const FString& Key = Value.Keys[i];
					const FString FieldPath = Path.IsEmpty() ? Key : Path + TEXT(".") + Key;
					if (const FRockJsonNode* Field = Properties ? Properties->FindField(Key) : nullptr)
					{
						Check(*Field, Value.Items[i], FieldPath, Depth + 1);
					}
					else if (bClosed)
					{
						Error(Value.Items[i], FieldPath, TEXT("unknown field"));
					}
					else if (bAdditionalSchema)
					{
						// A map member's entries (T-360); the key may hold dots, so it is quoted.
						Check(*Additional, Value.Items[i], FString::Printf(TEXT("%s[\"%s\"]"), *Path, *Key), Depth + 1);
					}
				}
				if (const FRockJsonNode* Required = Schema.FindField(TEXT("required")))
				{
					for (const FRockJsonNode& Name : Required->Items)
					{
						if (!Value.FindField(Name.String))
						{
							Error(Value, Path, FString::Printf(TEXT("missing required field \"%s\""), *Name.String));
						}
					}
				}
			}
		};
	}

	bool ValidateAgainstSchema(const FRockJsonNode& Schema, const FRockJsonNode& Value, TArray<FLithosError>& OutErrors)
	{
		FValidator Validator{ Schema, OutErrors };
		Validator.Check(Schema, Value, FString(), 0);
		return Validator.bOk;
	}
}
