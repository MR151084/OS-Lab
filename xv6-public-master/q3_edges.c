// change 3p: Q3 boundary-condition checks
#include "types.h"
#include "stat.h"
#include "user.h"
#include "sched.h"

#define PHASE_TICKS 40
static struct sched_event events[SCHED_TRACE_CAPACITY];

static int
count_dispatches(int n, uint start, uint end, int queue, int pid)
{
  int i, count = 0;
  for(i = 0; i < n; i++)
    if(events[i].type == SCHED_EVENT_DISPATCH &&
       events[i].from_queue == queue &&
       events[i].tick >= start && events[i].tick < end &&
       (pid < 0 || events[i].pid == pid))
      count++;
  return count;
}

int
main(void)
{
  int ready[2], gate[2];
  int sleeper = -1, runner = -1, helper = -1;
  int n, a, b, all, h, errors = 0;
  char c = 'X';
  uint start, end;
  struct sched_info info;

#if VICEOS_VERSION != 1
  printf(1, "Use VICEOS_VERSION=1 for this test\n");
  exit();
#endif
  printf(1, "\n=== Q3 boundary checks ===\n");
  if(setqueue(getpid(), Q0) < 0 || setpriority(getpid(), 0) < 0){
    printf(1, "FAIL: controller setup\n");
    exit();
  }
  if(pipe(ready) < 0){ printf(1, "FAIL: pipe\n"); exit(); }
  if(pipe(gate) < 0){ printf(1, "FAIL: pipe\n"); exit(); }

  // This child waits on gate until the final phase.
  sleeper = fork();
  if(sleeper < 0) goto failure;
  if(sleeper == 0){
    close(ready[0]); close(gate[1]);
    if(write(ready[1], &c, 1) != 1) exit();
    close(ready[1]);
    if(read(gate[0], &c, 1) != 1) exit();
    close(gate[0]);
    for(;;) ;
  }
  if(read(ready[0], &c, 1) != 1) goto failure;
  // Allow the child to enter its blocking read while it is still in Q0.
  sleep(2);
  if(setqueue(sleeper, Q3) < 0 || settickets(sleeper, 30) < 0) goto failure;

  runner = fork();
  if(runner < 0) goto failure;
  if(runner == 0){
    close(ready[0]); close(gate[0]); close(gate[1]);
    if(write(ready[1], &c, 1) != 1) exit();
    close(ready[1]);
    for(;;) ;
  }
  if(read(ready[0], &c, 1) != 1) goto failure;
  if(setqueue(runner, Q3) < 0 || settickets(runner, 10) < 0) goto failure;

  start = uptime();
  sleep(PHASE_TICKS);
  end = uptime();
  n = getschedtrace(events, SCHED_TRACE_CAPACITY);
  if(n < 0) goto failure;
  a = count_dispatches(n, start, end, Q3, runner);
  b = count_dispatches(n, start, end, Q3, sleeper);
  all = count_dispatches(n, start, end, Q3, -1);
  printf(1, "Phase 1 [%d,%d): runner=%d sleeper=%d all Q3=%d\n", start, end, a, b, all);
  if(a >= 20 && b == 0 && all == a)
    printf(1, "PASS: sole runnable Q3 child selected; sleeper excluded\n");
  else { printf(1, "FAIL: phase 1 (check other Q3 workloads)\n"); errors++; }
  if(getschedinfo(runner, &info) == 0 && info.tickets == 10 &&
     getschedinfo(sleeper, &info) == 0 && info.tickets == 30)
    printf(1, "PASS: ticket counts unchanged\n");
  else { printf(1, "FAIL: ticket counts\n"); errors++; }

  kill(runner); wait(); runner = -1;

  // A Q2 worker proves the system keeps scheduling while Q3 has no ready child.
  helper = fork();
  if(helper < 0) goto failure;
  if(helper == 0){
    uint t;
    close(ready[0]); close(gate[0]); close(gate[1]);
    if(write(ready[1], &c, 1) != 1) exit();
    close(ready[1]);
    for(;;){
      sleep(2);
      t = uptime();
      while(uptime() == t) ;
    }
  }
  if(read(ready[0], &c, 1) != 1) goto failure;
  if(setqueue(helper, Q2) < 0) goto failure;

  start = uptime();
  sleep(PHASE_TICKS);
  end = uptime();
  n = getschedtrace(events, SCHED_TRACE_CAPACITY);
  if(n < 0) goto failure;
  all = count_dispatches(n, start, end, Q3, -1);
  h = count_dispatches(n, start, end, Q2, helper);
  printf(1, "Phase 2 [%d,%d): all Q3=%d helper Q2=%d\n", start, end, all, h);
  if(all == 0 && h >= 5)
    printf(1, "PASS: no Q3 dispatch while helper runs\n");
  else { printf(1, "FAIL: phase 2 (check other Q3 workloads)\n"); errors++; }

  kill(helper); wait(); helper = -1;
  if(write(gate[1], &c, 1) != 1) goto failure;
  start = uptime();
  sleep(PHASE_TICKS);
  end = uptime();
  n = getschedtrace(events, SCHED_TRACE_CAPACITY);
  if(n < 0) goto failure;
  b = count_dispatches(n, start, end, Q3, sleeper);
  printf(1, "Phase 3 [%d,%d): awakened child=%d\n", start, end, b);
  if(b >= 20) printf(1, "PASS: awakened child executes\n");
  else { printf(1, "FAIL: awakened child\n"); errors++; }

  printf(1, "=== Q3 boundary checks: %d failure(s) ===\n", errors);
  goto cleanup;

failure:
  printf(1, "FAIL: setup or trace read\n");
cleanup:
  close(ready[0]); close(ready[1]);
  close(gate[0]); close(gate[1]);
  if(runner > 0) kill(runner);
  if(helper > 0) kill(helper);
  if(sleeper > 0) kill(sleeper);
  if(runner > 0) wait();
  if(helper > 0) wait();
  if(sleeper > 0) wait();
  exit();
}
