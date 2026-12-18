// change 3p
#include "types.h"
#include "defs.h"
#include "spinlock.h"
#include "sched.h"

static struct
{
    struct spinlock lock;
    struct sched_event events[SCHED_TRACE_CAPACITY];
    int head;
    int count;
} schedlog;

void schedlog_init(void)
{
    initlock(&schedlog.lock, "schedlog");
    schedlog.head = 0;
    schedlog.count = 0;
}

void schedlog_record(uint tick, int pid, int type, int from_queue, int to_queue)
{
    struct sched_event *event;
    acquire(&schedlog.lock);
    event = &schedlog.events[schedlog.head];
    event->tick = tick;
    event->pid = pid;
    event->type = type;
    event->from_queue = from_queue;
    event->to_queue = to_queue;

    schedlog.head = (schedlog.head + 1) % SCHED_TRACE_CAPACITY;
    if (schedlog.count < SCHED_TRACE_CAPACITY)
        schedlog.count++;
    release(&schedlog.lock);
}

int schedlog_read(pde_t *pgdir, uint addr, int max_events)
{
    int n, start, i, index;
    if (max_events < 0)
        return -1;

    acquire(&schedlog.lock);
    n = max_events;

    if (n > schedlog.count)
        n = schedlog.count;

    start = (schedlog.head - n + SCHED_TRACE_CAPACITY) % SCHED_TRACE_CAPACITY;
    for (i = 0; i < n; i++)
    {
        index = (start + i) % SCHED_TRACE_CAPACITY;
        if (copyout(pgdir, addr + i * sizeof(struct sched_event),
                    &schedlog.events[index],
                    sizeof(struct sched_event)) < 0)
        {
            release(&schedlog.lock);
            return -1;
        }
    }
    release(&schedlog.lock);
    return n;
}