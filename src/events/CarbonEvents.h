// SPDX-License-Identifier: BSD-2-Clause
// What CarbonEvents.c implements comes from the SDK's headers (the public API); these are exported by HIToolbox but not declared
// there for 64-bit programs.
#include <Carbon/Carbon.h>
#include <pthread.h>

extern UInt32 GetEventAttributes(EventRef);
extern void RunApplicationEventLoop(void);
extern void QuitApplicationEventLoop(void);
