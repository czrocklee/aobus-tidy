// SPDX-License-Identifier: MIT

#include <chrono>
#include <initializer_list>

// warn: duration variable 'retryTicks' must end with an approved noun
std::chrono::seconds retryTicks;
std::chrono::seconds timeout;
std::chrono::seconds retryBackoff;
std::chrono::seconds retryJitter;
std::chrono::seconds cacheTtl;
std::chrono::seconds retryCooldown;
std::chrono::seconds cacheTtlDuration;
std::chrono::steady_clock::time_point savedAt;

using Span = std::chrono::milliseconds;
using Instant = std::chrono::system_clock::time_point;

struct Playback
{
  // warn: duration field 'timeoutMs' must end with an approved noun
  Span timeoutMs;
  Span trackPosition;
  // warn: redundant duration name 'trackPositionDuration': stem 'trackPosition'
  Span trackPositionDuration;
  // warn: replace 'deadline' and the generic suffix with a name for the span
  Span deadlineDuration;
  Span bufferedDuration;
  // warn: duration field 'storage' must end with an approved noun
  Span storage;
  Span storageDuration;
  // warn: duration name 'startedAtDuration' names an event instant ('startedAt'); name the span itself
  Span startedAtDuration;

  Instant _updatedAt;
  // warn: time_point field 'At' must end with an approved noun
  Instant At;
  // warn: time_point field 'format' must end with an approved noun
  Instant format;
  // warn: redundant time_point name 'updatedAtTime': stem 'updatedAt'
  Instant updatedAtTime;
  Instant frameTime;
  // warn: time_point field 'elapsed' must end with an approved noun
  Instant elapsed;
  // warn: replace 'elapsed' and the generic suffix with a name for the instant
  Instant elapsedTime;

  Instant expiresAt() const;
  static Instant fromMicros(long micros);
  // warn: duration-returning function 'getTimeoutMs' must end with an approved noun
  Span getTimeoutMs() const;
  Span getTimeout() const;
};

// warn: duration parameter 'deadline' must end with an approved noun
void wait(Span deadline);
void wait(Instant deadline);

void sample()
{
  auto timeoutMs = Span{timeout}.count();
  auto tp = std::chrono::steady_clock::now();
  auto t12 = tp;
  // warn: time_point variable 't1a' must end with an approved noun
  auto t1a = tp;
  for (auto const retryDelay : {Span{1}, Span{2}})
    (void)retryDelay;
}
