// Copyright Broken Rock Studios LLC. All Rights Reserved.

#include "HAL/FileManager.h"
#include "Misc/CoreDelegates.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "LithosAssetSet.h"
#include "LithosExample.h"
#include "LithosRegistry.h"
#include "LithosReload.h"
#include "LithosTypeRegistrar.h"

#if WITH_EDITOR
#include "Containers/Ticker.h"
#include "DirectoryWatcherModule.h"
#include "IDirectoryWatcher.h"
#endif

/**
 * Registers the Data roots: the game's Content/Data first, then Data folders of plugins as their content paths mount.
 * Types declared with LITHOS_DEFINE_TYPE (the example and asset sets here) move into the registry at startup and again whenever
 * the module list changes, so a module that loads later, reloads or unloads needs no central call (T-248). Types a module still
 * registers by hand are left alone; whoever registers by hand calls FLithosRegistry::Get().Rebuild() afterwards.
 */
class FLithosModule : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		FLithosRegistry& Registry = FLithosRegistry::Get();
		FString TypeError;
		if (!Lithos::RegisterBuiltInTypes(Registry, TypeError))
		{
			UE_LOG(LogTemp, Error, TEXT("Lithos: built-in type refused: %s"), *TypeError);
		}
		Registry.AddRootDirectory(TEXT("Game"), Lithos::PriorityCore, FPaths::ProjectContentDir() / TEXT("Data"));
#if WITH_EDITOR
		Watch(FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir() / TEXT("Data")));
#endif

		TArray<FString> MountedRoots;
		FPackageName::QueryRootContentPaths(MountedRoots);
		for (const FString& MountedRoot : MountedRoots)
		{
			FString ContentPath;
			if (FPackageName::TryConvertLongPackageNameToFilename(MountedRoot, ContentPath))
			{
				AddPluginRoot(MountedRoot, ContentPath);
			}
		}
		MountHandle = FPackageName::OnContentPathMounted().AddRaw(this, &FLithosModule::AddPluginRoot);

		// Types of modules loaded so far, then of every module loaded or unloaded later. Until engine init is done nothing rebuilds
		// on change: the game does its one Rebuild() at post engine init, so startup does not re-read the Data folders per module.
		SyncTypes(false);
		ModulesHandle = FModuleManager::Get().OnModulesChanged().AddRaw(this, &FLithosModule::OnModulesChanged);
		PostEngineInitHandle = FCoreDelegates::GetOnPostEngineInit().AddLambda([this]() { bEngineInitialized = true; });
	}

	virtual void ShutdownModule() override
	{
		FModuleManager::Get().OnModulesChanged().Remove(ModulesHandle);
		FPackageName::OnContentPathMounted().Remove(MountHandle);
#if WITH_EDITOR
		if (FDirectoryWatcherModule* Module = FModuleManager::GetModulePtr<FDirectoryWatcherModule>("DirectoryWatcher"))
		{
			for (const TPair<FString, FDelegateHandle>& Watch : Watches)
			{
				Module->Get()->UnregisterDirectoryChangedCallback_Handle(Watch.Key, Watch.Value);
			}
		}
		Watches.Empty();
		FTSTicker::GetCoreTicker().RemoveTicker(DebounceHandle);
#endif
	}

private:
	FDelegateHandle MountHandle;
	FDelegateHandle ModulesHandle;
	FDelegateHandle PostEngineInitHandle;
	bool bEngineInitialized = false;
	/** Types this module registered from LITHOS_DEFINE_TYPE, so it can remove them when their module unloads. */
	TSet<FName> OwnedTypes;
	int32 NextPluginPriority = Lithos::PriorityPlugin;

#if WITH_EDITOR
	TMap<FString, FDelegateHandle> Watches;
	FTSTicker::FDelegateHandle DebounceHandle;

	void Watch(const FString& Directory)
	{
		if (Watches.Contains(Directory))
		{
			return;
		}
		FDirectoryWatcherModule& Module = FModuleManager::LoadModuleChecked<FDirectoryWatcherModule>("DirectoryWatcher");
		FDelegateHandle Handle;
		Module.Get()->RegisterDirectoryChangedCallback_Handle(Directory,
			IDirectoryWatcher::FDirectoryChanged::CreateRaw(this, &FLithosModule::OnFilesChanged), Handle);
		Watches.Add(Directory, Handle);
	}

	/** Reloads (listeners bind OnReloaded), once the burst of file events of one save has passed. */
	void OnFilesChanged(const TArray<FFileChangeData>& Changes)
	{
		bool bRelevant = false;
		for (const FFileChangeData& Change : Changes)
		{
			bRelevant |= Change.Filename.EndsWith(TEXT(".jsonc"));
		}
		if (!bRelevant || DebounceHandle.IsValid())
		{
			return;
		}
		DebounceHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([this](float)
		{
			DebounceHandle.Reset();
			Lithos::ReloadAndLog(FLithosRegistry::Get());
			return false;
		}), 0.3f);
	}
#endif

	void SyncTypes(bool bRebuildOnChange)
	{
		FString TypeError;
		FLithosRegistry& Registry = FLithosRegistry::Get();
		if (Lithos::SyncSelfRegisteredTypes(Registry, OwnedTypes, TypeError) && bRebuildOnChange)
		{
			// A module loaded or unloaded after startup: re-read so records of the new type build, records of a gone type drop.
			Registry.Rebuild();
		}
	}

	void OnModulesChanged(FName, EModuleChangeReason)
	{
		SyncTypes(bEngineInitialized);
	}

	void AddPluginRoot(const FString& AssetPath, const FString& FileSystemPath)
	{
		if (AssetPath.StartsWith(TEXT("/Game")) || AssetPath.StartsWith(TEXT("/Engine")) || AssetPath.StartsWith(TEXT("/Temp")))
		{
			return;
		}
		const FString DataDirectory = FileSystemPath / TEXT("Data");
		if (IFileManager::Get().DirectoryExists(*DataDirectory))
		{
			FString Name = AssetPath;
			Name.RemoveFromStart(TEXT("/"));
			Name.RemoveFromEnd(TEXT("/"));
			FLithosRegistry::Get().AddRootDirectory(FName(*Name), NextPluginPriority++, DataDirectory);
#if WITH_EDITOR
			Watch(FPaths::ConvertRelativePathToFull(DataDirectory));
#endif
		}
	}
};

IMPLEMENT_MODULE(FLithosModule, Lithos)
