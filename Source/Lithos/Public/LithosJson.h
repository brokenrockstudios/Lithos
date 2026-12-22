// Copyright Broken Rock Studios LLC. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

#define UE_API LITHOS_API

/** One problem found while loading or building records. Line is 1-based, 0 when the problem has no position. */
struct FLithosError
{
	FString File;
	int32 Line = 0;
	FString Record;
	FString Message;

	FString ToString() const
	{
		FString Out = File;
		if (Line > 0)
		{
			Out += FString::Printf(TEXT("(%d)"), Line);
		}
		if (!Record.IsEmpty())
		{
			Out += FString::Printf(TEXT(" [%s]"), *Record);
		}
		return Out + TEXT(": ") + Message;
	}
};

/**
 * A parsed JSONC value that remembers where it came from. The engine's own JSON tree loses duplicate keys and positions, and
 * has no comment support, so records are parsed into this instead. The positions are what the record editor needs later.
 */
struct FRockJsonNode
{
	enum class EType : uint8 { Null, Bool, Number, String, Array, Object };

	EType Type = EType::Null;
	bool bBool = false;
	double Number = 0.0;
	FString String;
	/** Array items, or object values in file order (parallel to Keys). */
	TArray<FRockJsonNode> Items;
	TArray<FString> Keys;
	FName File;
	int32 Line = 0;
	/** Character range of the value's text in its file: [Begin, End). -1 for a node built in memory. Kept through merges, so it is only meaningful together with File. */
	int32 Begin = -1;
	int32 End = -1;
	/** Objects only, parallel to Keys (empty for a node built in memory): offset of each field name's opening quote. */
	TArray<int32> KeyBegins;

	bool IsObject() const { return Type == EType::Object; }
	UE_API const FRockJsonNode* FindField(const FString& Key) const;
	UE_API int32 FindFieldIndex(const FString& Key) const;
	static UE_API const TCHAR* TypeName(EType Type);

	/** Removes a field of an object; no-op when absent. */
	UE_API void RemoveField(const FString& Key);
	/** Sets or appends a field of an object. */
	UE_API void SetField(const FString& Key, const FRockJsonNode& Value);
};

namespace Lithos
{
	/** Parse limits: a record is data, never code, and mods may later send text to a client. */
	constexpr int32 MaxJsonDepth = 64;

	/**
	 * Parses JSONC: JSON plus `//` and block comments and optional trailing commas. The top level must be an object.
	 * Duplicate object keys, malformed text and over-deep nesting are reported with a line; on any error nothing usable is returned.
	 * @return true when OutRoot is valid and no error was added.
	 */
	UE_API bool ParseJsonc(const FString& Text, FName File, FRockJsonNode& OutRoot, TArray<FLithosError>& OutErrors);

	/** Deep merge: objects merge key by key, everything else (arrays included) is replaced by Over. */
	UE_API void MergeJson(FRockJsonNode& Base, const FRockJsonNode& Over);

	/** Writes a node back as indented JSON (a tab per level; comments are not kept). For display, not for saving records. */
	UE_API FString ToJsonText(const FRockJsonNode& Node);
}

#undef UE_API
