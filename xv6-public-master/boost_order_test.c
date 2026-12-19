//change 3p
#include "types.h"
#include "stat.h"
#include "user.h"
#include "sched.h"

#define RELEASE_DELAY 10
#define TEST_MARGIN 40

static struct sched_event events[SCHED_TRACE_CAPACITY];

static int run_order_test(int simultaneous)
{
  int ready[2];
  int gate[2][2];
  int pid[2];
  char token[2] = {'A', 'B'};

  int initial_queue[2] = {Q3, Q2};
  int expected_queue[2] = {Q1, Q0};

  int starts[2] = {-1, -1};
  int runs[2] = {-1, -1};
  int ends[2] = {-1, -1};

  int i, j, n;
  int failed = 0;
  uint start_tick;

  struct sched_info info;

  printf(1, "\n=== Boost %s Test ===\n",
         simultaneous ? "PID Tie" : "FIFO");

  if(pipe(ready) < 0 ||
     pipe(gate[0]) < 0 ||
     pipe(gate[1]) < 0){
    printf(1, "FAIL: pipe creation\n");
    exit();
  }

  // Create two CPU-bound children.
  for(i = 0; i < 2; i++){

    pid[i] = fork();

    if(pid[i] < 0){
      printf(1, "FAIL: fork\n");

      if(i == 1){
        kill(pid[0]);
        wait();
      }

      exit();
    }

    if(pid[i] == 0){

      close(ready[0]);

      close(gate[0][1]);
      close(gate[1][1]);

      int g = simultaneous ? 0 : i;

      close(gate[1-g][0]);

      if(write(ready[1], token, 1) != 1)
        exit();

      close(ready[1]);

      // Wait for the parent's release signal.
      if(read(gate[g][0], token, 1) != 1)
        exit();

      close(gate[g][0]);

      // Consume one full Boost quantum.
      while(1)
        ;

      exit();
    }
  }

  close(ready[1]);
  close(gate[0][0]);
  close(gate[1][0]);

  // Wait until both children are ready.
  for(i = 0; i < 2; i++){
    if(read(ready[0], token, 1) != 1){
      printf(1, "FAIL: readiness\n");
      failed = 1;
      goto cleanup;
    }
  }

  close(ready[0]);

  // Ensure both children are sleeping.
  sleep(3);

  for(i = 0; i < 2; i++){

    if(setqueue(pid[i], initial_queue[i]) < 0 ||
       setpriority(pid[i], 5) < 0){

      printf(1, "FAIL: child configuration\n");
      failed = 1;
      goto cleanup;
    }
  }

  printf(1, "Child A: PID=%d, Q3\n", pid[0]);
  printf(1, "Child B: PID=%d, Q2\n", pid[1]);

  start_tick = uptime();

  if(simultaneous){

    // Wake both children in the same tick.
    if(write(gate[0][1], token, 2) != 2){
      failed = 1;
      goto cleanup;
    }

  } else {

    // Release the larger PID first.
    if(write(gate[1][1], token, 1) != 1){
      failed = 1;
      goto cleanup;
    }

    while((uint)uptime() - start_tick < RELEASE_DELAY)
      ;

    if(write(gate[0][1], token, 1) != 1){
      failed = 1;
      goto cleanup;
    }
  }

  // Keep Q0 occupied by the parent.
  while((uint)uptime() - start_tick <
        BOOST_THRESHOLD + TEST_MARGIN)
    ;

  n = getschedtrace(events, SCHED_TRACE_CAPACITY);

  if(n < 0){
    printf(1, "FAIL: getschedtrace\n");
    failed = 1;
    goto cleanup;
  }

  // Find Boost events for both children.
  for(i = 0; i < n; i++){

    if(events[i].tick < start_tick)
      continue;

    for(j = 0; j < 2; j++){

      if(events[i].pid != pid[j])
        continue;

      if(events[i].type == SCHED_EVENT_BOOST_START){

        if(starts[j] != -1)
          failed = 1;

        starts[j] = i;

        printf(1, "Tick %d: PID %d BOOST_START Q%d -> Q%d\n",
               events[i].tick, pid[j],
               events[i].from_queue,
               events[i].to_queue);
      }

      if(events[i].type == SCHED_EVENT_DISPATCH){

        if(runs[j] != -1)
          failed = 1;

        runs[j] = i;

        printf(1, "Tick %d: PID %d DISPATCH Q%d\n",
               events[i].tick, pid[j],
               events[i].to_queue);
      }

      if(events[i].type == SCHED_EVENT_BOOST_END){

        if(ends[j] != -1)
          failed = 1;

        ends[j] = i;

        printf(1, "Tick %d: PID %d BOOST_END Q%d -> Q%d\n",
               events[i].tick, pid[j],
               events[i].from_queue,
               events[i].to_queue);
      }
    }
  }

  // Validate every child's Boost lifecycle.
  for(j = 0; j < 2; j++){

    if(starts[j] < 0 ||
       runs[j] < 0 ||
       ends[j] < 0){

      printf(1, "FAIL: Missing Boost events for PID %d\n",
             pid[j]);

      failed = 1;
      goto cleanup;
    }

    if(starts[j] < runs[j] &&
       runs[j] < ends[j] &&
       events[starts[j]].from_queue == expected_queue[j] &&
       events[starts[j]].to_queue == Q0 &&
       events[runs[j]].to_queue == Q0 &&
       events[ends[j]].from_queue == Q0 &&
       events[ends[j]].tick ==
       events[runs[j]].tick + BOOST_QUANTUM_TICKS){

      printf(1, "PASS: PID %d received one Boost turn\n",
             pid[j]);

    } else {

      printf(1, "FAIL: Invalid Boost lifecycle\n");
      failed = 1;
    }

    if(events[ends[j]].to_queue == expected_queue[j] &&
       getschedinfo(pid[j], &info) == 0 &&
       info.queue == expected_queue[j] &&
       info.priority == 5){

      printf(1, "PASS: PID %d restored to Q%d\n",
             pid[j], expected_queue[j]);

    } else {

      printf(1, "FAIL: Queue or priority restoration\n");
      failed = 1;
    }
  }

  // Validate FIFO or PID tie-breaking.
  if(simultaneous){

    if(events[starts[0]].tick ==
       events[starts[1]].tick &&
       pid[0] < pid[1] &&
       runs[0] < runs[1]){

      printf(1, "PASS: Same-tick activation\n");
      printf(1, "PASS: Smaller PID dispatched first\n");

    } else {

      printf(1, "FAIL: PID tie-breaking\n");
      failed = 1;
    }

  } else {

    if(events[starts[1]].tick <
       events[starts[0]].tick &&
       runs[1] < runs[0]){

      printf(1, "PASS: Different activation ticks\n");
      printf(1, "PASS: Older Boost dispatched first\n");

    } else {

      printf(1, "FAIL: FIFO ordering\n");
      failed = 1;
    }
  }

cleanup:

  kill(pid[0]);
  kill(pid[1]);

  close(gate[0][1]);
  close(gate[1][1]);

  wait();
  wait();

  printf(1, "=== Boost %s Test %s ===\n",
         simultaneous ? "PID Tie" : "FIFO",
         failed ? "FAILED" : "PASSED");

  return failed;
}

int
main(void)
{
  int failed = 0;

  if(!VICEOS_BOOST_ENABLED){
    printf(1, "Boost requires ViceOS Version 3\n");
    exit();
  }

  printf(1, "\n=== Boost Order Test ===\n");
  printf(1, "ViceOS Version: %d\n", VICEOS_VERSION);

  if(setqueue(getpid(), Q0) < 0 ||
     setpriority(getpid(), 0) < 0){

    printf(1, "FAIL: Parent configuration\n");
    exit();
  }

  failed |= run_order_test(0);
  failed |= run_order_test(1);

  printf(1, "\n=== Boost Order Test %s ===\n",
         failed ? "FAILED" : "PASSED");

  exit();
}