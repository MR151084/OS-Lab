#include "types.h"
#include "stat.h"
#include "user.h"
#include "sched.h"

#define NCHILD 3
#define TEST_TICKS 240

int
main(void)
{
  int gate[2];
  int pids[NCHILD];
  int weights[NCHILD] = {1, 2, 3};
  uint deadline;

  int i;
  int created = 0;
  int failed = 0;

  printf(1, "\n=== Q1 Weighted Round Robin Test ===\n");

  if(pipe(gate) < 0){
    printf(1, "FAIL: pipe creation\n");
    exit();
  }

  // Create three CPU-bound child processes.
  for(i = 0; i < NCHILD; i++){

    pids[i] = fork();

    if(pids[i] < 0){
      printf(1, "FAIL: fork\n");
      failed = 1;
      break;
    }

    if(pids[i] == 0){

      close(gate[1]);

      // Wait until the parent releases the process.
      if(read(gate[0], &deadline, sizeof(deadline))
           != sizeof(deadline))
        exit();

      close(gate[0]);

      // Keep the process runnable until the deadline.
      while((uint)uptime() < deadline)
        ;

      exit();
    }

    created++;
  }

  close(gate[0]);

  // Configure all children before releasing them.
  for(i = 0; i < created; i++){

    if(setqueue(pids[i], Q1) < 0){
      printf(1, "FAIL: setqueue PID=%d\n", pids[i]);
      failed = 1;
    }

    if(setweight(pids[i], weights[i]) < 0){
      printf(1, "FAIL: setweight PID=%d\n", pids[i]);
      failed = 1;
    }
  }

  // Give all processes a common execution deadline.
  deadline = uptime() + TEST_TICKS;

  printf(1, "\nQ1 test processes:\n");

  for(i = 0; i < created; i++){
    printf(1, "PID=%d Weight=%d Quantum=%d ticks\n",
           pids[i], weights[i], 2 * weights[i]);
  }

  printf(1, "\nRunning until tick %d...\n", deadline);

  // Release all children.
  for(i = 0; i < created; i++){

    if(write(gate[1], &deadline, sizeof(deadline))
         != sizeof(deadline)){
      printf(1, "FAIL: releasing child\n");
      failed = 1;
    }
  }

  close(gate[1]);

  // Wait for all children.
  for(i = 0; i < created; i++){

    if(wait() < 0)
      failed = 1;
  }

  if(created != NCHILD)
    failed = 1;

  if(failed == 0)
    printf(1, "\nPASS: Q1 workload completed\n");
  else
    printf(1, "\nFAIL: Q1 workload\n");

  printf(1, "=== Q1 Test Finished ===\n");

  exit();
}