// SPDX-License-Identifier: MIT

#include <expected>

using Answer = std::expected<int, int>;
// warn: std::expected parameter 'answer' must be named 'res' or end with 'Res'
void read(Answer const& answer);
void readAgain(Answer const& readRes);

struct State
{
  // warn: std::expected field '_result' must be named 'res'/'_res' or end with 'Res'
  Answer _result;
  Answer _res;
  Answer _saveRes;
};

template <class T> using Reply = std::expected<T, int>;
template <class T> void inspect(Reply<T> const& res)
{
  // warn: std::expected variable 'result' must be named 'res' or end with 'Res'
  Reply<T> result;
  Reply<T> readRes;
}

// warn: std::expected variable 'status'
std::expected<void, int> status;

template <class T> struct Result
{
};
Result<int> answer;
