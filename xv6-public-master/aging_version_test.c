#include "types.h"
#include "stat.h"
#include "user.h"
#include "sched.h"

#define TEST_WAIT_TICKS 210

int
main(void)
{
  int gate[2];
  int child;
  int self;
  int failed = 0;
  int token = 1;
  int expected_queue;

  uint start_tick;

  struct sched_info saved;
  struct sched_info observed;

  self = getpid();

  printf(1, "\n=== Aging Version Test ===\n");
  printf(1, "ViceOS Version: %d\n", VICEOS_VERSION);

  if(getschedinfo(self, &saved) < 0){
    printf(1, "FAIL: getschedinfo\n");
    exit();
  }

  // Keep the parent in Q0 to starve the child.
  if(setqueue(self, Q0) < 0 ||
     setpriority(self, 0) < 0){
    printf(1, "FAIL: configure parent\n");
    exit();
  }

  if(pipe(gate) < 0){
    printf(1, "FAIL: pipe\n");
    exit();
  }

  child = fork();

  if(child < 0){
    printf(1, "FAIL: fork\n");
    exit();
  }

  if(child == 0){

    close(gate[1]);

    // Wait until the parent configures this process.
    if(read(gate[0], &token, sizeof(token))
         != sizeof(token))
      exit();

    close(gate[0]);

    // Remain runnable without voluntarily yielding.
    while(1)
      ;
  }

  close(gate[0]);

  // Place the child in Q3 before making it runnable.
  if(setqueue(child, Q3) < 0){
    printf(1, "FAIL: configure child\n");
    kill(child);
    wait();
    exit();
  }

  start_tick = uptime();

  if(write(gate[1], &token, sizeof(token))
       != sizeof(token)){
    printf(1, "FAIL: release child");
    kill(child);
    close(gate[1]);
    wait();
    exit();
  }

  close(gate[1]);

  printf(1, "Child PID: %d, Initial Queue: Q3\n", child);
  printf(1, "Waiting %d ticks...\n", TEST_WAIT_TICKS);

  // Parent remains in Q0 while the child waits.
  while((uint)uptime() - start_tick < TEST_WAIT_TICKS)
    ;

  if(getschedinfo(child, &observed) < 0){
    printf(1, "FAIL: getschedinfo child\n");
    failed = 1;
  }
  else{

    printf(1, "Child queue after waiting: Q%d\n",
           observed.queue);

#if VICEOS_VERSION == 1
    expected_queue = Q3;
#else
    expected_queue = Q1;
#endif

    if(observed.queue == expected_queue){
      printf(1, "PASS: Aging behavior\n");
    }
    else{
      printf(1, "FAIL: Expected Q%d, observed Q%d\n",
             expected_queue, observed.queue);
      failed = 1;
    }
  }

  // Stop and reap the child.
  kill(child);
  wait();

  // Restore parent's original scheduler configuration.
  if(setqueue(self, saved.queue) < 0 ||
     setpriority(self, saved.priority) < 0)
    failed = 1;

  if(failed == 0)
    printf(1, "=== Aging Version Test PASSED ===\n");
  else
    printf(1, "=== Aging Version Test FAILED ===\n");

  exit();
}