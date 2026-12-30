// Copyright Broken Rock Studios LLC. All Rights Reserved.

#include "LithosTestTypes.h"

#include "LithosTypeRegistrar.h"

// The declarations the schema and value tests both read (T-1172).
LITHOS_VALUE_INPUTS(FLithosTestSchemaDef, Falloff, "Distance, Charge")
LITHOS_VALUE_INPUTS(FLithosTestValueHolder, Falloff, "Distance")
LITHOS_VALUE_INPUTS(FLithosTestNestedValueDef, Stages, "Charge")

// FLithosTestNoBaseDef and FLithosTestUndeclaredListDef have none on purpose.
LITHOS_LIST_BASE(FLithosTestInstancedDef, Entries, FLithosTestEntry)
LITHOS_LIST_BASE(FLithosTestDeclaredListDef, Entries, FLithosTestEntry)
LITHOS_LIST_BASE(FLithosTestBaseHolderDef, Entries, FLithosTestBaseEntry)
LITHOS_LIST_BASE(FLithosTestCookDef, Entries, FLithosTestCookEntry)
