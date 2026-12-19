#include "types.h"
#include "stat.h"
#include "user.h"
#include "sched.h"

#define WAIT_TEST_TICKS 210
#define CHILD_SLEEP_TICKS 150
#define RUNNABLE_TEST_TICKS 120

static int
check_queue(int pid, int expected, char *label)
{
  struct sched_info info;

  if(getschedinfo(pid, &info) < 0){
    printf(1, "FAIL: getschedinfo (%s)\n", label);
    return -1;
  }

  printf(1, "%s: Q%d (expected Q%d)\n", label, info.queue, expected);
  if(info.queue != expected){
    printf(1, "FAIL: %s\n", label);
    return -1;
  }

  printf(1, "PASS: %s\n", label);
  return 0;
}

static int
run_continuous_wait_test(void)
{
  int gate[2];
  int child;
  int token = 1;
  int failed = 0;
  uint start_tick;
  int expected_queue;

  if(pipe(gate) < 0){
    printf(1, "FAIL: pipe (continuous wait)\n");
    return -1;
  }

  child = fork();
  if(child < 0){
    printf(1, "FAIL: fork (continuous wait)\n");
    close(gate[0]);
    close(gate[1]);
    return -1;
  }

  if(child == 0){
    close(gate[1]);
    if(read(gate[0], &token, sizeof(token)) != sizeof(token))
      exit();
    close(gate[0]);
    while(1)
      ;
  }

  close(gate[0]);
  if(setqueue(child, Q3) < 0){
    printf(1, "FAIL: configure child Q3\n");
    kill(child);
    close(gate[1]);
    wait();
    return -1;
  }

  start_tick = uptime();
  if(write(gate[1], &token, sizeof(token)) != sizeof(token)){
    printf(1, "FAIL: release child\n");
    kill(child);
    close(gate[1]);
    wait();
    return -1;
  }
  close(gate[1]);

  printf(1, "Continuous RUNNABLE wait: %d ticks\n", WAIT_TEST_TICKS);
  while((uint)(uptime() - start_tick) < WAIT_TEST_TICKS)
    ;

#if VICEOS_VERSION == 1
  expected_queue = Q3;
#else
  expected_queue = Q1;
#endif

  if(check_queue(child, expected_queue, "continuous Aging") < 0)
    failed = 1;

  kill(child);
  wait();
  return failed ? -1 : 0;
}

static int
run_sleep_exclusion_test(void)
{
  int gate[2];
  int ready[2];
  int child;
  int token = 1;
  int failed = 0;
  uint start_tick;
  int expected_queue;

  if(pipe(gate) < 0 || pipe(ready) < 0){
    printf(1, "FAIL: pipe (sleep exclusion)\n");
    return -1;
  }

  child = fork();
  if(child < 0){
    printf(1, "FAIL: fork (sleep exclusion)\n");
    close(gate[0]); close(gate[1]);
    close(ready[0]); close(ready[1]);
    return -1;
  }

  if(child == 0){
    close(gate[1]);
    close(ready[0]);

    if(read(gate[0], &token, sizeof(token)) != sizeof(token))
      exit();
    close(gate[0]);

    // Sleeping time must not count toward either Aging wait counter.
    sleep(CHILD_SLEEP_TICKS);

    if(write(ready[1], &token, sizeof(token)) != sizeof(token))
      exit();
    close(ready[1]);

    // Stay RUNNABLE so the parent can observe Aging while starving Q3.
    while(1)
      ;
  }

  close(gate[0]);
  close(ready[1]);

  if(setqueue(child, Q3) < 0){
    printf(1, "FAIL: configure sleeping child Q3\n");
    kill(child);
    close(gate[1]); close(ready[0]);
    wait();
    return -1;
  }

  if(write(gate[1], &token, sizeof(token)) != sizeof(token)){
    printf(1, "FAIL: release sleeping child\n");
    kill(child);
    close(gate[1]); close(ready[0]);
    wait();
    return -1;
  }
  close(gate[1]);

  // Parent sleeps here until the child has completed its sleep interval.
  if(read(ready[0], &token, sizeof(token)) != sizeof(token)){
    printf(1, "FAIL: child wakeup notification\n");
    kill(child);
    close(ready[0]);
    wait();
    return -1;
  }
  close(ready[0]);

  // The child must still be in Q3: its SLEEPING ticks were not Aging time.
  if(check_queue(child, Q3, "queue unchanged during SLEEPING") < 0)
    failed = 1;

  start_tick = uptime();
  while((uint)(uptime() - start_tick) < RUNNABLE_TEST_TICKS)
    ;

#if VICEOS_VERSION == 1
  expected_queue = Q3;
#else
  expected_queue = Q2;
#endif

  // After waking, only RUNNABLE ticks should advance Aging.
  if(check_queue(child, expected_queue, "Aging after wakeup") < 0)
    failed = 1;

  kill(child);
  wait();
  return failed ? -1 : 0;
}

#define TRACE_POLL_TICKS 360
#define TRACE_BUFFER_SIZE 512

static struct sched_event trace_events[TRACE_BUFFER_SIZE];

static int
trace_has_transition(int pid, int type, int from_queue, int to_queue)
{
  int n, i;

  n = getschedtrace(trace_events, TRACE_BUFFER_SIZE);
  if(n < 0)
    return -1;

  for(i = 0; i < n; i++){
    if(trace_events[i].pid == pid &&
       trace_events[i].type == type &&
       trace_events[i].from_queue == from_queue &&
       trace_events[i].to_queue == to_queue)
      return 1;
  }
  return 0;
}

static int
run_full_aging_trace_test(void)
{
  int gate[2];
  int child;
  int token = 1;
  int seen_32 = 0, seen_21 = 0;
  int failed = 0;
  uint start_tick;

#if VICEOS_VERSION == 2
  int seen_10 = 0;
  struct sched_info info;
#elif VICEOS_VERSION == 3
  int seen_boost = 0;
#endif

  printf(1, "\n=== Full Aging Trace Test ===\n");

  if(pipe(gate) < 0){
    printf(1, "FAIL: pipe (full Aging trace)\n");
    return -1;
  }

  child = fork();
  if(child < 0){
    printf(1, "FAIL: fork (full Aging trace)\n");
    close(gate[0]);
    close(gate[1]);
    return -1;
  }

  if(child == 0){
    close(gate[1]);
    if(read(gate[0], &token, sizeof(token)) != sizeof(token))
      exit();
    close(gate[0]);
    while(1)
      ;
  }

  close(gate[0]);
  if(setqueue(child, Q3) < 0){
    printf(1, "FAIL: configure trace child Q3\n");
    kill(child);
    close(gate[1]);
    wait();
    return -1;
  }

  if(write(gate[1], &token, sizeof(token)) != sizeof(token)){
    printf(1, "FAIL: release trace child\n");
    kill(child);
    close(gate[1]);
    wait();
    return -1;
  }
  close(gate[1]);

  start_tick = uptime();
  while((uint)(uptime() - start_tick) < TRACE_POLL_TICKS){
    int r;

    r = trace_has_transition(child, SCHED_EVENT_AGING, Q3, Q2);
    if(r < 0){ failed = 1; break; }
    if(r == 1) seen_32 = 1;

    r = trace_has_transition(child, SCHED_EVENT_AGING, Q2, Q1);
    if(r < 0){ failed = 1; break; }
    if(r == 1) seen_21 = 1;

#if VICEOS_VERSION == 2
    r = trace_has_transition(child, SCHED_EVENT_AGING, Q1, Q0);
    if(r < 0){ failed = 1; break; }
    if(r == 1) seen_10 = 1;
#elif VICEOS_VERSION == 3
    r = trace_has_transition(child, SCHED_EVENT_BOOST_START, Q1, Q0);
    if(r < 0){ failed = 1; break; }
    if(r == 1) seen_boost = 1;
#endif
  }

  if(VICEOS_VERSION == 1){
    if(check_queue(child, Q3, "Version 1 keeps child in Q3") < 0)
      failed = 1;
  } else {
    if(!seen_32){
      printf(1, "FAIL: missing Aging event Q3 -> Q2\n");
      failed = 1;
    } else printf(1, "PASS: Trace recorded Aging Q3 -> Q2\n");

    if(!seen_21){
      printf(1, "FAIL: missing Aging event Q2 -> Q1\n");
      failed = 1;
    } else printf(1, "PASS: Trace recorded Aging Q2 -> Q1\n");

#if VICEOS_VERSION == 2
    if(!seen_10){
      printf(1, "FAIL: missing Aging event Q1 -> Q0\n");
      failed = 1;
    } else printf(1, "PASS: Trace recorded Aging Q1 -> Q0\n");
    
    if(getschedinfo(child, &info) < 0 || info.queue != Q0){
      printf(1, "FAIL: final queue is not Q0\n");
      failed = 1;
    } else printf(1, "PASS: final queue is Q0\n");
#elif VICEOS_VERSION == 3
    // Boost has precedence over Aging at 250 continuous waiting ticks.
    if(!seen_boost){
      printf(1, "FAIL: missing BOOST_START event Q1 -> Q0\n");
      failed = 1;
    } else printf(1, "PASS: Trace recorded Boost Q1 -> Q0\n");
#endif
  }

  kill(child);
  wait();
  if(failed)
    printf(1, "=== Full Aging Trace Test FAILED ===\n");
  else
    printf(1, "=== Full Aging Trace Test PASSED ===\n");
  return failed ? -1 : 0;
}

int
main(void)
{
  int self = getpid();
  int failed = 0;
  struct sched_info saved;

  printf(1, "\n=== Aging Version Test ===\n");
  printf(1, "ViceOS Version: %d\n", VICEOS_VERSION);

  if(getschedinfo(self, &saved) < 0){
    printf(1, "FAIL: getschedinfo parent\n");
    exit();
  }

  // Keep the parent in Q0 so the Q3 child remains continuously RUNNABLE.
  if(setqueue(self, Q0) < 0 || setpriority(self, 0) < 0){
    printf(1, "FAIL: configure parent\n");
    exit();
  }

  if(run_continuous_wait_test() < 0)
    failed = 1;

  if(run_sleep_exclusion_test() < 0)
    failed = 1;

  if(run_full_aging_trace_test() < 0)
    failed = 1;

  if(setqueue(self, saved.queue) < 0 ||
     setpriority(self, saved.priority) < 0)
    failed = 1;

  if(failed == 0)
    printf(1, "=== Aging Version Test PASSED ===\n");
  else
    printf(1, "=== Aging Version Test FAILED ===\n");

  exit();
}
