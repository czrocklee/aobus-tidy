// SPDX-License-Identifier: MIT

#include <chrono>

using Span = std::chrono::seconds;
using Instant = std::chrono::steady_clock::time_point;

Span retryWait;
Span retry_ticks;
// warn: redundant duration name 'retry_wait_ticks': stem 'retry_wait'
Span retry_wait_ticks;
// warn: duration variable 'await' must end with an approved noun (wait, ticks)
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
