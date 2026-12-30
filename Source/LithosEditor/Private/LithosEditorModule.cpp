// Copyright Broken Rock Studios LLC. All Rights Reserved.

#include "ContentBrowserDataSubsystem.h"
#include "HAL/FileManager.h"
#include "IContentBrowserDataModule.h"
#include "Misc/CoreDelegates.h"
#include "Misc/CommandLine.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "PropertyEditorModule.h"
#include "LithosId.h"
#include "LithosIdCustomization.h"
#include "LithosContentSource.h"
#include "LithosCook.h"
#include "LithosFileDataSource.h"
#include "LithosRegistry.h"
#include "UObject/ICookInfo.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"

DEFINE_LOG_CATEGORY_STATIC(LogLithosCook, Log, All);

/** Shows the game's `Content/Data` in the Content Browser as read-only typed records (T-231), and adds what they reference to a cook (T-785). */
class FLithosEditorModule : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		// Before the return below: the cooker is a commandlet.
		ModifyCookHandle = UE::Cook::FDelegates::ModifyCook.AddStatic(&FLithosEditorModule::AddToCook);
		if (!GIsEditor || IsRunningCommandlet())
		{
			return;
		}
		DataSource.Reset(NewObject<ULithosFileDataSource>(GetTransientPackage(), "LithosFiles"));
		DataSource->Initialize(LithosEditor::MakeFileConfig(FLithosRegistry::Get()));
		DataSource->Configure(&FLithosRegistry::Get(), LithosEditor::MakeSourceControlFileAccess());

		const FString DataDirectory = FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir() / TEXT("Data"));
		if (IFileManager::Get().DirectoryExists(*DataDirectory))
		{
			DataSource->AddFileMount(TEXT("/Game/Data"), DataDirectory);
		}

		// Plugins with a Data folder: those already mounted, then each that mounts or unmounts later (T-295).
		TArray<FString> MountedRoots;
		FPackageName::QueryRootContentPaths(MountedRoots);
		for (const FString& MountedRoot : MountedRoots)
		{
			FString ContentPath;
			if (FPackageName::TryConvertLongPackageNameToFilename(MountedRoot, ContentPath))
			{
				AddContentPath(MountedRoot, ContentPath);
			}
		}
		MountHandle = FPackageName::OnContentPathMounted().AddRaw(this, &FLithosEditorModule::AddContentPath);
		DismountHandle = FPackageName::OnContentPathDismounted().AddRaw(this, &FLithosEditorModule::RemoveContentPath);

		FPropertyEditorModule& PropertyEditor = FModuleManager::LoadModuleChecked<FPropertyEditorModule>("PropertyEditor");
		PropertyEditor.RegisterCustomPropertyTypeLayout(FLithosId::StaticStruct()->GetFName(), FOnGetPropertyTypeCustomizationInstance::CreateStatic(&FLithosIdCustomization::MakeInstance));

		// Registering makes a source available, not active: the engine lists the active ones in `EnabledDataSources` (BaseEditor.ini; PortableObjectData is there).
		// Activating here keeps it out of the project's config.
		FCoreDelegates::OnPostEngineInit.AddRaw(this, &FLithosEditorModule::Activate);
	}

	virtual void ShutdownModule() override
	{
		UE::Cook::FDelegates::ModifyCook.Remove(ModifyCookHandle);
		FCoreDelegates::OnPostEngineInit.RemoveAll(this);
		FPackageName::OnContentPathMounted().Remove(MountHandle);
		FPackageName::OnContentPathDismounted().Remove(DismountHandle);
		if (FPropertyEditorModule* PropertyEditor = FModuleManager::GetModulePtr<FPropertyEditorModule>("PropertyEditor"))
		{
			if (UScriptStruct* Struct = FLithosId::StaticStruct())
			{
				PropertyEditor->UnregisterCustomPropertyTypeLayout(Struct->GetFName());
			}
		}
		DataSource.Reset();
	}

private:
	static void AddToCook(UE::Cook::ICookInfo&, TArray<UE::Cook::FPackageCookRule>& Rules)
	{
		const FLithosRegistry& Registry = FLithosRegistry::Get();
		const TArray<FName> Packages = LithosEditor::CollectCookPackages(Registry);
		for (const FName Package : Packages)
		{
			UE::Cook::FPackageCookRule& Rule = Rules.AddDefaulted_GetRef();
			Rule.PackageName = Package;
			Rule.InstigatorName = TEXT("Lithos");
			Rule.CookRule = UE::Cook::EPackageCookRule::AddToCook;
		}
		UE_LOG(LogLithosCook, Display, TEXT("Cook: added %d packages that records name (%d definitions)"), Packages.Num(), Registry.NumDefinitions());
		if (Registry.HasErrors())
		{
			UE_LOG(LogLithosCook, Warning, TEXT("Cook: %d record errors; the assets those records name are not added to the cook"), Registry.GetErrors().Num());
		}
	}

	void AddContentPath(const FString& AssetPath, const FString& FileSystemPath)
	{
		FName MountPath;
		FString DiskPath;
		if (DataSource && LithosEditor::FindDataMount(AssetPath, FileSystemPath, MountPath, DiskPath))
		{
			DataSource->AddFileMount(MountPath, DiskPath);
			PluginMounts.Add(AssetPath, MountPath);
		}
	}

	void RemoveContentPath(const FString& AssetPath, const FString& FileSystemPath)
	{
		FName MountPath;
		if (DataSource && PluginMounts.RemoveAndCopyValue(AssetPath, MountPath))
		{
			DataSource->RemoveFileMount(MountPath);
		}
	}

	void Activate()
	{
		if (DataSource)
		{
			if (UContentBrowserDataSubsystem* Subsystem = IContentBrowserDataModule::Get().GetSubsystem())
			{
				Subsystem->ActivateDataSource(DataSource->GetFName());
			}
		}
	}

	TStrongObjectPtr<ULithosFileDataSource> DataSource;
	TMap<FString, FName> PluginMounts; // content path ("/MyPlugin/") to its mount
	FDelegateHandle ModifyCookHandle;
	FDelegateHandle MountHandle;
	FDelegateHandle DismountHandle;
};

IMPLEMENT_MODULE(FLithosEditorModule, LithosEditor)
