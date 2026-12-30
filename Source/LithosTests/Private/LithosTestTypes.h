// Copyright Broken Rock Studios LLC. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "RockAssetRef.h"
#include "LithosId.h"
#include "LithosRegistry.h"
#include "LithosValue.h"
#include "StructUtils/InstancedStruct.h"
#include "UObject/Object.h"

#include "LithosTestTypes.generated.h"

UENUM()
enum class ELithosTestMode : uint8
{
	Single,
	Burst,
};

USTRUCT()
struct FLithosTestInner
{
	GENERATED_BODY()

	UPROPERTY()
	float A = 0.f;

	UPROPERTY()
	TArray<float> Keys;
};

USTRUCT()
struct FLithosTestDef
{
	GENERATED_BODY()

	UPROPERTY()
	int32 Count = 0;

	UPROPERTY()
	uint8 Small = 0;

	UPROPERTY()
	float Speed = 1.f;

	UPROPERTY()
	bool bFlag = false;

	UPROPERTY()
	FString Label;

	UPROPERTY()
	FName Name;

	UPROPERTY()
	ELithosTestMode Mode = ELithosTestMode::Single;

	UPROPERTY()
	FGameplayTag Tag;

	UPROPERTY()
	FLithosTestInner Inner;

	UPROPERTY()
	TArray<FLithosTestInner> List;

	/** Not a UPROPERTY: filled by the bake step, never by a file. */
	int32 BakedDouble = 0;
};

USTRUCT()
struct FLithosTestValueDef
{
	GENERATED_BODY()

	UPROPERTY()
	FLithosValue Damage = FLithosValue(10.f);

	UPROPERTY()
	FLithosValue Falloff = FLithosValue(1.f);
};

/** Engine math members (T-1018). */
USTRUCT()
struct FLithosTestMathDef
{
	GENERATED_BODY()

	UPROPERTY()
	FVector Offset = FVector(1.0, 2.0, 3.0);

	UPROPERTY()
	FRotator Rotation = FRotator::ZeroRotator;

	UPROPERTY()
	FLinearColor Light = FLinearColor::White;

	UPROPERTY()
	FColor Tint = FColor::Black;

	UPROPERTY()
	TArray<FVector> Points;
};

/** Metadata the schema generator reads (T-141). */
USTRUCT()
struct FLithosTestSchemaDef
{
	GENERATED_BODY()

	/** How hard it hits. */
	UPROPERTY(meta=(ClampMin="0.0", ClampMax="1.0"))
	float Power = 0.5f;

	UPROPERTY(meta=(ClampMin="1"))
	int32 Count = 1;

	UPROPERTY()
	ELithosTestMode Mode = ELithosTestMode::Single;

	UPROPERTY(meta=(Categories="Test.Lithos,Other.Cat"))
	FGameplayTag Kind;

	UPROPERTY(meta=(Categories="Test.Lithos"))
	TArray<FGameplayTag> Kinds;

	UPROPERTY()
	FLithosValue Damage = FLithosValue(10.f);

	/** Declares its inputs in LithosTestTypes.cpp (T-247, T-1172). */
	UPROPERTY()
	FLithosValue Falloff = FLithosValue(1.f);

	UPROPERTY()
	TArray<FLithosTestInner> List;
};

/** Holds a value that declares its inputs; nested and listed inside FLithosTestNestedValueDef (T-1172). */
USTRUCT()
struct FLithosTestValueHolder
{
	GENERATED_BODY()

	UPROPERTY()
	FLithosValue Falloff = FLithosValue(1.f);
};

USTRUCT()
struct FLithosTestNestedValueDef
{
	GENERATED_BODY()

	UPROPERTY()
	FLithosTestValueHolder Holder;

	UPROPERTY()
	TArray<FLithosTestValueHolder> Many;

	/** A list of values with one declaration for every item. */
	UPROPERTY()
	TArray<FLithosValue> Stages;
};

/** Inherits FLithosTestValueHolder::Falloff, which is declared under the base struct (T-1172). */
USTRUCT()
struct FLithosTestDerivedValueHolder : public FLithosTestValueHolder
{
	GENERATED_BODY()
};

/** Names other records (T-232): a typed field, a typed list and one whose type the record writes itself. */
USTRUCT()
struct FLithosTestRefDef
{
	GENERATED_BODY()

	UPROPERTY(meta=(LithosType="Thing"))
	FLithosId Target;

	UPROPERTY(meta=(LithosType="Thing"))
	TArray<FLithosId> Targets;

	UPROPERTY()
	FLithosId Mixed;

	UPROPERTY()
	int32 Count = 0;
};

USTRUCT()
struct FLithosTestOtherDef
{
	GENERATED_BODY()

	UPROPERTY()
	int32 Value = 0;
};

USTRUCT()
struct FLithosTestObjectDef
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<UObject> Object;
};

USTRUCT()
struct FLithosTestSoftDef
{
	GENERATED_BODY()

	UPROPERTY()
	TArray<TSoftObjectPtr<UObject>> Assets;
};

USTRUCT()
struct FLithosTestClassDef
{
	GENERATED_BODY()

	UPROPERTY()
	FLithosTestInner Fine;

	UPROPERTY()
	TSubclassOf<UObject> Class;
};

USTRUCT()
struct FLithosTestAssetDef
{
	GENERATED_BODY()

	/** The mesh to show. */
	UPROPERTY(meta = (RockAssetClass = "StaticMesh"))
	FRockAssetRef Mesh;

	UPROPERTY(meta = (RockAssetClass = "StaticMesh"))
	TArray<FRockAssetRef> Extras;

	UPROPERTY(meta = (RockAssetClass = "Actor", RockAssetAsClass = true))
	FRockAssetRef ActorClass;

	UPROPERTY()
	FRockAssetRef Any;
};

/** Entries of FLithosTestCookDef; their own base, so the entry lists of the other tests stay as they are. */
USTRUCT()
struct FLithosTestCookEntry
{
	GENERATED_BODY()
};

USTRUCT()
struct FLithosTestCookEntry_Asset : public FLithosTestCookEntry
{
	GENERATED_BODY()

	UPROPERTY()
	FRockAssetRef Asset;
};

/** An asset reference in every place a record can hold one (T-785). */
USTRUCT()
struct FLithosTestCookDef
{
	GENERATED_BODY()

	UPROPERTY()
	FLithosTestAssetDef Assets;

	UPROPERTY()
	TMap<FName, FRockAssetRef> ByName;

	UPROPERTY(meta=(BaseStruct="/Script/LithosTests.LithosTestCookEntry"))
	TArray<FInstancedStruct> Entries;
};

namespace LithosTest
{
	extern const FName TagAlpha;

}

/** Base of the instanced-struct list tests (T-985). */
USTRUCT()
struct FLithosTestEntry
{
	GENERATED_BODY()
};

USTRUCT()
struct FLithosTestEntry_Sound : public FLithosTestEntry
{
	GENERATED_BODY()

	UPROPERTY()
	float Volume = 1.f;

	UPROPERTY()
	FString Cue;
};

USTRUCT()
struct FLithosTestEntry_Light : public FLithosTestEntry
{
	GENERATED_BODY()

	UPROPERTY(meta=(ClampMin="0"))
	float Intensity = 1.f;

	/** Identifies the entry when a list holds several lights (T-1020). */
	UPROPERTY()
	FName Name;
};

/** Holds a hard object pointer, which a record cannot: the other entries stay usable, this one is not offered (T-988). */
USTRUCT()
struct FLithosTestEntry_Hard : public FLithosTestEntry
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<UObject> Thing;
};

/** Not derived from FLithosTestEntry: a list of entries must refuse it. */
USTRUCT()
struct FLithosTestStray
{
	GENERATED_BODY()

	UPROPERTY()
	int32 Value = 0;
};

USTRUCT()
struct FLithosTestInstancedDef
{
	GENERATED_BODY()

	UPROPERTY()
	int32 Count = 0;

	UPROPERTY(meta=(BaseStruct="/Script/LithosTests.LithosTestEntry"))
	TArray<FInstancedStruct> Entries;
};

/** A bare FInstancedStruct is not allowed in a record. */
USTRUCT()
struct FLithosTestBareInstancedDef
{
	GENERATED_BODY()

	UPROPERTY()
	FInstancedStruct Entry;
};

/** What a game build sees: no BaseStruct (it has no metadata), only the LITHOS_LIST_BASE in the .cpp (T-1390). */
USTRUCT()
struct FLithosTestDeclaredListDef
{
	GENERATED_BODY()

	UPROPERTY()
	TArray<FInstancedStruct> Entries;
};

/** BaseStruct without a LITHOS_LIST_BASE: fine in the editor, broken in a game build, so refused. */
USTRUCT()
struct FLithosTestUndeclaredListDef
{
	GENERATED_BODY()

	UPROPERTY(meta=(BaseStruct="/Script/LithosTests.LithosTestEntry"))
	TArray<FInstancedStruct> Entries;
};

/** A list without BaseStruct is not allowed in a record. */
USTRUCT()
struct FLithosTestNoBaseDef
{
	GENERATED_BODY()

	UPROPERTY()
	TArray<FInstancedStruct> Entries;
};

/**
 * Test-only stand-ins for the weapon fragment (T-1013), so the Lithos tests need no game types: a list of entries (BaseHolder), one entry
 * struct that is also a registered record type (Gun, as FFenWeaponDefinition is for the fragment) and one that is not (Bare).
 */
USTRUCT()
struct FLithosTestBaseEntry
{
	GENERATED_BODY()
};

USTRUCT()
struct FLithosTestBaseEntry_Gun : public FLithosTestBaseEntry
{
	GENERATED_BODY()

	UPROPERTY()
	float Damage = 1.f;

	UPROPERTY()
	float Interval = 1.f;

	UPROPERTY()
	FLithosTestInner Inner;
};

USTRUCT()
struct FLithosTestBaseEntry_Bare : public FLithosTestBaseEntry
{
	GENERATED_BODY()

	UPROPERTY()
	int32 Value = 0;
};

/** Holds a registered record type as a member, as the ranged weapon fragment holds FFenWeaponDefinition (T-1013). */
USTRUCT()
struct FLithosTestBaseCase
{
	GENERATED_BODY()

	UPROPERTY()
	FLithosTestBaseEntry_Gun Inner;
};

USTRUCT()
struct FLithosTestBaseEntry_Frag : public FLithosTestBaseEntry
{
	GENERATED_BODY()

	/** The registered Weapon type, held as a member. */
	UPROPERTY()
	FLithosTestBaseEntry_Gun Weapon;

	/** A member whose struct is not a registered type. */
	UPROPERTY()
	FLithosTestBaseEntry_Bare Plain;

	/** The Weapon one level further down. */
	UPROPERTY()
	FLithosTestBaseCase Case;
};

USTRUCT()
struct FLithosTestBaseHolderDef
{
	GENERATED_BODY()

	UPROPERTY()
	int32 Count = 0;

	/** A member of the record itself. */
	UPROPERTY()
	FLithosTestBaseEntry_Gun Main;

	UPROPERTY(meta=(BaseStruct="/Script/LithosTests.LithosTestBaseEntry"))
	TArray<FInstancedStruct> Entries;
};
