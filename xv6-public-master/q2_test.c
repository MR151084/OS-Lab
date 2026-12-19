
 // change 3p
#include "types.h"
#include "stat.h"
#include "user.h"
#include "sched.h"

#define CHILDREN 6
#define TEST_TICKS 140

static int pids[CHILDREN];
static struct sched_event events[SCHED_TRACE_CAPACITY];

int main(void)
{
  int i, pid, n;
  int count[CHILDREN];
  int group0, group1;
  int total;
  int min0, max0, min1, max1;
  int diff;
  int failed = 0;
  int ready_pipe[2];
  char ready;
  uint start_tick, end_tick;

  // Initialize counters.
  for(i = 0; i < CHILDREN; i++)
    count[i] = 0;

  group0 = 0;
  group1 = 0;

  printf(1, "\n=== Q2 Group Fair Scheduling Test ===\n");

  // Keep controller in Q0.
  if(setqueue(getpid(), Q0) < 0){
    printf(1, "FAIL: controller queue\n");
    exit();
  }

  // Create synchronization pipe.
  if(pipe(ready_pipe) < 0){
    printf(1, "FAIL: pipe creation\n");
    exit();
  }

  // Create six CPU-bound children.
  for(i = 0; i < CHILDREN; i++){

    pid = fork();

    if(pid < 0){
      printf(1, "FAIL: fork\n");
      exit();
    }

    if(pid == 0){

      int id;
      int group;

      close(ready_pipe[0]);

      id = getpid();
      group = (i < 4) ? 0 : 1;

      // Configure child scheduling parameters.
      if(setqueue(id, Q2) < 0){
        ready = 'E';
        write(ready_pipe[1], &ready, 1);
        close(ready_pipe[1]);
        exit();
      }

      if(setgroup(id, group) < 0){
        ready = 'E';
        write(ready_pipe[1], &ready, 1);
        close(ready_pipe[1]);
        exit();
      }

      // Notify parent after configuration.
      ready = 'R';

      if(write(ready_pipe[1], &ready, 1) != 1){
        close(ready_pipe[1]);
        exit();
      }

      close(ready_pipe[1]);

      // Keep child continuously runnable.
      for(;;)
        ;
    }

    pids[i] = pid;
  }

  // Parent does not need the write end.
  close(ready_pipe[1]);

  printf(1, "Waiting for all children to initialize...\n");

  // Wait until all six children are configured.
  for(i = 0; i < CHILDREN; i++){

    if(read(ready_pipe[0], &ready, 1) != 1 ||
       ready != 'R'){

      printf(1, "FAIL: child initialization\n");

      close(ready_pipe[0]);

      for(i = 0; i < CHILDREN; i++)
        kill(pids[i]);

      for(i = 0; i < CHILDREN; i++)
        wait();

      exit();
    }
  }

  close(ready_pipe[0]);

  printf(1, "Created 4 processes in Group 0\n");
  printf(1, "Created 2 processes in Group 1\n");
  printf(1, "Waiting %d ticks...\n", TEST_TICKS);

  // Measure only after all six children are ready.
  start_tick = uptime();
  sleep(TEST_TICKS);
  end_tick = uptime();

  // Stop all children.
  for(i = 0; i < CHILDREN; i++)
    kill(pids[i]);

  // Reap all children.
  for(i = 0; i < CHILDREN; i++)
    wait();

  // Read scheduler history.
  n = getschedtrace(events, SCHED_TRACE_CAPACITY);

  if(n < 0){
    printf(1, "FAIL: getschedtrace\n");
    exit();
  }

  // Count Q2 dispatches for each child.
  for(i = 0; i < n; i++){

    if(events[i].type != SCHED_EVENT_DISPATCH ||
       events[i].from_queue != Q2)
      continue;

    if (events[i].tick < start_tick || events[i].tick >= end_tick)
        continue;

    for(pid = 0; pid < CHILDREN; pid++){

      if(events[i].pid == pids[pid]){

        count[pid]++;

        if(pid < 4)
          group0++;
        else
          group1++;

        break;
      }
    }
  }

  total = group0 + group1;
  printf(1, "\nTest window: [%d, %d)\n", start_tick, end_tick);
  if (total >= 120){
    printf(1, "PASS: At least 120 child dispatches recorded\n");
  }
  else{
    printf(1, "FAIL: Fewer than 120 child dispatches recorded\n");
    failed++;
  }

  printf(1, "\n--- Dispatch Results ---\n");

  for(i = 0; i < CHILDREN; i++){
    printf(1, "PID %d: %d dispatches\n",
           pids[i], count[i]);
  }

  printf(1, "\nGroup 0: %d\n", group0);
  printf(1, "Group 1: %d\n", group1);
  printf(1, "Total: %d\n", total);

  // Check that all children received CPU time.
  for(i = 0; i < CHILDREN; i++){

    if(count[i] == 0){
      printf(1, "FAIL: PID %d received no CPU time\n",
             pids[i]);
      failed++;
    }
  }

  // Check fairness between groups.
  if(total > 0){

    diff = group0 - group1;

    if(diff < 0)
      diff = -diff;

    if(diff * 100 <= total * 10)
      printf(1, "\nPASS: Group CPU fairness\n");
    else{
      printf(1, "\nFAIL: Group CPU fairness\n");
      failed++;
    }
  }
  else{
    printf(1, "\nFAIL: No Q2 dispatches recorded\n");
    failed++;
  }

  // Check fairness inside Group 0.
  min0 = count[0];
  max0 = count[0];

  for(i = 1; i < 4; i++){

    if(count[i] < min0)
      min0 = count[i];

    if(count[i] > max0)
      max0 = count[i];
  }

  diff = max0 - min0;

  if(group0 > 0 && diff * 100 <= group0 * 10)
    printf(1, "PASS: Group 0 internal fairness\n");
  else{
    printf(1, "FAIL: Group 0 internal fairness\n");
    failed++;
  }

  // Check fairness inside Group 1.
  min1 = count[4];
  max1 = count[4];

  if(count[5] < min1)
    min1 = count[5];

  if(count[5] > max1)
    max1 = count[5];

  diff = max1 - min1;

  if(group1 > 0 && diff * 100 <= group1 * 10)
    printf(1, "PASS: Group 1 internal fairness\n");
  else{
    printf(1, "FAIL: Group 1 internal fairness\n");
    failed++;
  }

  if(failed == 0)
    printf(1, "\n=== Q2 TEST PASSED ===\n");
  else
    printf(1, "\n=== Q2 TEST FAILED ===\n");

  exit();
}