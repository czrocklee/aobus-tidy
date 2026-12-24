// SPDX-License-Identifier: MIT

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
// warn: managed pointer variable 'filePtr' should end with 'Ref'
void open(File const& filePtr);
void open(other::Handle<int> const& filePtr);
File fileRef;
// warn: managed pointer variable 'owner' should end with 'Ref'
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

template <class T> struct Holder
{
  T value;
};
Holder<int> number;
Holder<File> handle;

template <class T> void inspect(T lpData)
{
  T copy = lpData;
}

void instantiate()
{
  inspect(countPtr);
  inspect(fileRef);
}
