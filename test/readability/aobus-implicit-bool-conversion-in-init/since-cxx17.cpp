// SPDX-License-Identifier: MIT

enum Status { Ok, Failed };
template <class T> bool operator!=(T, int) = delete;

void read(int size, Status status)
{
  // warn: append '; count != 0'
  if (int count = size) {}
  if (auto code = status) {}
#if __cplusplus >= 201703L
  // warn at Δ): use an explicit '!= 0' comparison instead
  if (int Δ = size; Δ)
  {
  }
  if (auto code = status; code)
  {
  }
#endif
}
