//cahnge 3p
#include "types.h"
#include "stat.h"
#include "user.h"
#include "sched.h"

static struct sched_event events[SCHED_TRACE_CAPACITY];

int
main(void)
{
  int pid = getpid();
  int failed = 0;
  int i, n;
  int seen_q3 = 0;
  int seen_q1 = 0;
  uint start;

  struct sched_info before, after;

  printf(1, "\n=== Queue Change Test ===\n");

  if(setqueue(pid, Q3) < 0 ||
     setpriority(pid, 5) < 0 ||
     setweight(pid, 3) < 0 ||
     setgroup(pid, 2) < 0 ||
     settickets(pid, 30) < 0){
    printf(1, "FAIL: initial configuration\n");
    exit();
  }

  // Execute in Q3.
  start = uptime();
  while(uptime() - start < 12)
    ;

  if(getschedinfo(pid, &before) < 0)
    exit();

  printf(1, "Before: Q%d Priority=%d Weight=%d Group=%d Tickets=%d\n",
         before.queue, before.priority, before.weight,
         before.group_id, before.tickets);

  // Move from Q3 to Q1.
  if(setqueue(pid, Q1) < 0){
    printf(1, "FAIL: setqueue\n");
    exit();
  }

  // Execute in Q1.
  start = uptime();
  while(uptime() - start < 24)
    ;

  if(getschedinfo(pid, &after) < 0)
    exit();

  printf(1, "After: Q%d Priority=%d Weight=%d Group=%d Tickets=%d\n",
         after.queue, after.priority, after.weight,
         after.group_id, after.tickets);

  if(before.queue == Q3 && after.queue == Q1)
    printf(1, "PASS: Queue changed from Q3 to Q1\n");
  else
    failed = 1;

  if(before.priority == after.priority &&
     before.weight == after.weight &&
     before.group_id == after.group_id &&
     before.tickets == after.tickets)
    printf(1, "PASS: Other attributes preserved\n");
  else
    failed = 1;

  n = getschedtrace(events, SCHED_TRACE_CAPACITY);

  printf(1, "\nScheduler Trace for PID=%d:\n", pid);

  for(i = 0; i < n; i++){
    if(events[i].pid != pid ||
       events[i].type != SCHED_EVENT_DISPATCH)
      continue;

    printf(1, "Tick %d: DISPATCH Q%d\n",
           events[i].tick, events[i].to_queue);

    if(events[i].to_queue == Q3)
      seen_q3 = 1;

    if(events[i].to_queue == Q1)
      seen_q1 = 1;
  }

  if(seen_q3 && seen_q1)
    printf(1, "PASS: Execution in both queues verified\n");
  else
    failed = 1;

  printf(1, "Expected Q1 quantum: %d ticks\n",
         Q1_BASE_QUANTUM_TICKS * after.weight);

  if(failed)
    printf(1, "\n=== Queue Change Test FAILED ===\n");
  else
    printf(1, "\n=== Queue Change Test PASSED ===\n");

  exit();
}