// SPDX-License-Identifier: MIT
#pragma once

struct ScalarDeleter
{
  void operator()(int*) const;
};

struct PolicyPeer
{
};
