// SPDX-License-Identifier: MIT

class Host
{
  // warn: should be marked 'final'
  struct Internal
  {
  };

public:
  struct Exposed
  {
  };
};

struct PublicType
{
};
namespace
{
  // warn: should be marked 'final'
  struct Apiary
  {
  };
  // warn: should be marked 'final'
  struct WorkerBase
  {
  };
  struct WorkerParent
  {
  };
  struct ApiWorker
  {
  };
  struct Worker final
  {
  };
  struct ExtensionPoint
  {
  protected:
    ExtensionPoint() = default;
  };
  struct Polymorphic
  {
    virtual ~Polymorphic() = default;
  };
} // namespace
