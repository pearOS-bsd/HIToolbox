// SPDX-License-Identifier: BSD-2-Clause
// Secure event input.  As on macOS: the process counts its own requests, and the first and the last one tell the window
// server (SkyLight's calls); the question is answered for the whole session by SkyLight.  Read from the decompiled
// EnableSecureEventInput, DisableSecureEventInput and IsSecureEventInputEnabled of macOS 26.7.2.
#include <dlfcn.h>
#include <pthread.h>
#include "CarbonEvents.h"

#define SKYLIGHT "/System/Library/PrivateFrameworks/SkyLight.framework/Versions/A/SkyLight"

static int (*connection)(void);
static int32_t (*setSecure)(int, int);
static Boolean (*isSecure)(void);

static void load(void)
{
	void *sl = dlopen(SKYLIGHT, RTLD_LAZY | RTLD_LOCAL);
	if (!sl) return;
	connection = (int (*)(void))dlsym(sl, "SLSMainConnectionID");
	setSecure = (int32_t (*)(int, int))dlsym(sl, "SLSSetSecureEventInput");
	isSecure = (Boolean (*)(void))dlsym(sl, "SLSIsSecureEventInputSet");
}

static pthread_once_t once = PTHREAD_ONCE_INIT;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static UInt32 count;

static void tell(int on)
{
	pthread_once(&once, load);
	if (connection && setSecure) setSecure(connection(), on);
}

OSStatus EnableSecureEventInput(void)
{
	pthread_mutex_lock(&lock);
	if (!count++) tell(1);
	pthread_mutex_unlock(&lock);
	return noErr;
}

OSStatus DisableSecureEventInput(void)
{
	OSStatus status = noErr;
	pthread_mutex_lock(&lock);
	if (!count) status = paramErr;
	else if (!--count) tell(0);
	pthread_mutex_unlock(&lock);
	return status;
}

Boolean IsSecureEventInputEnabled(void)
{
	pthread_once(&once, load);
	return isSecure && isSecure();
}
