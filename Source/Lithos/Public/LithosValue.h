// Copyright Broken Rock Studios LLC. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "UObject/ObjectMacros.h"

#include <type_traits>

#include "LithosValue.generated.h"

/** How a curve is read between two keys. */
UENUM()
enum class ELithosCurveInterp : uint8
{
	Linear,
	/** Holds the value of the last key at or before the input. */
	Constant,
};

/** One key of a value curve: the Y value at input X. */
USTRUCT()
struct LITHOS_API FLithosCurveKey
{
	GENERATED_BODY()

	UPROPERTY()
	float X = 0.f;

	UPROPERTY()
	float Y = 0.f;
};

/**
 * A number that may vary (T-139). In a record file it is either a plain number or an object with exactly one form key:
 *
 *     "BaseDamage": 55,
 *     "Falloff": { "Curve": [[0, 1.0], [2000, 1.0], [6000, 0.4]], "Input": "Distance" },
 *     "Speed":   { "Curve": [[0, 1500], [1, 6000]], "Input": "Charge", "Interpolation": "Linear" },
 *
 * `Input` names what the curve is read over. A field lists the inputs it allows once, with `LITHOS_VALUE_INPUTS` in the
 * struct's .cpp (T-247, T-1172); the schema offers exactly those and flags any other, and the registry checks every record
 * against them in every build (`Lithos::CheckDeclaredValueInputs`, run before the type's bake step).
 * Keys must be sorted by X; outside the first and last key the curve holds the end value.
 * Not a reflected-JSON struct: LithosConvert reads it with a custom rule.
 */
USTRUCT()
struct LITHOS_API FLithosValue
{
	GENERATED_BODY()

	/** The value when there are no keys. */
	UPROPERTY()
	float Constant = 0.f;

	UPROPERTY()
	TArray<FLithosCurveKey> Keys;

	/** What the curve is read over ("Distance", "Charge"); None for a constant. */
	UPROPERTY()
	FName Input;

	UPROPERTY()
	ELithosCurveInterp Interpolation = ELithosCurveInterp::Linear;

	FLithosValue() = default;
	FLithosValue(float InConstant) : Constant(InConstant) {}

	bool IsCurve() const { return Keys.Num() > 0; }

	/** The value at X; X is ignored for a constant. */
	float Evaluate(float X) const;
};

namespace Lithos
{
	/**
	 * Bake helper: reports an error when Value is a curve over an input that is not in Allowed (or has no input at all).
	 * @param Field Name used in the message, e.g. "Falloff".
	 */
	LITHOS_API bool CheckValueInput(const FLithosValue& Value, const FString& Field, const TArray<FName>& Allowed, TArray<FString>& OutMessages);

	/** Plain data only: safe to build in a static initializer. */
	struct FValueInputsDecl
	{
		/** The struct's StaticStruct, called on first lookup rather than during static init. */
		UScriptStruct* (*GetStruct)() = nullptr;
		const TCHAR* Field = nullptr;
		/** Comma separated, e.g. "Distance,Charge". */
		const TCHAR* InputsCsv = nullptr;
	};

	/** Adds a declaration on construction and takes it off on destruction (module unload). Use LITHOS_VALUE_INPUTS. */
	class LITHOS_API FValueInputsRegistrar
	{
	public:
		explicit FValueInputsRegistrar(const FValueInputsDecl& InDecl);
		~FValueInputsRegistrar();
		FValueInputsRegistrar(const FValueInputsRegistrar&) = delete;
		FValueInputsRegistrar& operator=(const FValueInputsRegistrar&) = delete;

	private:
		const FValueInputsDecl Decl;
	};

	/**
	 * The inputs the FLithosValue (or TArray or string-keyed TMap of them) field Field of Struct allows, as declared with LITHOS_VALUE_INPUTS
	 * (T-1172). Struct is the struct that declares the field (FProperty::GetOwnerStruct), so a declaration made through a derived
	 * struct still applies. False when the field declares none (it then accepts any input). The one source for the schema, the
	 * bake check and an editor dropdown.
	 */
	LITHOS_API bool GetValueInputs(const UStruct* Struct, FName Field, TArray<FName>& OutInputs);

	/**
	 * Runs CheckValueInput on every declared FLithosValue field of the instance: plain fields, arrays and maps of values, nested structs and
	 * arrays and maps of structs. Messages name the field as a path ("Spread.HeatToSpread", "Stages[1]", "Values[\"Set.MaxHealth\"]"). Fields without a declaration are not
	 * checked. The registry runs it on every record before the type's bake step, so bake functions need not call it.
	 */
	LITHOS_API bool CheckDeclaredValueInputs(const UStruct* Struct, const void* Instance, TArray<FString>& OutMessages);
}

/**
 * Declares once which inputs an FLithosValue field allows, in the .cpp of the struct (T-1172):
 *
 *     LITHOS_VALUE_INPUTS(FRockWeaponSpreadConfig, HeatToSpread, "Heat")
 *
 * The schema (editor) and the registry's bake check (every build) both read it. Struct is the USTRUCT's unqualified C++ name and
 * FieldName must be one of its FLithosValue, TArray<FLithosValue> or string-keyed TMap<..., FLithosValue> (T-360) members, both checked at compile time. Declaring the same
 * field twice in one file (or one unity blob) is a compile error.
 */
#define LITHOS_VALUE_INPUTS(Struct, FieldName, InputsCsvText) 	static_assert(std::is_same_v<decltype(Struct::FieldName), FLithosValue> || std::is_same_v<decltype(Struct::FieldName), TArray<FLithosValue>> || std::is_same_v<decltype(Struct::FieldName), TMap<FName, FLithosValue>> || std::is_same_v<decltype(Struct::FieldName), TMap<FString, FLithosValue>>, 		"LITHOS_VALUE_INPUTS: " #Struct "::" #FieldName " must be an FLithosValue, a TArray<FLithosValue> or a TMap<FName or FString, FLithosValue>"); 	const ::Lithos::FValueInputsRegistrar GLithosValueInputs_##Struct##_##FieldName(::Lithos::FValueInputsDecl{ &Struct::StaticStruct, TEXT(#FieldName), TEXT(InputsCsvText) });
