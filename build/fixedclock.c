/* A fixed clock for one Visual C++ compile under Wine.
 *
 * VC6 makes the number in an anonymous namespace's name
 * (`?%<source><number>`) from the time of the compile, in seconds. It then
 * puts a file's static variables in an order that comes from the names. Thus
 * the same source compiled in a different second can have a different
 * layout. build/build.mk compiles the WONAPI library with this object in
 * LD_PRELOAD, and FIXEDCLOCK holds the time (seconds since 1970).
 *
 * Only a process whose command line names cl.exe gets the fixed time. The
 * first Wine process also starts wineserver and Wine's services, and those
 * must have the real time.
 *
 * It is a 32-bit object for the 32-bit Wine of the build image. The image has
 * no 32-bit C headers, so the declarations are here. The functions come from
 * the C library that Wine has loaded.
 */
typedef struct { long long sec; long nsec; long pad; } timespec64;
typedef struct { long long sec; long long usec; } timeval64;

extern char *getenv(const char *);
extern int open(const char *, int, ...);
extern int read(int, void *, unsigned);
extern int close(int);
extern long syscall(long, ...);

#define SYS_clock_gettime64 403
#define CLOCK_REALTIME 0
#define CLOCK_REALTIME_COARSE 5

/* The fixed time, or 0 for the real one. */
static long fixed(void)
{
    static long value = -1;
    char buf[4096];
    const char *s;
    long t = 0;
    int fd, n, i;

    if (value >= 0)
        return value;
    fd = open("/proc/self/cmdline", 0);
    n = fd < 0 ? 0 : read(fd, buf, sizeof buf);
    if (fd >= 0)
        close(fd);
    for (i = 0; i + 6 <= n; i++)
        if ((buf[i] | 32) == 'c' && (buf[i + 1] | 32) == 'l' && buf[i + 2] == '.' &&
            (buf[i + 3] | 32) == 'e' && (buf[i + 4] | 32) == 'x' && (buf[i + 5] | 32) == 'e' &&
            (i == 0 || buf[i - 1] == '/' || buf[i - 1] == '\\' || buf[i - 1] == 0))
            break;
    if (i + 6 <= n && (s = getenv("FIXEDCLOCK")) != 0)
        for (; *s >= '0' && *s <= '9'; s++)
            t = t * 10 + (*s - '0');
    return value = t;
}

int __clock_gettime64(int clock, timespec64 *ts)
{
    if ((clock == CLOCK_REALTIME || clock == CLOCK_REALTIME_COARSE) && fixed()) {
        ts->sec = fixed();
        ts->nsec = 0;
        ts->pad = 0;
        return 0;
    }
    return (int)syscall(SYS_clock_gettime64, clock, ts);
}

int __gettimeofday64(timeval64 *tv, void *tz)
{
    timespec64 ts;
    int r = __clock_gettime64(CLOCK_REALTIME, &ts);

    (void)tz;
    if (r == 0 && tv) {
        tv->sec = ts.sec;
        tv->usec = ts.nsec / 1000;
    }
    return r;
}
