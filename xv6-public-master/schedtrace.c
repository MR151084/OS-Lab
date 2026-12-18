// change 3p
#include "types.h"
#include "stat.h"
#include "sched.h"
#include "user.h"

static struct sched_event events[SCHED_TRACE_CAPACITY];

static char *event_name(int type)
{
    switch (type)
    {
    case SCHED_EVENT_DISPATCH:
        return "DISPATCH";
    case SCHED_EVENT_AGING:
        return "AGING";
    case SCHED_EVENT_BOOST_START:
        return "BOOST_START";
    case SCHED_EVENT_BOOST_END:
        return "BOOST_END";
    default:
        return "UNKNOWN";
    }
}

int main(int argc, char *argv[])
{
    int max_events = SCHED_TRACE_CAPACITY;
    int n, i;
    if (argc > 2)
    {
        printf(2, "Usage: schedtrace [count]\n");
        exit();
    }
    if (argc == 2)
        max_events = atoi(argv[1]);

    if (max_events <= 0 || max_events > SCHED_TRACE_CAPACITY)
    {
        printf(2, "Invalid event count\n");
        exit();
    }
    n = getschedtrace(events, max_events);
    if (n < 0)
    {
        printf(2, "getschedtrace failed\n");
        exit();
    }
    printf(1, "Scheduler Trace: %d events\n", n);
    for (i = 0; i < n; i++)
    {
        printf(1, "[%d] PID=%d | %s | Q%d -> Q%d\n",
               events[i].tick,
               events[i].pid,
               event_name(events[i].type),
               events[i].from_queue,
               events[i].to_queue);
    }
    exit();
}