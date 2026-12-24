// SPDX-License-Identifier: MIT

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
