// SPDX-License-Identifier: MIT

namespace
{
  // warn: concrete struct 'Worker' should be marked 'final'
  struct Worker
  {
    int value;
  };
  struct IWorker
  {
    int value;
  };
  struct WorkerBase
  {
    int value;
  };
} // namespace
