// Copyright Broken Rock Studios LLC. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "LithosJson.h"

namespace Lithos
{
	/**
	 * Builders for FRockJsonNode values made in memory (the schema writer, the record editor). One copy for the module: a private
	 * copy per .cpp in an anonymous namespace redefines the same name once the module compiles as a unity file.
	 */
	inline FRockJsonNode MakeNode(FRockJsonNode::EType Type)
	{
		FRockJsonNode Node;
		Node.Type = Type;
		return Node;
	}

	inline FRockJsonNode MakeObject()
	{
		return MakeNode(FRockJsonNode::EType::Object);
	}

	inline FRockJsonNode MakeArray()
	{
		return MakeNode(FRockJsonNode::EType::Array);
	}

	inline FRockJsonNode MakeString(const FString& Value)
	{
		FRockJsonNode Node = MakeNode(FRockJsonNode::EType::String);
		Node.String = Value;
		return Node;
	}

	inline FRockJsonNode MakeNumber(double Value)
	{
		FRockJsonNode Node = MakeNode(FRockJsonNode::EType::Number);
		Node.Number = Value;
		return Node;
	}

	inline FRockJsonNode MakeBool(bool bValue)
	{
		FRockJsonNode Node = MakeNode(FRockJsonNode::EType::Bool);
		Node.bBool = bValue;
		return Node;
	}

	/** Appends a field to an object without looking for an existing one (SetField replaces; this keeps file order and duplicates). */
	inline void AddField(FRockJsonNode& Object, const FString& Key, FRockJsonNode Value)
	{
		Object.Keys.Add(Key);
		Object.Items.Add(MoveTemp(Value));
	}
}
