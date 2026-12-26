// SPDX-License-Identifier: MIT
// option: DurationNouns=wait;ticks
// option: TimePointNouns=stamp;cutoff
// option: GenericSuffixes=ticks;stamp
// option: StrongStems=wait;cutoff
// option: ConversionPrefixes=build
// option: ShortTimePointNames=ts
// option: EventSuffix=On
// option: SamplePrefix=sample

#include <chrono>

using Span = std::chrono::seconds;
using Instant = std::chrono::steady_clock::time_point;

Span retryWait;
// warn: duration variable 'retryBackoff' must end with an approved noun
Span retryBackoff;
Span retry_ticks;
// warn at retry_wait_ticks: redundant duration name 'retry_wait_ticks': stem 'retry_wait'
Span retry_wait_ticks;
// warn at await: duration variable 'await' must end with an approved noun (wait, ticks)
Span await;
// warn: redundant duration name 'retryWaitTicks': stem 'retryWait'
Span retryWaitTicks;
// warn: duration name 'retryCutoffTicks': replace 'retryCutoff' and the generic suffix
Span retryCutoffTicks;
// warn: names an event instant ('savedOn'); name the span itself
Span savedOnTicks;
// warn: duration parameter 'timeout' must end with an approved noun (wait, ticks)
void set(Span const& timeout);

Instant savedOn;
// warn: redundant time_point name 'savedOnStamp': stem 'savedOn'
Instant savedOnStamp;
// warn: time_point parameter 'retryWait' must end with an approved noun
void schedule(Instant const* retryWait);
void schedule(Instant const& retryCutoff);
// warn: stem 'retryCutoff' is already a complete time noun; drop the trailing suffix
Instant retryCutoffStamp;
Instant cacheStamp;
Instant ts;
Instant sample12;
// warn: must end with an approved noun (stamp, cutoff, or an event followed by On such as startedOn)
Instant startedAt;
// warn: time_point variable 'sample1a'
Instant sample1a;
Instant buildRecord();
// warn: duration-returning function 'getWaitMs' must end with an approved noun (wait, ticks)
Span const& getWaitMs();
// warn: time_point-returning function 'builder'
Instant builder();
// warn: time_point-returning function 'fromRecord'
Instant fromRecord();
Instant fromRecord() { return {}; }

#define DECLARE_INSTANT(name) Instant generated, name
// warn: time_point variable 'written' must end with an approved noun
DECLARE_INSTANT(written);

class Samples
{
  Instant _ts;
  Instant _sample0;
  // warn: time_point field '_sample0a'
  Instant _sample0a;
};

template <class T> struct Box
{
  T value;
  T read() const { return value; }
  // warn: duration field 'fixed' must end with an approved noun
  Span fixed;
  // warn: time_point-returning function 'sample' must end with an approved noun
  Instant sample() const;
};

template <> Instant Box<Instant>::read() const { return value; }

template <class T> T identity(T input)
{
  return input;
}

template <class Rep>
// warn: duration-returning function 'measure' must end with an approved noun
std::chrono::duration<Rep> measure(Span input)
{
  Span copy = input;
  return std::chrono::duration<Rep>{copy};
}

void instantiate()
{
  Box<Span> spans{};
  Box<int> numbers{};
  identity(spans.read());
  identity(numbers.read());
  identity(Instant{});
  measure<double>(Span{});
}

// Constants use whole words too.
// warn: duration variable 'AWAIT' must end with an approved noun
Span const AWAIT{1};
Span const RETRY_WAIT{1};
Span const HTTPWait{1};
// warn: redundant duration name 'RETRY_WAIT_TICKS': stem 'RETRY_WAIT'
Span const RETRY_WAIT_TICKS{1};
// The stem is not a time noun, so the suffix is needed.
Span const AWAIT_TICKS{1};

class Trailing
{
  Span wait_;
  Span retry_wait_;
  Instant ts_;
  Instant sample0_;
  Instant saved_on;
  Instant saved_on_;
  Instant savedOn_;
  Instant SAVED_ON;
  // warn: redundant duration name 'retryWaitTicks_': stem 'retryWait'
  Span retryWaitTicks_;
  // warn: time_point field 'season' must end with an approved noun
  Instant season;
  // warn: time_point field 'SEASON' must end with an approved noun
  Instant SEASON;
  // warn: duration field 'await_' must end with an approved noun
  Span await_;
};

Instant build_record();
// warn: time_point-returning function 'building'
Instant building();

template <class T> void nestedLocals(T value)
{
  auto apply = [](Span input)
  {
    Span copy = input;
    return copy;
  };
  struct Local
  {
    Span input;
  };
}
void lambdaLocals()
{
  // warn: duration parameter 'input'
  auto apply = [](Span input) { return input.count(); };
}

// The language finds these functions by name.
struct Delays
{
  Span values[2];
  Span* begin() { return values; }
  Span* end() { return values + 2; }
  Span const* data() const { return values; }
  // warn: duration-returning function 'first' must end with an approved noun
  Span* first() { return values; }
  // warn: duration-returning function 'begin' must end with an approved noun
  Span begin(int);
};
struct Laps
{
};
Span* begin(Laps&);
Span* end(Laps&);
struct Measurement
{
  template <std::size_t I> Span get() const { return Span{I}; }
  // warn: duration-returning function 'get' must end with an approved noun
  template <class T> Span get(T) const;
  // warn: duration-returning function 'get' must end with an approved noun
  Span get() const;
};
struct Pair
{
};
template <std::size_t I> Span get(Pair const&) { return Span{I}; }
namespace std
{
  template <> struct tuple_size<Measurement> : integral_constant<size_t, 2>
  {
  };
  template <size_t I> struct tuple_element<I, Measurement>
  {
    using type = Span;
  };
} // namespace std
void bind(Measurement const& measurement, Delays& delays)
{
  auto [delay, timeout] = measurement;
  for (auto& wait : delays)
    wait += delay + timeout;
}
