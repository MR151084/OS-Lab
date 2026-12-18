#include "types.h"
#include "stat.h"
#include "user.h"
#include "sched.h"

#define STARVATION_TICKS 400
#define STARTED_GROUP 7
#define INITIAL_GROUP 0

int
main(void)
{
  int ready_pipe[2];
  int release_pipe[2];

  int child;
  int token = 1;
  int self = getpid();

  int failed = 0;
  int child_started = 0;

  uint start_tick;
  uint end_tick;
  uint verify_start;

  struct sched_info saved;
  struct sched_info info;

#if VICEOS_VERSION != 1
  printf(1, "\nPlease run this test with ViceOS 1.0\n");
  exit();
#endif

  printf(1, "\n=== Inter-Queue Starvation Test ===\n");
  printf(1, "ViceOS Version: %d\n", VICEOS_VERSION);

  if(getschedinfo(self, &saved) < 0){
    printf(1, "FAIL: getschedinfo\n");
    exit();
  }

  // The test process itself acts as the Q0 CPU-bound workload.
  if(setqueue(self, Q0) < 0 ||
     setpriority(self, 1) < 0){
    printf(1, "FAIL: configure Q0 process\n");
    exit();
  }

  if(pipe(ready_pipe) < 0){
    printf(1, "FAIL: ready pipe\n");
    exit();
  }

  if(pipe(release_pipe) < 0){
    printf(1, "FAIL: release pipe\n");
    close(ready_pipe[0]);
    close(ready_pipe[1]);
    exit();
  }

  child = fork();

  if(child < 0){
    printf(1, "FAIL: fork\n");

    close(ready_pipe[0]);
    close(ready_pipe[1]);
    close(release_pipe[0]);
    close(release_pipe[1]);

    exit();
  }

  // Q3 CPU-bound process.
  if(child == 0){

    close(ready_pipe[0]);
    close(release_pipe[1]);

    // Tell the parent that the child is ready.
    if(write(ready_pipe[1], &token, sizeof(token))
         != sizeof(token))
      exit();

    close(ready_pipe[1]);

    // Wait until the parent starts the experiment.
    if(read(release_pipe[0], &token, sizeof(token))
         != sizeof(token))
      exit();

    close(release_pipe[0]);

    // This marker is set on the child's first execution
    // after being released.
    if(setgroup(getpid(), STARTED_GROUP) < 0)
      exit();

    // Remain CPU-bound.
    while(1)
      ;

    exit();
  }

  // Parent process.
  close(ready_pipe[1]);
  close(release_pipe[0]);

  // Wait until the child is sleeping on the release pipe.
  if(read(ready_pipe[0], &token, sizeof(token))
       != sizeof(token)){

    printf(1, "FAIL: child readiness\n");

    close(ready_pipe[0]);
    close(release_pipe[1]);

    kill(child);
    wait();
    exit();
  }

  close(ready_pipe[0]);

  // Configure the child in Q3 before releasing it.
  if(setqueue(child, Q3) < 0 ||
     setpriority(child, 5) < 0 ||
     setgroup(child, INITIAL_GROUP) < 0){

    printf(1, "FAIL: configure Q3 process\n");

    close(release_pipe[1]);
    kill(child);
    wait();

    setqueue(self, saved.queue);
    setpriority(self, saved.priority);

    exit();
  }

  printf(1, "Q0 process: PID=%d, Priority=1\n", self);
  printf(1, "Q3 process: PID=%d\n", child);
  printf(1, "Measurement interval: %d ticks\n",
         STARVATION_TICKS);

  // Start the measurement.
  start_tick = uptime();

  // Release the Q3 process into RUNNABLE state.
  if(write(release_pipe[1], &token, sizeof(token))
       != sizeof(token)){

    printf(1, "FAIL: release child\n");

    close(release_pipe[1]);
    kill(child);
    wait();
    exit();
  }

  close(release_pipe[1]);

  // Keep the parent continuously executing in Q0.
  while((uint)uptime() - start_tick < STARVATION_TICKS)
    ;

  end_tick = uptime();

  // Check whether the Q3 process received CPU time.
  if(getschedinfo(child, &info) < 0){

    printf(1, "FAIL: getschedinfo child\n");
    failed = 1;
  }
  else{

    printf(1, "\nResults after measurement:\n");
    printf(1, "Elapsed ticks: %d\n",
           end_tick - start_tick);

    printf(1, "Child queue: Q%d\n", info.queue);
    printf(1, "Child group: %d\n", info.group_id);

    if(info.queue == Q3 &&
       info.group_id == INITIAL_GROUP){

      printf(1, "PASS: Q3 process received no CPU during measurement\n");
      printf(1, "Q3 dispatches during measurement: 0\n");

    }
    else{

      printf(1, "FAIL: Q3 process executed or changed queue\n");
      failed = 1;
    }
  }

  // End the starvation condition by moving the parent
  // from Q0 to Q3.
  if(setqueue(self, Q3) < 0){

    printf(1, "FAIL: move parent out of Q0\n");
    failed = 1;
  }
  else{

    // Give the waiting Q3 process an opportunity to execute.
    verify_start = uptime();

    while((uint)uptime() - verify_start < 50){

      if(getschedinfo(child, &info) < 0)
        break;

      if(info.group_id == STARTED_GROUP){
        child_started = 1;
        break;
      }
    }

    if(child_started){
      printf(1, "PASS: Q3 process executed after Q0 became inactive\n");
    }
    else{
      printf(1, "FAIL: Q3 process did not execute after Q0 became inactive\n");
      failed = 1;
    }
  }

  // Stop and reap the child.
  kill(child);
  wait();

  // Restore the parent's original scheduler configuration.
  setqueue(self, saved.queue);
  setpriority(self, saved.priority);

  if(failed == 0)
    printf(1, "\n=== Inter-Queue Starvation Test PASSED ===\n");
  else
    printf(1, "\n=== Inter-Queue Starvation Test FAILED ===\n");

  exit();
}