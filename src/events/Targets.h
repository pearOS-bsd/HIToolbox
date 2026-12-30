// SPDX-License-Identifier: BSD-2-Clause
// An event target: menus have one too.
#include "CarbonEvents.h"

struct OpaqueEventTargetRef {
	struct OpaqueEventHandlerRef *handlers;
	EventTargetRef parent;		// what the handlers here did not take goes on to it
	Boolean forwards;		// also with kEventTargetDontPropagate (the dispatcher does)
};

extern void HITargetRemoveHandlers(EventTargetRef);
