// SPDX-License-Identifier: MIT

bool isReady();
bool WasResumed();
bool HasItems();
bool canWrite();
bool shouldRetry();
bool supportsSeeking();
bool needsRefresh();
bool matchesPattern();
bool acceptsValue();
bool covers();
bool tryOpen();
bool contains(int);
bool StartsWithText();
bool endsWithText();

// warn: bool function 'Island'
bool Island();
// warn: bool function 'HASItems'
bool HASItems();
// warn: bool function 'coverslip'
bool coverslip();

bool empty();
// warn: bool function 'Empty' must use a configured predicate prefix
bool Empty();
bool compare_exchange_strong();
bool compare_exchange_weak();
// warn: bool function 'emptyCache'
bool emptyCache();
// warn: bool function 'ready' must use a configured predicate prefix
bool ready();
