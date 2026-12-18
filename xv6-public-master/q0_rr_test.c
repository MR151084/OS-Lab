#include "types.h"
#include "stat.h"
#include "user.h"
#include "sched.h"

#define NCHILD 3
#define ROUNDS 6

struct rr_event {
  int pid;
  int round;
};

int
main(void)
{
  int gate[2];
  int report[2];
  int pids[NCHILD];
  int first_order[NCHILD];
  int seen[NCHILD] = {0};

  int self = getpid();
  int token = 1;
  int created = 0;
  int failed = 0;
  int i, j, k;

  struct sched_info saved;
  struct rr_event event;

  struct rr_event events[NCHILD * ROUNDS];

  printf(1, "\n=== Q0 Round Robin Test ===\n");

  if(getschedinfo(self, &saved) < 0){
    printf(1, "FAIL: getschedinfo\n");
    exit();
  }

  // Configure parent as controller.
  if(setqueue(self, Q0) < 0 ||
     setpriority(self, 0) < 0){
    printf(1, "FAIL: parent configuration\n");
    exit();
  }

  if(pipe(gate) < 0 || pipe(report) < 0){
    printf(1, "FAIL: pipe creation\n");
    exit();
  }

  printf(1, "Creating children...\n");

  // Create children.
  for(i = 0; i < NCHILD; i++){

    pids[i] = fork();

    if(pids[i] < 0){
      printf(1, "FAIL: fork\n");
      failed = 1;
      break;
    }

    if(pids[i] == 0){

      close(gate[1]);
      close(report[0]);

      if(read(gate[0], &token, sizeof(token)) != sizeof(token))
        exit();

      close(gate[0]);

      // Remain CPU-bound and report once per timer tick.
      for(j = 0; j < ROUNDS; j++){

        int start = uptime();

        while(uptime() == start)
          ;

        event.pid = getpid();
        event.round = j;

        if(write(report[1], &event, sizeof(event))
             != sizeof(event))
          exit();
      }

      close(report[1]);
      exit();
    }

    created++;
  }

  close(gate[0]);
  close(report[1]);

  // Place all children in the same Q0 priority group.
  for(i = 0; i < created; i++){

    if(setqueue(pids[i], Q0) < 0 ||
       setpriority(pids[i], 5) < 0){
      failed = 1;
    }
  }

  // Release all children.
  for(i = 0; i < created; i++){

    if(write(gate[1], &token, sizeof(token))
         != sizeof(token)){
      failed = 1;
    }
  }

  close(gate[1]);

  // Read execution events.
  for(k = 0; k < created * ROUNDS; k++){

    if(read(report[0], &event, sizeof(event))
         != sizeof(event)){
      failed = 1;
      break;
    }

    events[k] = event;
  }

  close(report[0]);

  // Validate the observed order.
  for(k = 0; k < created * ROUNDS; k++){

    if(k >= created * ROUNDS)
      break;

    int index = -1;

    for(i = 0; i < created; i++){
      if(events[k].pid == pids[i]){
        index = i;
        break;
      }
    }

    if(index < 0){
      failed = 1;
      continue;
    }

    if(events[k].round != seen[index])
      failed = 1;

    seen[index]++;

    // Determine the initial scheduling order.
    if(k < NCHILD){

      for(j = 0; j < k; j++){
        if(first_order[j] == events[k].pid)
          failed = 1;
      }

      first_order[k] = events[k].pid;
    }
    else{
      if(events[k].pid != first_order[k % NCHILD])
        failed = 1;
    }
  }

  for(i = 0; i < created; i++){
    if(seen[i] != ROUNDS)
      failed = 1;
  }

  // Reap children.
  for(i = 0; i < created; i++)
    wait();

  // Restore parent's original configuration.
  if(setqueue(self, saved.queue) < 0 ||
     setpriority(self, saved.priority) < 0)
    failed = 1;

  printf(1, "\nObserved execution order:\n");

  if(created == NCHILD && !failed){

    for(k = 0; k < NCHILD * ROUNDS; k++){
      printf(1, "%d ", events[k].pid);

      if((k + 1) % NCHILD == 0)
        printf(1, "\n");
    }

    printf(1, "\nPASS: Round Robin in Q0\n");
  }
  else{
    printf(1, "\nFAIL: Round Robin in Q0\n");
  }

  printf(1, "=== Q0 Round Robin Test Finished ===\n");

  exit();
}