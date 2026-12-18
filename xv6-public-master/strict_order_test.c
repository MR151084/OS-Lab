#include "types.h"
#include "stat.h"
#include "user.h"
#include "sched.h"

#define NCHILD 4
#define WORK_TICKS 2

struct dispatch_report {
  int pid;
  int queue;
  int priority;
  int weight;
};

int
main(void)
{
  int start_pipe[2];
  int ready_pipe[2];
  int report_pipe[2];

  int queues[NCHILD] = {Q0, Q1, Q2, Q3};
  int pids[NCHILD];

  int tokens[NCHILD] = {1, 1, 1, 1};
  int token = 1;

  int self = getpid();
  int created = 0;
  int failed = 0;
  int i;

  uint start_tick;

  struct sched_info saved;
  struct sched_info info;
  struct dispatch_report event;

  printf(1, "\n=== Strict Priority Order Test ===\n");

  // Save parent's original scheduler configuration.
  if(getschedinfo(self, &saved) < 0){
    printf(1, "FAIL: getschedinfo\n");
    exit();
  }

  // Parent acts as a low-priority controller.
  if(setqueue(self, Q3) < 0 ||
     setpriority(self, 9) < 0){
    printf(1, "FAIL: configure parent\n");
    exit();
  }

  if(pipe(start_pipe) < 0 ||
     pipe(ready_pipe) < 0 ||
     pipe(report_pipe) < 0){
    printf(1, "FAIL: pipe creation\n");
    exit();
  }

  printf(1, "Creating one process in each queue...\n");

  // Create four worker processes.
  for(i = 0; i < NCHILD; i++){

    pids[i] = fork();

    if(pids[i] < 0){
      printf(1, "FAIL: fork\n");
      failed = 1;
      break;
    }

    if(pids[i] == 0){

      close(start_pipe[1]);
      close(ready_pipe[0]);
      close(report_pipe[0]);

      // Announce readiness to the parent.
      if(write(ready_pipe[1], &token, sizeof(token))
           != sizeof(token))
        exit();

      // Wait until all workers are ready.
      if(read(start_pipe[0], &token, sizeof(token))
           != sizeof(token))
        exit();

      close(start_pipe[0]);
      close(ready_pipe[1]);

      if(getschedinfo(getpid(), &info) < 0)
        exit();

      // Perform CPU-bound work.
      start_tick = uptime();

      while((uint)uptime() - start_tick < WORK_TICKS)
        ;

      // Report the queue in which this worker ran.
      event.pid = getpid();
      event.queue = info.queue;
      event.priority = info.priority;
      event.weight = info.weight;

      if(write(report_pipe[1], &event, sizeof(event))
           != sizeof(event))
        exit();

      close(report_pipe[1]);
      exit();
    }

    created++;

    // Assign the worker to its designated queue.
    if(setqueue(pids[i], queues[i]) < 0){
      printf(1, "FAIL: setqueue PID=%d\n", pids[i]);
      failed = 1;
    }

    if(queues[i] == Q0){
      if(setpriority(pids[i], 1) < 0)
        failed = 1;
    }

    if(queues[i] == Q1){
      if(setweight(pids[i], 1) < 0)
        failed = 1;
    }
  }

  close(start_pipe[0]);
  close(ready_pipe[1]);
  close(report_pipe[1]);

  // Wait until all workers have announced readiness.
  for(i = 0; i < created; i++){

    if(read(ready_pipe[0], &token, sizeof(token))
         != sizeof(token)){
      printf(1, "FAIL: readiness synchronization\n");
      failed = 1;
      break;
    }
  }

  close(ready_pipe[0]);

  // Release all workers together.
  if(write(start_pipe[1], tokens,
           created * sizeof(int)) != created * sizeof(int)){
    printf(1, "FAIL: worker release\n");
    failed = 1;
  }

  close(start_pipe[1]);

  printf(1, "\nObserved completion order:\n");

  // Receive worker reports.
  for(i = 0; i < created; i++){

    if(read(report_pipe[0], &event, sizeof(event))
         != sizeof(event)){
      printf(1, "FAIL: report read\n");
      failed = 1;
      break;
    }

    printf(1, "PID=%d Queue=Q%d Priority=%d Weight=%d\n",
           event.pid,
           event.queue,
           event.priority,
           event.weight);

    if(event.queue != queues[i])
      failed = 1;
  }

  close(report_pipe[0]);

  // Reap all children.
  for(i = 0; i < created; i++)
    wait();

  // Restore parent's original scheduler configuration.
  if(setqueue(self, saved.queue) < 0 ||
     setpriority(self, saved.priority) < 0)
    failed = 1;

  if(created != NCHILD)
    failed = 1;

  if(failed == 0){
    printf(1, "\nPASS: Strict Priority queue ordering\n");
  }
  else{
    printf(1, "\nFAIL: Strict Priority queue ordering\n");
  }

  printf(1, "=== Strict Priority Order Test Finished ===\n");

  exit();
}