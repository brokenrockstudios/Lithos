// Copyright Broken Rock Studios LLC. All Rights Reserved.

#include "LithosTestTypes.h"

#include "GameplayTagsManager.h"
#include "Modules/ModuleManager.h"

namespace LithosTest
{
	const FName TagAlpha = TEXT("Test.Lithos.Alpha");
}

// Native tags added outside a Runtime module use the legacy AddNativeGameplayTag path (see RockCoreTests).
class FLithosTestsModule : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		UGameplayTagsManager::Get().AddNativeGameplayTag(LithosTest::TagAlpha, TEXT("LithosTests tag"));
	}
};

IMPLEMENT_MODULE(FLithosTestsModule, LithosTests)
