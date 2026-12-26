// SPDX-License-Identifier: MIT

// option: SpellingMap=@FIXTURE_DIR@/../../input/include-map.json
// option: ProjectIncludePrefixes=public/;input/project/
// option: IgnoredIncludes=generated.h;input/block.h
// option: IgnoredIncludeSuffixes=.inc

// warn: project include 'input/project/item.h' should use angle brackets
#include "input/project/item.h"

// warn: use the declared include path 'api/entry.h' instead of 'input/entry.h'
#include "input/entry.h"

#include <mapped.h>
// warn: system include 'mapped.h' should use angle brackets
#include "mapped.h"

struct Client
{
};

#include "input/block.h"
// warn: local include 'input/block.h' should use quotes
#include <input/block.h>
#include "input/entries.inc"
// warn: #include directive appears after a declaration
#include "input/local.h"
