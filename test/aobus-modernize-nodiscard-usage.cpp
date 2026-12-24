// SPDX-License-Identifier: MIT

#include <memory>

// warn: remove [[nodiscard]] from function
[[deprecated, nodiscard]] int count();
int size();

namespace pool
{
  struct [[nodiscard]] Status
  {
  };
  template <class T> struct [[nodiscard]] Reply
  {
  };

  // warn: add [[nodiscard]] to RAII class
  struct Slot
  {
    Slot(Slot const&) = delete;
    ~Slot();
  };
} // namespace pool

pool::Reply<int> reply;

// warn: remove [[nodiscard]] from non-RAII class
struct [[nodiscard]] Reply
{
};

struct Slot
{
  Slot(Slot const&) = delete;
  ~Slot();
};

// warn: add [[nodiscard]] to RAII class
struct SlotLease : pool::Slot
{
  SlotLease(SlotLease const&) = delete;
};

// warn: add [[nodiscard]] to RAII class
struct ReadPermit
{
  ReadPermit(ReadPermit const&) = delete;
  SlotLease lease;
};

struct [[nodiscard]] Buffer
{
  Buffer(Buffer const&) = delete;
  std::unique_ptr<int> data;
};

struct BorrowedPermit
{
  BorrowedPermit(BorrowedPermit const&) = delete;
  pool::Slot* slot;
  SlotLease& lease;
};

struct CopyableLease
{
  ~CopyableLease();
};

// warn: remove [[nodiscard]] from non-RAII class
struct [[nodiscard]] EmptyLease
{
  EmptyLease(EmptyLease const&) = delete;
  ~EmptyLease() = default;
};
