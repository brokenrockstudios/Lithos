// Copyright Broken Rock Studios LLC. All Rights Reserved.

#include "LithosRegistry.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "CQTest.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Internationalization/Culture.h"
#include "Internationalization/Internationalization.h"
#include "Internationalization/TextLocalizationManager.h"

/**
 * Record text through the engine's localization (T-1188, evidence T-1141): a registry with EnableEngineText fills a runtime string
 * table and the Lithos localized text source, so FText from FindText(Key) follows a language change and a reload, a copy made
 * earlier included. Each test uses its own registry and table id; destroying it puts the live entries back to the source strings.
 *
 * The editor keeps game text native unless game localization is forced (Epic's rule, decision T-1189), so the tests turn on the
 * engine's own `Localization.ForceLoadGameLocalizationInEditor` and switch the editor process's language (about 0.7 s per switch:
 * the engine reloads its own text too).
 */
namespace LithosEngineTextTestsPrivate
{
	const FName EngineTextTestTable(TEXT("LithosTestText"));
	const FName EngineTextGameRoot(TEXT("Game"));
	const FName EngineTextModRoot(TEXT("Mod"));
	const TCHAR* EngineTextForceCVar = TEXT("Localization.ForceLoadGameLocalizationInEditor");

	IConsoleVariable* EngineTextForceGameLoc()
	{
		return IConsoleManager::Get().FindConsoleVariable(EngineTextForceCVar);
	}

	FString EngineTextFile(std::initializer_list<TPair<const TCHAR*, const TCHAR*>> Strings)
	{
		TArray<FString> Lines;
		for (const TPair<const TCHAR*, const TCHAR*>& Pair : Strings)
		{
			Lines.Add(FString::Printf(TEXT("\"%s\": \"%s\""), Pair.Key, Pair.Value));
		}
		return TEXT("{ ") + FString::Join(Lines, TEXT(", ")) + TEXT(" }");
	}
}
using namespace LithosEngineTextTestsPrivate;

TEST_CLASS(LithosEngineTextTests, "BRS.Lithos.EngineText")
{
	TUniquePtr<FLithosRegistry> Registry;
	FString LanguageBefore;
	bool bForceBefore = false;

	BEFORE_EACH()
	{
		LanguageBefore = FInternationalization::Get().GetCurrentLanguage()->GetName();
		ASSERT_THAT(IsNotNull(EngineTextForceGameLoc()));
		bForceBefore = EngineTextForceGameLoc()->GetBool();
		EngineTextForceGameLoc()->Set(true, ECVF_SetByCode);
		Registry = MakeUnique<FLithosRegistry>();
		Registry->SetLoadWarnMs(0);
		Registry->AddRoot(EngineTextGameRoot, 0);
		Registry->AddRoot(EngineTextModRoot, 500);
		Registry->EnableEngineText(EngineTextTestTable);
	}

	AFTER_EACH()
	{
		// First, so its live entries go back to the source strings before the next test reads the same keys.
		Registry.Reset();
		EngineTextForceGameLoc()->Set(bForceBefore, ECVF_SetByCode);
		FInternationalization::Get().SetCurrentLanguage(LanguageBefore);
		FTextLocalizationManager::Get().WaitForAsyncTasks();
	}

	void SwitchLanguage(const TCHAR* Culture)
	{
		ASSERT_THAT(IsTrue(FInternationalization::Get().SetCurrentLanguage(Culture)));
		FTextLocalizationManager::Get().WaitForAsyncTasks();
	}

	void Add(FName Root, const TCHAR* Culture, const FString& File)
	{
		Registry->AddSource(Root, FString::Printf(TEXT("Text/%s.jsonc"), Culture), File);
	}

	/** The usual three languages: Rifle in all of them, Bow in German only. */
	void AddRifleAndBow()
	{
		Add(EngineTextGameRoot, TEXT("en"), EngineTextFile({ { TEXT("Item.Rifle.Name"), TEXT("Rifle") }, { TEXT("Item.Bow.Name"), TEXT("Bow") } }));
		Add(EngineTextGameRoot, TEXT("fr"), EngineTextFile({ { TEXT("Item.Rifle.Name"), TEXT("Fusil") } }));
		Add(EngineTextGameRoot, TEXT("de"), EngineTextFile({ { TEXT("Item.Rifle.Name"), TEXT("Gewehr") }, { TEXT("Item.Bow.Name"), TEXT("Bogen") } }));
	}

	TEST_METHOD(FindText_KeyInAFile_IsTableText_KeyInNoFile_IsCultureInvariant)
	{
		AddRifleAndBow();
		ASSERT_THAT(IsTrue(Registry->Build()));
		const FText Rifle = Registry->FindText(FName("Item.Rifle.Name"));
		ASSERT_THAT(IsTrue(Rifle.IsFromStringTable()));
		ASSERT_THAT(AreEqual(FString(TEXT("Rifle")), Rifle.ToString()));
		const FText Missing = Registry->FindText(FName("Item.Nothing.Name"));
		ASSERT_THAT(IsTrue(Missing.IsCultureInvariant()));
		ASSERT_THAT(AreEqual(FString(TEXT("[Item.Nothing.Name]")), Missing.ToString()));
		// The overload with explicit languages answers for those languages, not the game's, so it stays culture-invariant.
		ASSERT_THAT(IsTrue(Registry->FindText(FName("Item.Rifle.Name"), TArray<FString>{ FString(TEXT("fr")) }).IsCultureInvariant()));
	}

	TEST_METHOD(CachedCopy_FollowsALanguageSwitch)
	{
		AddRifleAndBow();
		ASSERT_THAT(IsTrue(Registry->Build()));
		SwitchLanguage(TEXT("en"));
		// A copy made before the switch, as a definition field or a UMG property holds it: FText copies share one text history.
		const FText Cached = Registry->FindText(FName("Item.Rifle.Name"));
		const FText Invariant = Registry->FindText(FName("Item.Rifle.Name"), TArray<FString>{ FString(TEXT("en")) });

		SwitchLanguage(TEXT("fr"));
		ASSERT_THAT(AreEqual(FString(TEXT("Fusil")), Cached.ToString()));
		ASSERT_THAT(AreEqual(FString(TEXT("Rifle")), Invariant.ToString()));
		SwitchLanguage(TEXT("de"));
		ASSERT_THAT(AreEqual(FString(TEXT("Gewehr")), Cached.ToString()));
		SwitchLanguage(TEXT("en"));
		ASSERT_THAT(AreEqual(FString(TEXT("Rifle")), Cached.ToString()));
	}

	TEST_METHOD(LanguageSwitch_EveryKeyGetsAnEntry_SoALanguageWithoutTheKeyShowsTheSource)
	{
		// A language load never drops a live entry: if French added nothing for Bow, the German string would stay.
		AddRifleAndBow();
		ASSERT_THAT(IsTrue(Registry->Build()));
		const FText Bow = Registry->FindText(FName("Item.Bow.Name"));
		SwitchLanguage(TEXT("de"));
		ASSERT_THAT(AreEqual(FString(TEXT("Bogen")), Bow.ToString()));
		SwitchLanguage(TEXT("fr"));
		ASSERT_THAT(AreEqual(FString(TEXT("Bow")), Bow.ToString()));
	}

	TEST_METHOD(RegionalLanguage_FallsBackToItsParentLanguage_ThenToTheSource)
	{
		Add(EngineTextGameRoot, TEXT("en"), EngineTextFile({ { TEXT("Item.Rifle.Name"), TEXT("Rifle") }, { TEXT("Item.Bow.Name"), TEXT("Bow") } }));
		Add(EngineTextGameRoot, TEXT("pt"), EngineTextFile({ { TEXT("Item.Rifle.Name"), TEXT("Fuzil") } }));
		ASSERT_THAT(IsTrue(Registry->Build()));
		const FText Rifle = Registry->FindText(FName("Item.Rifle.Name"));
		const FText Bow = Registry->FindText(FName("Item.Bow.Name"));
		SwitchLanguage(TEXT("pt-BR"));
		ASSERT_THAT(AreEqual(FString(TEXT("Fuzil")), Rifle.ToString()));
		ASSERT_THAT(AreEqual(FString(TEXT("Bow")), Bow.ToString()));
	}

	TEST_METHOD(RootPriority_DecidesTheString_InEveryLanguage)
	{
		AddRifleAndBow();
		Add(EngineTextModRoot, TEXT("en"), EngineTextFile({ { TEXT("Item.Rifle.Name"), TEXT("Mod Rifle") } }));
		Add(EngineTextModRoot, TEXT("fr"), EngineTextFile({ { TEXT("Item.Rifle.Name"), TEXT("Fusil du mod") } }));
		ASSERT_THAT(IsTrue(Registry->Build()));
		const FText Rifle = Registry->FindText(FName("Item.Rifle.Name"));
		ASSERT_THAT(AreEqual(FString(TEXT("Mod Rifle")), Rifle.ToString()));
		SwitchLanguage(TEXT("fr"));
		ASSERT_THAT(AreEqual(FString(TEXT("Fusil du mod")), Rifle.ToString()));
		// A language the mod lacks falls to the game's own file of that language before the default language.
		SwitchLanguage(TEXT("de"));
		ASSERT_THAT(AreEqual(FString(TEXT("Gewehr")), Rifle.ToString()));
	}

	TEST_METHOD(NoDefaultLanguageString_SourceIsTheKey_TranslationStillShows)
	{
		Add(EngineTextGameRoot, TEXT("en"), EngineTextFile({ { TEXT("Item.Rifle.Name"), TEXT("Rifle") } }));
		Add(EngineTextGameRoot, TEXT("fr"), EngineTextFile({ { TEXT("Item.Bow.Name"), TEXT("Arc") } }));
		ASSERT_THAT(IsTrue(Registry->Build()));
		const FText Bow = Registry->FindText(FName("Item.Bow.Name"));
		ASSERT_THAT(AreEqual(FString(TEXT("[Item.Bow.Name]")), Bow.ToString()));
		SwitchLanguage(TEXT("fr"));
		ASSERT_THAT(AreEqual(FString(TEXT("Arc")), Bow.ToString()));
	}

	TEST_METHOD(Reload_EditedStrings_ReachHeldText_WithoutALanguageSwitch)
	{
		AddRifleAndBow();
		ASSERT_THAT(IsTrue(Registry->Build()));
		const FText Rifle = Registry->FindText(FName("Item.Rifle.Name"));
		SwitchLanguage(TEXT("fr"));
		ASSERT_THAT(AreEqual(FString(TEXT("Fusil")), Rifle.ToString()));

		// What a hot reload (T-140) does: the sources change and Build() runs again; no RefreshResources, no language switch.
		Registry->Clear();
		Add(EngineTextGameRoot, TEXT("en"), EngineTextFile({ { TEXT("Item.Rifle.Name"), TEXT("Carbine") } }));
		Add(EngineTextGameRoot, TEXT("fr"), EngineTextFile({ { TEXT("Item.Rifle.Name"), TEXT("Carabine") } }));
		ASSERT_THAT(IsTrue(Registry->Build()));
		ASSERT_THAT(AreEqual(FString(TEXT("Carabine")), Rifle.ToString()));
		SwitchLanguage(TEXT("en"));
		ASSERT_THAT(AreEqual(FString(TEXT("Carbine")), Rifle.ToString()));
	}

	TEST_METHOD(Reload_RemovedKey_HeldTextShowsTheKey_NotAMissingEntry)
	{
		AddRifleAndBow();
		ASSERT_THAT(IsTrue(Registry->Build()));
		const FText Bow = Registry->FindText(FName("Item.Bow.Name"));
		SwitchLanguage(TEXT("de"));
		ASSERT_THAT(AreEqual(FString(TEXT("Bogen")), Bow.ToString()));

		Registry->Clear();
		Add(EngineTextGameRoot, TEXT("en"), EngineTextFile({ { TEXT("Item.Rifle.Name"), TEXT("Rifle") } }));
		ASSERT_THAT(IsTrue(Registry->Build()));
		ASSERT_THAT(AreEqual(FString(TEXT("[Item.Bow.Name]")), Bow.ToString()));
		// The table keeps the gone key (as `[Key]`), so it counts.
		ASSERT_THAT(AreEqual(2, Registry->GetLoadReport().EngineTextKeys));
		ASSERT_THAT(IsTrue(Registry->FindText(FName("Item.Bow.Name")).IsCultureInvariant()));

		// The key comes back: the held text shows it again, in the current language.
		Registry->Clear();
		AddRifleAndBow();
		ASSERT_THAT(IsTrue(Registry->Build()));
		ASSERT_THAT(AreEqual(FString(TEXT("Bogen")), Bow.ToString()));
	}

	TEST_METHOD(LocalizedCultureNames_ListEveryLanguageWithATextFile)
	{
		// The Lyra language picker lists FTextLocalizationManager::GetLocalizedCultureNames(Game). Finnish and Norwegian have no .locres in this project.
		Add(EngineTextGameRoot, TEXT("en"), EngineTextFile({ { TEXT("Item.Rifle.Name"), TEXT("Rifle") } }));
		Add(EngineTextGameRoot, TEXT("fi"), EngineTextFile({ { TEXT("Item.Rifle.Name"), TEXT("Kivaari") } }));
		Add(EngineTextGameRoot, TEXT("nb-no"), EngineTextFile({ { TEXT("Item.Rifle.Name"), TEXT("Gevaer") } }));
		ASSERT_THAT(IsTrue(Registry->Build()));
		const TArray<FString> Names = FTextLocalizationManager::Get().GetLocalizedCultureNames(ELocalizationLoadFlags::Game);
		ASSERT_THAT(IsTrue(Names.Contains(TEXT("fi"))));
		// The culture's own name, not the file name's case.
		ASSERT_THAT(IsTrue(Names.ContainsByPredicate([](const FString& Name) { return Name.Equals(TEXT("nb-NO"), ESearchCase::CaseSensitive); })));
		Registry.Reset();
		ASSERT_THAT(IsFalse(FTextLocalizationManager::Get().GetLocalizedCultureNames(ELocalizationLoadFlags::Game).Contains(TEXT("fi"))));
	}

	TEST_METHOD(Editor_WithoutForcedGameLocalization_ShowsTheDefaultLanguage)
	{
		// Decision T-1189: record text is game text, so the editor and PIE show the default language unless Preview Game Language
		// (or the cvar) forces localized game text. A standalone or packaged game is not GIsEditor and follows the language.
		EngineTextForceGameLoc()->Set(false, ECVF_SetByCode);
		AddRifleAndBow();
		ASSERT_THAT(IsTrue(Registry->Build()));
		const FText Rifle = Registry->FindText(FName("Item.Rifle.Name"));
		SwitchLanguage(TEXT("fr"));
		ASSERT_THAT(AreEqual(GIsEditor ? FString(TEXT("Rifle")) : FString(TEXT("Fusil")), Rifle.ToString()));
		// A reload while the editor shows French UI pushes the default language too.
		Registry->Clear();
		AddRifleAndBow();
		ASSERT_THAT(IsTrue(Registry->Build()));
		ASSERT_THAT(AreEqual(GIsEditor ? FString(TEXT("Rifle")) : FString(TEXT("Fusil")), Rifle.ToString()));
	}

	TEST_METHOD(Measure_BuildPushAndSwitch_5000Keys)
	{
		constexpr int32 KeyCount = 5000;
		const TCHAR* Cultures[] = { TEXT("en"), TEXT("fr"), TEXT("de") };
		auto AddAll = [&](const TCHAR* Suffix)
		{
			for (const TCHAR* Culture : Cultures)
			{
				FString File = TEXT("{\n");
				for (int32 Index = 0; Index < KeyCount; ++Index)
				{
					File += FString::Printf(TEXT("\"Thing.T%d.Name\": \"%s name %d%s\",\n"), Index, Culture, Index, Suffix);
				}
				File += TEXT("}\n");
				Add(EngineTextGameRoot, Culture, File);
			}
		};
		AddAll(TEXT(""));
		ASSERT_THAT(IsTrue(Registry->Build()));
		const FLithosLoadReport First = Registry->GetLoadReport();
		ASSERT_THAT(AreEqual(KeyCount, First.EngineTextKeys));

		TArray<FText> Texts;
		Texts.Reserve(KeyCount);
		double Start = FPlatformTime::Seconds();
		for (int32 Index = 0; Index < KeyCount; ++Index)
		{
			Texts.Add(Registry->FindText(FName(*FString::Printf(TEXT("Thing.T%d.Name"), Index))));
		}
		const double FindTextMs = (FPlatformTime::Seconds() - Start) * 1000.0;

		Start = FPlatformTime::Seconds();
		SwitchLanguage(TEXT("fr"));
		const double SwitchMs = (FPlatformTime::Seconds() - Start) * 1000.0;
		ASSERT_THAT(AreEqual(FString(TEXT("fr name 7")), Texts[7].ToString()));

		// A reload that edits every string, pushed for French with no switch.
		Registry->Clear();
		AddAll(TEXT(" v2"));
		ASSERT_THAT(IsTrue(Registry->Build()));
		const FLithosLoadReport Second = Registry->GetLoadReport();
		ASSERT_THAT(AreEqual(FString(TEXT("fr name 7 v2")), Texts[7].ToString()));

		UE_LOG(LogTemp, Display, TEXT("T-1188 %d keys x 3 languages: first Build %.1f ms + engine text %.1f ms (push %.1f); %d FindText %.1f ms; switch to fr %.1f ms; reload Build %.1f ms + engine text %.1f ms (push %.1f)"),
			KeyCount, First.TotalMs, First.EngineTextMs, First.EngineTextPushMs, KeyCount, FindTextMs, SwitchMs, Second.TotalMs, Second.EngineTextMs, Second.EngineTextPushMs);
	}
};

#endif
