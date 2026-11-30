/*
 * Host shims for the LK kernel services the fuzzed lk2nd libraries call.
 * Only environment services live here (logging, panic, locking, atomics);
 * all parsing code is upstream's, compiled unmodified.
 */
#include <debug.h>
#include <stdarg.h>
#include <stdlib.h>
#include <kernel/mutex.h>
#include <arch/ops.h>

int vsnprintf(char *str, size_t len, const char *fmt, va_list ap);
int vprintf(const char *fmt, va_list ap);

/* Log output is suppressed (it would dominate fuzzing time); set LK_LOG=1 to see it. */
int _dvprintf(const char *fmt, va_list ap)
{
	static int on = -1;
	if (on < 0)
		on = getenv("LK_LOG") != NULL;
	return on ? vprintf(fmt, ap) : 0;
}

int _dprintf(const char *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	int r = _dvprintf(fmt, ap);
	va_end(ap);
	return r;
}

/* LK's panic()/ASSERT() halt the bootloader: on the host they abort, so Mayhem sees them. */
void _panic(void *caller, const char *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	vprintf(fmt, ap);
	va_end(ap);
	abort();
}

void mutex_init(mutex_t *m) { (void)m; }
status_t mutex_acquire(mutex_t *m) { (void)m; return 0; }
status_t mutex_release(mutex_t *m) { (void)m; return 0; }
void mutex_destroy(mutex_t *m) { (void)m; }

int atomic_add(volatile int *ptr, int val)
{
	int old = *ptr;
	*ptr = old + val;
	return old;
}
