// Copyright Broken Rock Studios LLC. All Rights Reserved.

#include "HAL/IConsoleManager.h"
#include "Misc/OutputDevice.h"
#include "Misc/Paths.h"
#include "LithosDebug.h"
#include "LithosRegistry.h"
#include "LithosSchema.h"

// Registered in every build configuration on purpose: modders use these to see what a record is and where it came from.
// (A Shipping client still needs its console enabled to type them.)

static FAutoConsoleCommandWithWorldArgsAndOutputDevice GLithosListCommand(
	TEXT("Lithos.List"),
	TEXT("One line per data record: ID, type, name, source file; then any load errors."),
	FConsoleCommandWithWorldArgsAndOutputDeviceDelegate::CreateLambda([](const TArray<FString>& Args, UWorld*, FOutputDevice& Ar)
	{
		for (const FString& Line : Lithos::FormatList(FLithosRegistry::Get()))
		{
			Ar.Log(*Line);
		}
	}));

static FAutoConsoleCommandWithWorldArgsAndOutputDevice GLithosShowCommand(
	TEXT("Lithos.Show"),
	TEXT("Lithos.Show [<Type>] <ID>: the merged JSON of a record and the definition built from it. The type can be left out when only one type has that ID."),
	FConsoleCommandWithWorldArgsAndOutputDeviceDelegate::CreateLambda([](const TArray<FString>& Args, UWorld*, FOutputDevice& Ar)
	{
		if (Args.Num() != 1 && Args.Num() != 2)
		{
			Ar.Log(TEXT("Usage: Lithos.Show [<Type>] <ID>  (Lithos.List shows the IDs and their types)"));
			return;
		}
		const TArray<FString> Lines = Args.Num() == 2
			? Lithos::FormatShow(FLithosRegistry::Get(), FName(*Args[0]), FName(*Args[1]))
			: Lithos::FormatShow(FLithosRegistry::Get(), FName(*Args[0]));
		for (const FString& Line : Lines)
		{
			Ar.Log(*Line);
		}
	}));

#if WITH_EDITOR
// Editor only: tooltips, clamps and tag categories are UPROPERTY metadata, which shipped builds do not have.
static FAutoConsoleCommandWithWorldArgsAndOutputDevice GLithosWriteSchemasCommand(
	TEXT("Lithos.WriteSchemas"),
	TEXT("Writes one JSON Schema per record type to Content/Data/Schema (check the files out first; records name them in $schema)."),
	FConsoleCommandWithWorldArgsAndOutputDeviceDelegate::CreateLambda([](const TArray<FString>& Args, UWorld*, FOutputDevice& Ar)
	{
		const FString Directory = FPaths::ProjectContentDir() / TEXT("Data") / Lithos::SchemaFolder;
		for (const FString& File : Lithos::WriteSchemas(FLithosRegistry::Get(), Directory))
		{
			Ar.Logf(TEXT("Wrote %s"), *File);
		}
	}));
#endif
