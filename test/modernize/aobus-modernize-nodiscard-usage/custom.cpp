// SPDX-License-Identifier: MIT
// option: RaiiTypes=::pool::Slot
// option: RaiiSuffixes=Lease;Permit
// option: AllowedNodiscardTypes=pool::Status;::pool::Reply

#include <array>
#include <memory>
#include <queue>
#include <ranges>
#include <span>
#include <stack>
#include <tuple>
#include <type_traits>
#include <variant>
#include <vector>

// warn at count: remove [[nodiscard]] from function
[[deprecated, nodiscard]] int count();
int count() { return 0; }
int size();
// warn at size: remove [[nodiscard]] from function
[[nodiscard]] int size() { return 1; }

struct [[nodiscard]] WritePermit;
struct WritePermit
{
  WritePermit(WritePermit const&) = delete;
  ~WritePermit();
};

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

template <class T> struct [[nodiscard]] Owner
{
  std::unique_ptr<T> data;
};
Owner<int> owner;

template <class T> struct [[nodiscard]] TupleOwner
{
  std::tuple<int, std::unique_ptr<T>> data;
};

// warn: add [[nodiscard]] to RAII class
template <class T> struct VariantLease
{
  std::variant<int, std::unique_ptr<T>> data;
};

static_assert(!std::is_copy_constructible_v<TupleOwner<int>>);
static_assert(!std::is_copy_constructible_v<VariantLease<int>>);

template <class T> struct SharedLease
{
  std::shared_ptr<T> data;
};

// warn: add [[nodiscard]] to RAII class
template <class T> struct MoveLease
{
  MoveLease(MoveLease&&);
  ~MoveLease();
};

template <class T> struct GenericLease
{
  GenericLease(GenericLease const&) = delete;
  T data;
};
static_assert(sizeof(GenericLease<std::unique_ptr<int>>) > 0);

// warn: add [[nodiscard]] to RAII class
struct TupleLease
{
  std::tuple<int, std::unique_ptr<int>> data;
};

struct [[nodiscard]] VariantOwner
{
  std::variant<int, std::unique_ptr<int>> data;
};

struct BorrowedPermit
{
  BorrowedPermit(BorrowedPermit const&) = delete;
  pool::Slot* slot;
  SlotLease& lease;
};

using Storage = std::vector<std::unique_ptr<int>>;
using Slice = std::ranges::subrange<Storage::iterator>;

struct CursorLease
{
  CursorLease(CursorLease const&) = delete;
  std::tuple<Slice, int> cursor;
};

// warn: add [[nodiscard]] to RAII class 'StorageLease'
struct StorageLease
{
  StorageLease(StorageLease const&) = delete;
  std::tuple<Storage, int> data;
};

struct BorrowedLease
{
  BorrowedLease(BorrowedLease const&) = delete;
  std::vector<std::unique_ptr<int>*> pointers;
  std::tuple<pool::Slot&> references;
  std::span<std::unique_ptr<int>> view;
  std::ranges::ref_view<std::vector<std::unique_ptr<int>>> borrowed;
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

// The resource type itself has no configured name.
class Descriptor
{
public:
  Descriptor(Descriptor const&) = delete;
  ~Descriptor();
};
struct [[nodiscard]] Socket
{
  Descriptor descriptor;
};
struct [[nodiscard]] Connection : Socket
{
};
struct [[nodiscard]] Slots
{
  std::unique_ptr<int> slots[4];
  Slots* next;
};
// warn: add [[nodiscard]] to RAII class 'SocketLease'
struct SocketLease
{
  Descriptor descriptors[2];
};
// warn: remove [[nodiscard]] from non-RAII class 'SocketView'
struct [[nodiscard]] SocketView
{
  SocketView(SocketView const&) = delete;
  Descriptor& descriptor;
};
static_assert(!std::is_copy_constructible_v<Socket> && !std::is_copy_constructible_v<Connection> &&
              !std::is_copy_constructible_v<Slots>);

// A base class or a field that does not depend on the arguments already prevents the copy.
struct Noncopyable
{
  Noncopyable(Noncopyable const&) = delete;
};
class PrivateCopy
{
  PrivateCopy(PrivateCopy const&);
};
template <class T> struct [[nodiscard]] Guard : Noncopyable
{
  ~Guard();
  T value;
};
template <class T> struct [[nodiscard]] PrivateGuard
{
  ~PrivateGuard();
  PrivateCopy member;
};
template <class T> struct [[nodiscard]] Channel
{
  Descriptor descriptor;
  T value;
};
// warn: remove [[nodiscard]] from non-RAII class 'Fixed'
template <class T> struct [[nodiscard]] Fixed : Noncopyable
{
  T value;
};
// warn: remove [[nodiscard]] from non-RAII class 'Observed'
template <class T> struct [[nodiscard]] Observed
{
  ~Observed();
  T value;
};
static_assert(!std::is_copy_constructible_v<Guard<int>> && !std::is_copy_constructible_v<PrivateGuard<int>> &&
              !std::is_copy_constructible_v<Channel<int>>);
static_assert(std::is_copy_constructible_v<Observed<int>>);

// Container adaptors own their elements. An empty array has none.
struct [[nodiscard]] Jobs
{
  Jobs(Jobs const&) = delete;
  std::queue<std::unique_ptr<int>> work;
};
// warn: add [[nodiscard]] to RAII class 'StackLease'
struct StackLease
{
  StackLease(StackLease const&) = delete;
  std::stack<Descriptor> descriptors;
};
struct EmptyArrayLease
{
  EmptyArrayLease(EmptyArrayLease const&) = delete;
  std::tuple<int, std::array<std::unique_ptr<int>, 0>> empty;
};
#ifndef _MSVC_STL_VERSION
static_assert(std::is_trivially_destructible_v<EmptyArrayLease>);
#endif
template <class T> struct EmptyArraysLease
{
  EmptyArraysLease(EmptyArraysLease const&) = delete;
  std::array<std::unique_ptr<T>, 0> empty;
  std::unique_ptr<int> none[0];
};

// A friend can copy the member, but not every class.
class Key
{
  Key(Key const&) = default;
  template <class T> friend struct KeyLease;
  friend struct UnrelatedLease;

public:
  Key() = default;
};
template <class T> struct KeyLease
{
  ~KeyLease();
  Key key;
};
KeyLease<int> copy(KeyLease<int> const& lease) { return lease; }
// warn: add [[nodiscard]] to RAII class 'OtherLease'
template <class T> struct OtherLease
{
  ~OtherLease();
  Key key;
};
static_assert(!std::is_copy_constructible_v<OtherLease<int>>);
class ProtectedCopy
{
protected:
  ProtectedCopy() = default;
  ProtectedCopy(ProtectedCopy const&) = default;
};
class ProtectedMember
{
public:
  ProtectedMember() = default;

protected:
  ProtectedMember(ProtectedMember const&) = default;
};
template <class T> struct ProtectedBaseLease : ProtectedCopy
{
  ~ProtectedBaseLease();
};
// warn: add [[nodiscard]] to RAII class 'ProtectedMemberLease'
template <class T> struct ProtectedMemberLease
{
  ~ProtectedMemberLease();
  ProtectedMember member;
};
static_assert(std::is_copy_constructible_v<ProtectedBaseLease<int>> &&
              !std::is_copy_constructible_v<ProtectedMemberLease<int>>);

// The instantiation deletes a defaulted copy constructor.
template <class T> struct [[nodiscard]] DefaultedOwner
{
  DefaultedOwner(DefaultedOwner const&) = default;
  std::unique_ptr<T> resource;
};
template <class T> struct [[nodiscard]] MutableOwner
{
  MutableOwner(MutableOwner const&) = delete;
  MutableOwner(MutableOwner&) = default;
  std::unique_ptr<T> resource;
};
template <class T> struct DefaultedLease
{
  DefaultedLease(DefaultedLease const&) = default;
  DefaultedLease(DefaultedLease&&) = default;
  ~DefaultedLease();
  T value;
};
static_assert(!std::is_copy_constructible_v<DefaultedOwner<int>> &&
              !std::is_constructible_v<MutableOwner<int>, MutableOwner<int>&> &&
              std::is_copy_constructible_v<DefaultedLease<int>>);

// The expression in decltype shows the type of the member.
template <class T> struct [[nodiscard]] DeducedOwner
{
  decltype(std::unique_ptr<T>{}) resource;
};
// warn: remove [[nodiscard]] from non-RAII class 'DeducedView'
template <class T> struct [[nodiscard]] DeducedView
{
  DeducedView(DeducedView const&) = delete;
  static std::unique_ptr<T> resource;
  decltype((resource)) view;
};
static_assert(!std::is_copy_constructible_v<DeducedOwner<int>>);

// A constructor of an owner can be [[nodiscard]] too.
class [[nodiscard]] ConstructedOwner
{
public:
  [[nodiscard]] explicit ConstructedOwner(int* value);
  ConstructedOwner(ConstructedOwner const&) = delete;
  ~ConstructedOwner();
  // warn: remove [[nodiscard]] from function 'read'
  [[nodiscard]] int read() const;

private:
  std::unique_ptr<int> _value;
};
struct ConstructedValue
{
  // warn: remove [[nodiscard]] from function 'ConstructedValue'
  [[nodiscard]] explicit ConstructedValue(int value);
};
