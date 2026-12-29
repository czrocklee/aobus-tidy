// SPDX-License-Identifier: MIT

#include "nodiscard-declarations.h"

#include <array>
#include <mutex>
#include <thread>
#include <type_traits>

int declaredInHeader() { return 1; }
// warn: remove [[nodiscard]] from function
[[nodiscard]] int repeatedInDefinition() { return 2; }

// warn: remove [[nodiscard]] from function 'identity'
template <class T> [[nodiscard]] T identity(T value) { return value; }
int number = identity(1);
double ratio = identity(1.0);
// warn: remove [[nodiscard]] from function
template <> [[nodiscard]] char identity(char value) { return value; }

// warn: remove [[nodiscard]] from non-RAII class 'Box'
template <class T> struct [[nodiscard]] Box {};
Box<int> box;
// warn: remove [[nodiscard]] from non-RAII class
template <> struct [[nodiscard]] Box<char> {};

// warn: remove [[nodiscard]] from non-RAII class
struct [[nodiscard]] Result;
struct Result {};

// warn: remove [[nodiscard]] from non-RAII class
struct [[nodiscard]] Status
{
};
struct ReadPermit
{
  ReadPermit(ReadPermit const&) = delete;
};
struct WritePermit
{
  WritePermit(WritePermit const&) = delete;
  ~WritePermit();
};

struct [[nodiscard]] Worker
{
  std::jthread thread;
};
// warn: remove [[nodiscard]] from function 'startWorker'
[[nodiscard]] Worker startWorker();
// warn: remove [[nodiscard]] from function 'acquireLock'
[[nodiscard]] std::unique_lock<std::mutex> acquireLock();

// warn: remove [[nodiscard]] from non-RAII class 'WorkerId'
struct [[nodiscard]] WorkerId
{
  std::thread::id id;
};
// warn: remove [[nodiscard]] from non-RAII class 'BorrowedWorker'
struct [[nodiscard]] BorrowedWorker
{
  BorrowedWorker(BorrowedWorker const&) = delete;
  std::jthread& thread;
};

template <class Mutex> struct [[nodiscard]] PairGuard
{
  std::array<std::unique_lock<Mutex>, 2> locks;
};
// warn: remove [[nodiscard]] from non-RAII class 'EmptyGuard'
template <class Mutex> struct [[nodiscard]] EmptyGuard
{
  std::array<std::unique_lock<Mutex>, 0> locks;
};
// warn: remove [[nodiscard]] from non-RAII class 'LockView'
template <class Mutex> struct [[nodiscard]] LockView
{
  std::array<std::unique_lock<Mutex>*, 2> locks;
};
static_assert(!std::is_copy_constructible_v<PairGuard<std::mutex>>);
#ifndef _MSVC_STL_VERSION
static_assert(std::is_copy_constructible_v<EmptyGuard<std::mutex>>);
#endif
static_assert(std::is_copy_constructible_v<LockView<std::mutex>>);

// An explicit instantiation does not spell the attribute.
template struct Box<long>;
extern template struct Box<short>;
template long identity(long);
extern template short identity(short);

// The message names the attribute as written.
// warn: remove __attribute__((warn_unused_result)) from function 'gnu'
__attribute__((warn_unused_result)) int gnu();
// warn: remove [[gnu::warn_unused_result]] from function 'scoped'
[[gnu::warn_unused_result]] int scoped();
// warn: remove [[nodiscard]] from function 'reason'
[[nodiscard("reason")]] int reason();
// warn: remove [[clang::warn_unused_result]] from non-RAII class 'Marked'
struct [[clang::warn_unused_result]] Marked
{
};
