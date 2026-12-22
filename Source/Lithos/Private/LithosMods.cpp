// Copyright Broken Rock Studios LLC. All Rights Reserved.

#include "LithosMods.h"

#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "LithosJson.h"
#include "LithosRegistry.h"

DEFINE_LOG_CATEGORY_STATIC(LogLithosMods, Log, All);

namespace LithosModsPrivate
{
	bool IsSafeModName(const FString& Name)
	{
		if (Name.IsEmpty())
		{
			return false;
		}
		for (const TCHAR Char : Name)
		{
			if (!FChar::IsAlnum(Char) && Char != TEXT('_') && Char != TEXT('-'))
			{
				return false;
			}
		}
		return true;
	}

	void Skip(Lithos::FModRootsReport& Report, const FString& ModName, const TCHAR* Reason)
	{
		const FString Line = FString::Printf(TEXT("%s: %s"), *ModName, Reason);
		UE_LOG(LogLithosMods, Log, TEXT("Mod skipped, %s"), *Line);
		Report.Skipped.Add(Line);
	}
}

FName Lithos::ModRootName(const FString& ModName)
{
	return FName(*(TEXT("Mod.") + ModName));
}

Lithos::FModRootsReport Lithos::AddModRoots(FLithosRegistry& Registry, const FString& ModsFolder, const FString& EnabledFile)
{
	FModRootsReport Report;

	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *EnabledFile))
	{
		UE_LOG(LogLithosMods, Log, TEXT("No mod list at %s, no mods loaded"), *EnabledFile);
		return Report;
	}

	FRockJsonNode Root;
	TArray<FLithosError> Errors;
	if (!ParseJsonc(Text, FName(*EnabledFile), Root, Errors))
	{
		for (const FLithosError& Error : Errors)
		{
			UE_LOG(LogLithosMods, Warning, TEXT("%s"), *Error.ToString());
		}
		UE_LOG(LogLithosMods, Warning, TEXT("Mod list %s is not valid, no mods loaded"), *EnabledFile);
		return Report;
	}

	for (int32 Index = 0; Index < Root.Keys.Num(); ++Index)
	{
		const FString& ModName = Root.Keys[Index];
		const FRockJsonNode& Value = Root.Items[Index];
		if (Value.Type != FRockJsonNode::EType::Bool)
		{
			LithosModsPrivate::Skip(Report, ModName, TEXT("its entry in the mod list is not true or false"));
			continue;
		}
		if (!Value.bBool)
		{
			LithosModsPrivate::Skip(Report, ModName, TEXT("disabled in the mod list"));
			continue;
		}
		if (!LithosModsPrivate::IsSafeModName(ModName))
		{
			LithosModsPrivate::Skip(Report, ModName, TEXT("the name may only hold letters, digits, _ and -"));
			continue;
		}
		const FString DataDirectory = FPaths::Combine(ModsFolder, ModName, TEXT("Data"));
		if (!IFileManager::Get().DirectoryExists(*DataDirectory))
		{
			LithosModsPrivate::Skip(Report, ModName, *FString::Printf(TEXT("no Data folder at %s"), *DataDirectory));
			continue;
		}
		if (Report.Added.Num() >= MaxModRoots)
		{
			LithosModsPrivate::Skip(Report, ModName, TEXT("over the mod limit"));
			continue;
		}

		const FName RootName = ModRootName(ModName);
		const int32 Files = Registry.AddRootDirectory(RootName, PriorityMod + Report.Added.Num(), DataDirectory);
		UE_LOG(LogLithosMods, Log, TEXT("Mod %s added as %s (%d files)"), *ModName, *RootName.ToString(), Files);
		Report.Added.Add(RootName);
	}
	return Report;
}

Lithos::FModRootsReport Lithos::AddModRoots(FLithosRegistry& Registry)
{
	return AddModRoots(Registry, FPaths::ProjectSavedDir() / TEXT("Mods"), FPaths::ProjectSavedDir() / TEXT("Mods.jsonc"));
}
