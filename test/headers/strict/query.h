// SPDX-License-Identifier: MIT
#pragma once

#include "base.h"

struct Query : Base
{
  static constexpr int kValue = 1;
};

int query(int);
inline int defaultQuery() { return query(Query::kValue); }
inline Base* queryBase(Query* value) { return value; }
