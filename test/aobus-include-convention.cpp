// SPDX-License-Identifier: MIT

// warn: project include 'headers/project/item.h' should use angle brackets
#include "headers/project/item.h"

// warn: use the declared include path 'api/entry.h' instead of 'headers/entry.h'
#include "headers/entry.h"

#include <mapped.h>
// warn: system include 'mapped.h' should use angle brackets
#include "mapped.h"

struct Client
{
};

#include "headers/block.h"
// warn: local include 'headers/block.h' should use quotes
#include <headers/block.h>
#include "headers/entries.inc"
// warn: #include directive appears after a C++ declaration
#include "headers/local.h"
