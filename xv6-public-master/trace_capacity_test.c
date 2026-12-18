// change 3p
#include "types.h"
#include "stat.h"
#include "user.h"
#include "sched.h"

static struct sched_event events[SCHED_TRACE_CAPACITY];

int main(void)
{
    uint start;
    int n;

    printf(1, "\n=== Trace Capacity Test ===\n");

    if (setqueue(getpid(), Q0) < 0)
    {
        printf(1, "FAIL: setqueue\n");
        exit();
    }

    start = uptime();
    while (uptime() - start < 4200);

    n = getschedtrace(events, SCHED_TRACE_CAPACITY);

    if (n != SCHED_TRACE_CAPACITY)
    {
        printf(1, "FAIL: Expected 4096 events, got %d\n", n);
        exit();
    }
    printf(1, "Events stored: %d\n", n);
    printf(1, "Oldest tick: %d\n", events[0].tick);
    printf(1, "Newest tick: %d\n", events[n - 1].tick);
    if (events[0].tick <= events[n - 1].tick)
    {
        printf(1, "PASS: Circular buffer capacity\n");
    }
    else
    {
        printf(1, "FAIL: Event ordering\n");
    }
    exit();
}