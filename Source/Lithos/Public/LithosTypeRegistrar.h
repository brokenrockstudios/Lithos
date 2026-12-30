// Copyright Broken Rock Studios LLC. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "LithosRegistry.h"
#include "StructUtils/InstancedStruct.h"

#include <type_traits>

/**
 * Self-registering record types (T-248 spike). A module puts
 *
 *     LITHOS_DEFINE_TYPE(FMyDefinition, "My", "Mys", "DisplayName,Tooltip", nullptr, &MyDescribe)
 *
 * in one .cpp and needs no central RegisterTypes call. The static registrar stores only plain data (names, function pointers),
 * never touching UObjects, GameplayTags or the registry from a static initializer: StaticStruct() is called later, by
 * FLithosModule, when it moves the pending types into FLithosRegistry::Get(). That matters because a static initializer
 * that calls UGameplayTagsManager::Get() crashes a monolithic exe before the engine is up (T-220).
 *
 * FLithosModule syncs at its startup and whenever the module list changes, so a type is registered once however often its
 * module loads, and removed when its module unloads (hot reload): no "already registered" error.
 */
namespace Lithos
{
	/** Plain data only: safe to build in a static initializer. */
	struct FSelfRegisteredType
	{
		const TCHAR* TypeName = nullptr;
		const TCHAR* Folder = nullptr;
		/** Optional, comma separated: FLithosTypeDesc::TextFields. */
		const TCHAR* TextFields = nullptr;
		/** &TStructOpsTypeTraits-free accessor, e.g. &FMyDefinition::StaticStruct. Called only after the engine is up. */
		UScriptStruct* (*GetStruct)() = nullptr;
		/** Optional. */
		void (*Bake)(const FLithosRegistry& Registry, const FLithosRecord& Record, void* Definition, FLithosBakeErrors& Errors) = nullptr;
		/** Optional. */
		void (*Describe)(const void* Definition, FString& OutName, FString& OutDetail) = nullptr;
	};

	/** Adds a registration to the pending list on construction and takes it off on destruction (module unload). */
	class LITHOS_API FTypeRegistrar
	{
	public:
		explicit FTypeRegistrar(const FSelfRegisteredType& InType);
		~FTypeRegistrar();
		FTypeRegistrar(const FTypeRegistrar&) = delete;
		FTypeRegistrar& operator=(const FTypeRegistrar&) = delete;

	private:
		const FSelfRegisteredType Type;
	};

	/** The registrations currently alive (a snapshot). */
	LITHOS_API TArray<FSelfRegisteredType> GetSelfRegisteredTypes();

	/**
	 * Makes Registry match the live registrations: registers new ones, removes those whose module unloaded. A type registered by
	 * hand (RegisterBuiltInTypes, a test) is never touched. Returns true when anything changed; the caller then rebuilds.
	 */
	LITHOS_API bool SyncSelfRegisteredTypes(FLithosRegistry& Registry, TSet<FName>& InOutOwned, FString& OutError);

	/** Plain data only: safe to build in a static initializer. */
	struct FListBaseDecl
	{
		/** Both are StaticStruct functions, called on first lookup rather than during static init. */
		UScriptStruct* (*GetStruct)() = nullptr;
		const TCHAR* Field = nullptr;
		UScriptStruct* (*GetBase)() = nullptr;
	};

	/** Adds a declaration on construction and takes it off on destruction (module unload). Use LITHOS_LIST_BASE. */
	class LITHOS_API FListBaseRegistrar
	{
	public:
		explicit FListBaseRegistrar(const FListBaseDecl& InDecl);
		~FListBaseRegistrar();
		FListBaseRegistrar(const FListBaseRegistrar&) = delete;
		FListBaseRegistrar& operator=(const FListBaseRegistrar&) = delete;

	private:
		const FListBaseDecl Decl;
	};

	/** The base declared with LITHOS_LIST_BASE for the list Field of Struct (the struct that declares the field, FProperty::GetOwnerStruct), or null. */
	LITHOS_API const UScriptStruct* GetDeclaredListBase(const UStruct* Struct, FName Field);
}

/**
 * Declares the struct the entries of a record's TArray<FInstancedStruct> derive from, in the .cpp of the struct (T-1390):
 *
 *     LITHOS_LIST_BASE(FRockItemRecord, Fragments, FRockItemFragment)
 *
 * It repeats the field's `meta=(BaseStruct=...)`, which the details panel reads but a game build does not have: without it a packaged
 * game cannot tell that "Sound" means FRockItemFragment_Sound. Registering the type is refused when the two do not agree.
 */
#define LITHOS_LIST_BASE(Struct, FieldName, BaseStructType) \
	static_assert(std::is_same_v<decltype(Struct::FieldName), TArray<FInstancedStruct>>, "LITHOS_LIST_BASE: " #Struct "::" #FieldName " must be a TArray<FInstancedStruct>"); \
	static const ::Lithos::FListBaseRegistrar GLithosListBase_##Struct##_##FieldName(::Lithos::FListBaseDecl{ &Struct::StaticStruct, TEXT(#FieldName), &BaseStructType::StaticStruct });

#define LITHOS_DEFINE_TYPE(Struct, Name, FolderName, TextFieldsCsv, BakeFn, DescribeFn) \
	static const ::Lithos::FTypeRegistrar UE_JOIN(GLithosTypeRegistrar_, __LINE__)(::Lithos::FSelfRegisteredType{ TEXT(Name), TEXT(FolderName), TEXT(TextFieldsCsv), &Struct::StaticStruct, BakeFn, DescribeFn });
