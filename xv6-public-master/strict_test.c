#include "types.h"
#include "stat.h"
#include "user.h"
#include "sched.h"

#define Q1_TEST_WEIGHT 4
#define Q1_TEST_DURATION 16
#define MAX_PREEMPT_DELAY 2

int
main(void)
{
  int gate[2];
  int report[2];
  int child;
  int token = 1;

  uint start_tick;
  uint elapsed;

  int failed = 0;
  struct sched_info saved;

  printf(1, "\n=== Strict Priority Test ===\n");

  // Save parent's original scheduler configuration.
  if(getschedinfo(getpid(), &saved) < 0){
    printf(1, "FAIL: getschedinfo\n");
    exit();
  }

  // Parent must belong to Q0.
  if(setqueue(getpid(), Q0) < 0){
    printf(1, "FAIL: setqueue parent\n");
    exit();
  }

  if(pipe(gate) < 0 || pipe(report) < 0){
    printf(1, "FAIL: pipe creation\n");
    exit();
  }

  child = fork();

  if(child < 0){
    printf(1, "FAIL: fork\n");
    exit();
  }

  if(child == 0){

    close(gate[1]);
    close(report[0]);

    // Wait until the parent releases the child.
    if(read(gate[0], &token, sizeof(token)) != sizeof(token))
      exit();

    close(gate[0]);

    // Record the time immediately before waking the parent.
    start_tick = uptime();

    if(write(report[1], &start_tick, sizeof(start_tick))
         != sizeof(start_tick))
      exit();

    // Continue running for a while.
    // The parent should preempt us before our 8-tick quantum ends.
    while((uint)uptime() - start_tick < Q1_TEST_DURATION)
      ;

    close(report[1]);
    exit();
  }

  close(gate[0]);
  close(report[1]);

  // Configure child as a Q1 process.
  // This is done by the parent before releasing the child.
  if(setqueue(child, Q1) < 0 ||
     setweight(child, Q1_TEST_WEIGHT) < 0){
    printf(1, "FAIL: configure child\n");
    failed = 1;
  }

  printf(1, "Parent: Q0\n");
  printf(1, "Child: Q1, Weight=%d, Quantum=%d ticks\n",
         Q1_TEST_WEIGHT, 2 * Q1_TEST_WEIGHT);

  // Release the Q1 child.
  if(write(gate[1], &token, sizeof(token)) != sizeof(token))
    failed = 1;

  close(gate[1]);

  // Wait until the child wakes the parent.
  if(read(report[0], &start_tick, sizeof(start_tick))
       != sizeof(start_tick)){
    printf(1, "FAIL: report read\n");
    failed = 1;
  }
  else{

    // This point is reached only after the parent gets CPU again.
    elapsed = (uint)uptime() - start_tick;

    printf(1, "\nQ0 wake-to-dispatch delay: %d ticks\n",
           elapsed);

    if(elapsed <= MAX_PREEMPT_DELAY){
      printf(1, "PASS: Strict Priority preemption\n");
    }
    else{
      printf(1, "FAIL: Q1 was not preempted promptly\n");
      failed = 1;
    }
  }

  close(report[0]);

  // Wait for the child to finish.
  wait();

  // Restore parent's original queue.
  if(setqueue(getpid(), saved.queue) < 0)
    failed = 1;

  if(failed)
    printf(1, "\n=== Strict Priority Test FAILED ===\n");
  else
    printf(1, "\n=== Strict Priority Test PASSED ===\n");

  exit();
}