/* A tiny ARM64 library for the engine's tests: plain functions, an import from the host, data. */
extern long host_double(long value);

static long counter = 41;
static const char *greeting = "hello from the guest";

long add(long a, long b) { return a + b; }

long double_plus_one(long value) { return host_double(value) + 1; }

long next_count(void) { return ++counter; }

const char *hello(void) { return greeting; }

long read_null(void) { return *(volatile long *)0; }

/* ten arguments: the last two come on the stack */
long weigh(long a, long b, long c, long d, long e, long f, long g, long h, long i, long j) {
  return a + 2 * b + 3 * c + 4 * d + 5 * e + 6 * f + 7 * g + 8 * h + 9 * i + 10 * j;
}
