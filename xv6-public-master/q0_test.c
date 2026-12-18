#include "types.h"
#include "stat.h"
#include "user.h"
#include "sched.h"

#define NPROCS 3

struct q0_event {
  int pid;
  int queue;
  int priority;
};

int
main(void)
{
  int gate[2];
  int report[2];
  int pids[NPROCS];
  int priorities[NPROCS] = {1, 3, 5};

  int self;
  int i;
  int token = 1;
  int created = 0;
  int failed = 0;

  struct sched_info saved;
  struct sched_info info;
  struct q0_event event;

  self = getpid();

  printf(1, "\n=== Q0 Priority Scheduling Test ===\n");

  // Save the current scheduler configuration.
  if(getschedinfo(self, &saved) < 0){
    printf(1, "FAIL: getschedinfo\n");
    exit();
  }

  // Parent acts as a controller and stays runnable
  // until all children are configured and released.
  if(setqueue(self, Q0) < 0 ||
     setpriority(self, 0) < 0){
    printf(1, "FAIL: configure parent\n");
    exit();
  }

  if(pipe(gate) < 0 || pipe(report) < 0){
    printf(1, "FAIL: pipe creation\n");
    exit();
  }

  printf(1, "Creating three Q0 processes...\n");

  // Create three children.
  for(i = 0; i < NPROCS; i++){

    pids[i] = fork();

    if(pids[i] < 0){
      printf(1, "FAIL: fork\n");
      failed = 1;
      break;
    }

    if(pids[i] == 0){

      close(gate[1]);
      close(report[0]);

      // Wait until the parent releases all children.
      if(read(gate[0], &token, 1) != 1)
        exit();

      close(gate[0]);

      // Read the actual scheduler configuration.
      if(getschedinfo(getpid(), &info) < 0)
        exit();

      event.pid = getpid();
      event.queue = info.queue;
      event.priority = info.priority;

      write(report[1], &event, sizeof(event));

      close(report[1]);
      exit();
    }

    created++;
  }

  close(gate[0]);
  close(report[1]);

  // Configure all children before releasing them.
  for(i = 0; i < created; i++){

    if(setqueue(pids[i], Q0) < 0){
      printf(1, "FAIL: setqueue PID %d\n", pids[i]);
      failed = 1;
    }

    if(setpriority(pids[i], priorities[i]) < 0){
      printf(1, "FAIL: setpriority PID %d\n", pids[i]);
      failed = 1;
    }
  }

  // Release all children.
  for(i = 0; i < created; i++){
    if(write(gate[1], &token, 1) != 1)
      failed = 1;
  }

  close(gate[1]);

  printf(1, "\nObserved dispatch order:\n");

  // Receive execution reports.
  for(i = 0; i < created; i++){

    if(read(report[0], &event, sizeof(event)) != sizeof(event)){
      printf(1, "FAIL: report read\n");
      failed = 1;
      break;
    }

    printf(1, "PID=%d Queue=%d Priority=%d\n",
           event.pid, event.queue, event.priority);

    if(event.queue != Q0 ||
       event.priority != priorities[i]){
      failed = 1;
    }
  }

  close(report[0]);

  // Reap all children.
  for(i = 0; i < created; i++)
    wait();

  // Restore parent's original scheduler configuration.
  if(setqueue(self, saved.queue) < 0 ||
     setpriority(self, saved.priority) < 0){
    failed = 1;
  }

  if(created != NPROCS)
    failed = 1;

  if(failed == 0){
    printf(1, "\nPASS: Priority Scheduling\n");
  } else {
    printf(1, "\nFAIL: Priority Scheduling\n");
  }

  printf(1, "=== Q0 Test Finished ===\n");

  exit();
}