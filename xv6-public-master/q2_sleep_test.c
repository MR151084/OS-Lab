//change 3p

#include "types.h"
#include "stat.h"
#include "user.h"
#include "sched.h"

#define CHILDREN 6
#define GROUP0_COUNT 4
#define TEST_TICKS 140

static int pids[CHILDREN];
static struct sched_event events[SCHED_TRACE_CAPACITY];

static int count_dispatches(int n, uint start, uint end, int first, int last)
{
  int i;
  int count = 0;

  for(i = 0; i < n; i++){

    if(events[i].type != SCHED_EVENT_DISPATCH)
      continue;

    if(events[i].from_queue != Q2)
      continue;

    if(events[i].tick < start || events[i].tick >= end)
      continue;

    if(events[i].pid >= first &&
       events[i].pid <= last)
      count++;
  }

  return count;
}

int
main(void)
{
  int ready_pipe[2];
  int release_pipe[2];
  int ack_pipe[2];

  int i, pid, n;
  int failed = 0;

  int group0_before;
  int group1_before;
  int group0_after;
  int group1_after;
  int total_after;
  int diff;

  int token = 1;
  int value;

  uint start_before, end_before;
  uint start_after, end_after;

  printf(1, "\n=== Q2 Business Is Closed Test ===\n");

  // Keep the controller out of Q2.
  if(setqueue(getpid(), Q0) < 0){
    printf(1, "FAIL: controller queue\n");
    exit();
  }

  if(pipe(ready_pipe) < 0 ||
     pipe(release_pipe) < 0 ||
     pipe(ack_pipe) < 0){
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

      int id = getpid();
      int group = (i < GROUP0_COUNT) ? 0 : 1;

      close(ready_pipe[0]);

      if (group == 0)
      {
        close(ack_pipe[0]);
        close(release_pipe[1]);
      }
      else
      {
        close(ack_pipe[0]);
        close(ack_pipe[1]);
        close(release_pipe[0]);
        close(release_pipe[1]);
      }

      if(setqueue(id, Q2) < 0)
        exit();

      if(setgroup(id, group) < 0)
        exit();

      // Notify parent that initialization is complete.
      if(write(ready_pipe[1], &token, 1) != 1)
        exit();

      close(ready_pipe[1]);

      if(group == 0){

        // Group 0 becomes inactive.
        if(read(release_pipe[0], &value, 1) != 1)
          exit();

        close(release_pipe[0]);

        // Notify parent that this child has awakened.
        if(write(ack_pipe[1], &token, 1) != 1)
          exit();

        close(ack_pipe[1]);
      }

      // Remain CPU-bound.
      for(;;);
    }

    pids[i] = pid;
  }

  close(ready_pipe[1]);
  close(release_pipe[0]);
  close(ack_pipe[1]);

  printf(1, "Waiting for all children to initialize...\n");

  // Wait for all six children.
  for(i = 0; i < CHILDREN; i++){

    if(read(ready_pipe[0], &value, 1) != 1){
      printf(1, "FAIL: child initialization\n");
      exit();
    }
  }

  close(ready_pipe[0]);

  printf(1, "Group 0: 4 processes\n");
  printf(1, "Group 1: 2 processes\n");

  // Phase 1: Group 0 is inactive.
  printf(1, "\n--- Phase 1: Group 0 Sleeping ---\n");
  sleep(20);
  start_before = uptime();

  sleep(TEST_TICKS);

  end_before = uptime();

  n = getschedtrace(events, SCHED_TRACE_CAPACITY);

  if(n < 0){
    printf(1, "FAIL: getschedtrace\n");
    failed++;
    n = 0;
  }

  group0_before = count_dispatches(
      n, start_before, end_before,
      pids[0], pids[3]);

  group1_before = count_dispatches(
      n, start_before, end_before,
      pids[4], pids[5]);

  printf(1, "Group 0 dispatches: %d\n", group0_before);
  printf(1, "Group 1 dispatches: %d\n", group1_before);

  if(group0_before == 0 && group1_before > 0)
    printf(1, "PASS: Active group received CPU time exclusively\n");
  else{
    printf(1, "FAIL: Sleeping group or active group behavior incorrect\n");
    failed++;
  }

  // Phase 2: Wake up all Group 0 children.
  printf(1, "\n--- Phase 2: Both Groups Active ---\n");

  for(i = 0; i < GROUP0_COUNT; i++){

    if(write(release_pipe[1], &token, 1) != 1){
      printf(1, "FAIL: releasing Group 0\n");
      failed++;
      break;
    }
  }

  close(release_pipe[1]);

  // Wait until all four children have awakened.
  for(i = 0; i < GROUP0_COUNT; i++){

    if(read(ack_pipe[0], &value, 1) != 1){
      printf(1, "FAIL: Group 0 wake acknowledgement\n");
      failed++;
      break;
    }
  }

  close(ack_pipe[0]);

  start_after = uptime();

  sleep(TEST_TICKS);

  end_after = uptime();

  n = getschedtrace(events, SCHED_TRACE_CAPACITY);

  if(n < 0){
    printf(1, "FAIL: getschedtrace after wakeup\n");
    failed++;
    n = 0;
  }

  group0_after = count_dispatches(
      n, start_after, end_after,
      pids[0], pids[3]);

  group1_after = count_dispatches(
      n, start_after, end_after,
      pids[4], pids[5]);

  total_after = group0_after + group1_after;

  diff = group0_after - group1_after;
  if(diff < 0)
    diff = -diff;

  printf(1, "Group 0 dispatches: %d\n", group0_after);
  printf(1, "Group 1 dispatches: %d\n", group1_after);

  if(total_after > 0 &&
     diff * 100 <= total_after * 15){

    printf(1, "PASS: Group CPU fairness restored\n");
  }
  else{
    printf(1, "FAIL: Group CPU fairness not restored\n");
    failed++;
  }

  // Stop all children.
  for(i = 0; i < CHILDREN; i++)
    kill(pids[i]);

  for(i = 0; i < CHILDREN; i++)
    wait();

  if(failed == 0)
    printf(1, "\n=== Q2 SLEEP TEST PASSED ===\n");
  else
    printf(1, "\n=== Q2 SLEEP TEST FAILED ===\n");

  exit();
}
