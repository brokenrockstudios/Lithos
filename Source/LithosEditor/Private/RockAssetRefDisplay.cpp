// Copyright Broken Rock Studios LLC. All Rights Reserved.

#include "RockAssetRefDisplay.h"

#include "Misc/ConfigCacheIni.h"

namespace RockAssetRefDisplayPrivate
{
	const TCHAR* const ConfigSection = TEXT("Lithos.RecordEditor");
	const TCHAR* const ConfigKey = TEXT("AssetRefDisplay");
}

namespace LithosEditor
{
	ERockAssetRefDisplay NextAssetRefDisplay(ERockAssetRefDisplay Mode)
	{
		switch (Mode)
		{
		case ERockAssetRefDisplay::Source: return ERockAssetRefDisplay::Path;
		case ERockAssetRefDisplay::Path: return ERockAssetRefDisplay::Both;
		default: return ERockAssetRefDisplay::Source;
		}
	}

	bool IsSingleRow(ERockAssetRefDisplay Mode)
	{
		return Mode != ERockAssetRefDisplay::Both;
	}

	const TCHAR* AssetRefDisplayName(ERockAssetRefDisplay Mode)
	{
		switch (Mode)
		{
		case ERockAssetRefDisplay::Source: return TEXT("Source");
		case ERockAssetRefDisplay::Path: return TEXT("Path");
		default: return TEXT("Both");
		}
	}

	ERockAssetRefDisplay ParseAssetRefDisplay(const FString& Name)
	{
		for (const ERockAssetRefDisplay Mode : { ERockAssetRefDisplay::Source, ERockAssetRefDisplay::Path, ERockAssetRefDisplay::Both })
		{
			if (Name.Equals(AssetRefDisplayName(Mode), ESearchCase::IgnoreCase))
			{
				return Mode;
			}
		}
		return ERockAssetRefDisplay::Both;
	}

	ERockAssetRefDisplay GetAssetRefDisplay()
	{
		FString Name;
		if (GConfig)
		{
			GConfig->GetString(RockAssetRefDisplayPrivate::ConfigSection, RockAssetRefDisplayPrivate::ConfigKey, Name, GEditorPerProjectIni);
		}
		return ParseAssetRefDisplay(Name);
	}

	void SetAssetRefDisplay(ERockAssetRefDisplay Mode)
	{
		if (GConfig)
		{
			GConfig->SetString(RockAssetRefDisplayPrivate::ConfigSection, RockAssetRefDisplayPrivate::ConfigKey, AssetRefDisplayName(Mode), GEditorPerProjectIni);
		}
		OnAssetRefDisplayChanged().Broadcast();
	}

	FSimpleMulticastDelegate& OnAssetRefDisplayChanged()
	{
		static FSimpleMulticastDelegate Delegate;
		return Delegate;
	}
}
