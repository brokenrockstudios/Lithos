// Copyright Broken Rock Studios LLC. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * How the record editor draws an FRockAssetRef (T-1270). One mode for every asset-ref row of every record editor window, kept in the
 * per-user editor config. The Slate part is FRockAssetRefCustomization (LithosEditor, Private); the choices below are plain so tests
 * need no Slate.
 */
enum class ERockAssetRefDisplay : uint8
{
	/** One row: the text as written in the record. */
	Source,
	/** One row: the resolved path, drawn as the usual asset picker. */
	Path,
	/** Two child rows under an expandable header, Path and Source (the engine's default struct layout). */
	Both,
};

namespace LithosEditor
{
	/** The mode the toggle goes to next: Source, Path, Both, then Source again. */
	LITHOSEDITOR_API ERockAssetRefDisplay NextAssetRefDisplay(ERockAssetRefDisplay Mode);

	/** True for the one-row modes: the field has no child rows and so no expand arrow. */
	LITHOSEDITOR_API bool IsSingleRow(ERockAssetRefDisplay Mode);

	/** The name written to the config and shown on the toggle ("Source", "Path", "Both"). */
	LITHOSEDITOR_API const TCHAR* AssetRefDisplayName(ERockAssetRefDisplay Mode);

	/** The mode named Name (case-insensitive), or Both (the engine's own layout) for an empty or unknown name. */
	LITHOSEDITOR_API ERockAssetRefDisplay ParseAssetRefDisplay(const FString& Name);

	/** The current mode, from the per-user editor config (`[Lithos.RecordEditor] AssetRefDisplay`). Both when never set. */
	LITHOSEDITOR_API ERockAssetRefDisplay GetAssetRefDisplay();

	/** Stores the mode in the per-user editor config and tells every open record editor (OnAssetRefDisplayChanged). */
	LITHOSEDITOR_API void SetAssetRefDisplay(ERockAssetRefDisplay Mode);

	/** Broadcast by SetAssetRefDisplay; each record editor window refreshes its rows. */
	LITHOSEDITOR_API FSimpleMulticastDelegate& OnAssetRefDisplayChanged();
}
