// SPDX-License-Identifier: MIT
// option: ManagedPointerTypes=::std::unique_ptr;::library::Handle
// option: ManagedPointerSuffix=Ref
// option: HungarianPrefixes=lp;hp

#include <memory>

namespace library
{
  template <class T> struct Handle
  {
  };
} // namespace library

namespace other
{
  template <class T> struct Handle
  {
  };
} // namespace other

using File = library::Handle<int>;
// warn at filePtr: managed pointer variable 'filePtr' should end with 'Ref'
void open(File const& filePtr);
void open(other::Handle<int> const& filePtr);
File fileRef;
// warn at owner: managed pointer variable 'owner' should end with 'Ref'
std::unique_ptr<int> owner;
// warn: must not use Hungarian notation ('hp' prefix)
File hpFileRef;
// warn: must not use Hungarian notation ('lp' prefix)
int* lpCount;
// warn: raw pointer variable 'countRef' must not use the 'Ref' suffix
void reset(int*& countRef);
int* lpcount;
int* pCount;
int* countPtr;

struct Files
{
  // warn: managed pointer variable 'backup' should end with 'Ref'
  File backup;
  File primaryRef;
  std::shared_ptr<int> unconfigured;
};

#define DECLARE_HANDLE(name) File generated, name
// warn: managed pointer variable 'written' should end with 'Ref'
DECLARE_HANDLE(written);

template <class T> struct Holder
{
  T value;
  // warn: managed pointer variable 'backup' should end with 'Ref'
  library::Handle<T> backup;
  other::Handle<T> unrelated;
};
Holder<int> number;
Holder<File> handle;

// warn: managed pointer variable 'input' should end with 'Ref'
template <class T> void save(std::unique_ptr<T> const& input);

template <class T> void inspect(T lpData)
{
  T copy = lpData;
}

void instantiate()
{
  inspect(countPtr);
  inspect(fileRef);
}

// The initializer can name the type in a template.
template <class T> void createInTemplate(T value)
{
  // warn: managed pointer variable 'constructed' should end with 'Ref'
  auto constructed = std::unique_ptr<T>{};
  // warn: managed pointer variable 'extended' should end with 'Ref'
  auto const& extended = std::make_unique<T>(value);
  // warn: managed pointer variable 'forwarded' should end with 'Ref'
  auto&& forwarded = library::Handle<T>{};
  auto constructedRef = std::unique_ptr<T>{};
  auto unknown = T{};
  auto shared = std::shared_ptr<T>{};
  auto* address = std::make_unique<T>(value).get();
}
