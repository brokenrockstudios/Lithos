// Copyright Broken Rock Studios LLC. All Rights Reserved.

#include "LithosEngineText.h"

#include "HAL/PlatformTime.h"
#include "Internationalization/Culture.h"
#include "Internationalization/ILocalizedTextSource.h"
#include "Internationalization/Internationalization.h"
#include "Internationalization/StringTableCore.h"
#include "Internationalization/StringTableRegistry.h"
#include "Internationalization/TextLocalizationManager.h"
#include "Internationalization/TextLocalizationResource.h"
#include "Misc/CoreMisc.h"
#include "Misc/ScopeLock.h"

namespace LithosEngineTextPrivate
{
	using Lithos::EngineText::FSnapshot;

	/**
	 * Adds one entry per key of Snapshot: the string of the first of Cultures that has it, else the source string. Every key gets one,
	 * because a language load only adds or updates live entries and never drops one: a key left out would keep the previous language's
	 * string (pinned by LanguageSwitch_EveryKeyGetsAnEntry_SoSwitchingBackRestoresTheSource).
	 */
	void AddEntries(const FSnapshot& Snapshot, TArrayView<const FString> Cultures, FTextLocalizationResource& Resource)
	{
		TArray<const TMap<FString, FString>*, TInlineAllocator<4>> Tables;
		for (const FString& Culture : Cultures)
		{
			if (const TMap<FString, FString>* Table = Snapshot.Cultures.Find(Culture.ToLower()))
			{
				Tables.Add(Table);
			}
		}
		for (const TPair<FString, FString>& Pair : Snapshot.SourceStrings)
		{
			const FString* Found = nullptr;
			for (const TMap<FString, FString>* Table : Tables)
			{
				if ((Found = Table->Find(Pair.Key)) != nullptr)
				{
					break;
				}
			}
			Resource.AddEntry(Snapshot.Namespace, Pair.Key, Pair.Value, Found ? *Found : Pair.Value, 0);
		}
	}

	/**
	 * Serves the snapshot of every registry that enabled engine text. Game text only, as Epic's own sources do (decision T-1189): in the
	 * editor and PIE the native (default-language) strings unless game localization is forced (Preview Game Language, or the
	 * `Localization.ForceLoadGameLocalizationInEditor` cvar); a standalone or packaged game loads the chosen language. The manager may
	 * call it from a task thread, so every read takes the lock and snapshots are never changed once published.
	 */
	class FLithosTextSource : public ILocalizedTextSource
	{
	public:
		virtual int32 GetPriority() const override { return ELocalizedTextSourcePriority::Normal; }

		virtual bool GetNativeCultureName(const ELocalizedTextSourceCategory InCategory, FString& OutNativeCultureName) override { return false; }

		virtual void GetLocalizedCultureNames(const ELocalizationLoadFlags InLoadFlags, TSet<FString>& OutLocalizedCultureNames) override
		{
			if (!ShouldLoadGame(InLoadFlags))
			{
				return;
			}
			FScopeLock Lock(&Guard);
			for (const TPair<const void*, TSharedPtr<const FSnapshot>>& Pair : Snapshots)
			{
				for (const TPair<FString, TMap<FString, FString>>& Culture : Pair.Value->Cultures)
				{
					// Text files name the culture in any case ("pt-br.jsonc"); the language picker wants the culture's own name ("pt-BR").
					const FCulturePtr Found = FInternationalization::Get().GetCulture(Culture.Key);
					OutLocalizedCultureNames.Add(Found.IsValid() ? Found->GetName() : Culture.Key);
				}
			}
		}

		virtual void LoadLocalizedResources(const ELocalizationLoadFlags InLoadFlags, TArrayView<const FString> InPrioritizedCultures, FTextLocalizationResource& InOutNativeResource, FTextLocalizationResource& InOutLocalizedResource) override
		{
			if (!ShouldLoadGame(InLoadFlags))
			{
				return;
			}
			// Native-only (the editor without forced game localization) still adds every key, with its source string, so a language
			// shown before (a preview that ended) does not stay in the live table.
			const TArrayView<const FString> Cultures = ShouldLoadNativeGameData(InLoadFlags) ? TArrayView<const FString>() : InPrioritizedCultures;
			FScopeLock Lock(&Guard);
			for (const TPair<const void*, TSharedPtr<const FSnapshot>>& Pair : Snapshots)
			{
				AddEntries(*Pair.Value, Cultures, InOutLocalizedResource);
			}
		}

		void Set(const void* Owner, TSharedPtr<const FSnapshot> Snapshot)
		{
			FScopeLock Lock(&Guard);
			if (Snapshot.IsValid())
			{
				Snapshots.Add(Owner, MoveTemp(Snapshot));
			}
			else
			{
				Snapshots.Remove(Owner);
			}
		}

	private:
		FCriticalSection Guard;
		TMap<const void*, TSharedPtr<const FSnapshot>> Snapshots;
	};

	FLithosTextSource& Source()
	{
		static TSharedRef<FLithosTextSource> Instance = []()
		{
			TSharedRef<FLithosTextSource> Created = MakeShared<FLithosTextSource>();
			// No refresh: nothing is published yet, and every Build() pushes its own entries.
			FTextLocalizationManager::Get().RegisterTextSource(Created, false);
			return Created;
		}();
		return *Instance;
	}

	/** The cultures game text is loaded in right now, by the same rule as FLithosTextSource; empty when only native strings load. */
	TArray<FString> LoadedGameCultures()
	{
		FTextLocalizationManager& Manager = FTextLocalizationManager::Get();
		if (GIsEditor && !Manager.ShouldForceLoadGameLocalization())
		{
			return {};
		}
		FString Culture = FInternationalization::Get().GetCurrentLanguage()->GetName();
#if WITH_EDITOR
		if (GIsEditor && Manager.IsGameLocalizationPreviewEnabled())
		{
			const FString Preview = Manager.GetConfiguredGameLocalizationPreviewLanguage();
			if (!Preview.IsEmpty())
			{
				Culture = Preview;
			}
		}
#endif
		return FInternationalization::Get().GetPrioritizedCultureNames(Culture);
	}

	void SetSourceString(FStringTable& Table, const FString& Key, const FString& SourceString)
	{
#if WITH_EDITORONLY_DATA
		Table.SetSourceString(Key, SourceString, FString());
#else
		Table.SetSourceString(Key, SourceString);
#endif
	}
}

namespace Lithos::EngineText
{
	using namespace LithosEngineTextPrivate;

	void RegisterSource()
	{
		Source();
	}

	FState::FState(FName InTableId)
		: TableId(InTableId)
	{
		RegisterSource();
		FStringTableRef NewTable = FStringTable::NewStringTable();
		NewTable->SetNamespace(TableId.ToString());
		FStringTableRegistry::Get().RegisterStringTable(TableId, NewTable);
		Table = NewTable;
	}

	FState::~FState()
	{
		// Game-wide registry at static shutdown: the engine's singletons may be gone, and nothing reads the text any more.
		if (IsEngineExitRequested())
		{
			return;
		}
		Source().Set(this, nullptr);
		if (Current.IsValid())
		{
			// The live table is process-wide and never drops an entry: put each key back to its source string, so a translation of a
			// test registry does not show in the next registry that uses the same table id.
			FTextLocalizationResource Resource;
			AddEntries(*Current, {}, Resource);
			FTextLocalizationManager::Get().UpdateFromLocalizationResource(Resource);
		}
		FStringTableRegistry::Get().UnregisterStringTable(TableId);
	}

	double FState::Publish(TSharedRef<FSnapshot> Next, int32& OutKeys)
	{
		Next->Namespace = TableId.ToString();
		if (Current.IsValid())
		{
			for (const TPair<FString, FString>& Pair : Current->SourceStrings)
			{
				if (!Next->SourceStrings.Contains(Pair.Key))
				{
					Next->SourceStrings.Add(Pair.Key, FString::Printf(TEXT("[%s]"), *Pair.Key));
				}
			}
		}
		for (const TPair<FString, FString>& Pair : Next->SourceStrings)
		{
			const FString* Old = Current.IsValid() ? Current->SourceStrings.Find(Pair.Key) : nullptr;
			if (!Old || *Old != Pair.Value)
			{
				// Disowns the old entry; a held FText resolves the new one on its next use.
				SetSourceString(*Table, Pair.Key, Pair.Value);
			}
		}
		Current = Next;
		Source().Set(this, Current);
		OutKeys = Current->SourceStrings.Num();

		const double Start = FPlatformTime::Seconds();
		FTextLocalizationResource Resource;
		AddEntries(*Current, LoadedGameCultures(), Resource);
		FTextLocalizationManager::Get().UpdateFromLocalizationResource(Resource);
		return (FPlatformTime::Seconds() - Start) * 1000.0;
	}
}
