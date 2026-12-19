//change 3p
#include "types.h"
#include "stat.h"
#include "user.h"
#include "sched.h"

#define TEST_TICKS 600

static struct sched_event events[SCHED_TRACE_CAPACITY];

static void
run_scenario(int scenario)
{
  int ready[2], gate[2];
  int pid, i, n;
  int queue, priority;
  int dispatches = 0;
  int aging = 0;
  int boost_start = 0;
  int boost_end = 0;
  int first_run = -1;
  int last_run = 0;
  int max_wait = 0;
  int elapsed, gap;
  uint start, end;
  char token = 'R';
  struct sched_info info;

  if(scenario == 1){
    printf(1, "\n=== A Fair Second Chance ===\n");
    queue = Q3;
    priority = 1;
  }
  else if(scenario == 2){
    printf(1, "\n=== Still Not Important Enough ===\n");
    queue = Q3;
    priority = 5;
  }
  else{
    printf(1, "\n=== The Forgotten One ===\n");
    queue = Q0;
    priority = 5;
  }

  if(pipe(ready) < 0 || pipe(gate) < 0){
    printf(1, "FAIL: pipe\n");
    exit();
  }

  pid = fork();

  if(pid < 0){
    printf(1, "FAIL: fork\n");
    exit();
  }

  if(pid == 0){
    close(ready[0]);
    close(gate[1]);

    if(write(ready[1], &token, 1) != 1)
      exit();

    close(ready[1]);

    if(read(gate[0], &token, 1) != 1)
      exit();

    close(gate[0]);

    for(;;)
      ;
  }

  close(ready[1]);
  close(gate[0]);

  if(read(ready[0], &token, 1) != 1){
    printf(1, "FAIL: child readiness\n");
    kill(pid);
    wait();
    exit();
  }

  close(ready[0]);

  if(setqueue(pid, queue) < 0 ||
     setpriority(pid, priority) < 0 ||
     setqueue(getpid(), Q0) < 0 ||
     setpriority(getpid(), 1) < 0){

    printf(1, "FAIL: configuration\n");
    kill(pid);
    wait();
    exit();
  }

  printf(1, "Controller: Q0, Priority=1\n");
  printf(1, "Target: PID=%d Q%d Priority=%d\n",
         pid, queue, priority);

  printf(1, "Duration: %d ticks\n", TEST_TICKS);

  start = uptime();

  if(write(gate[1], &token, 1) != 1){
    printf(1, "FAIL: release child\n");
    kill(pid);
    wait();
    exit();
  }

  close(gate[1]);

  // Keep the competing Q0 process CPU-bound.
  while(uptime() - start < TEST_TICKS)
    ;

  end = uptime();

  if(getschedinfo(pid, &info) < 0){
    printf(1, "FAIL: getschedinfo\n");
    kill(pid);
    wait();
    exit();
  }

  n = getschedtrace(events, SCHED_TRACE_CAPACITY);

  if(n < 0){
    printf(1, "FAIL: getschedtrace\n");
    kill(pid);
    wait();
    exit();
  }

  printf(1, "\nTarget scheduler events:\n");

  for(i = 0; i < n; i++){

    if(events[i].pid != pid ||
       events[i].tick < start ||
       events[i].tick >= end)
      continue;

    elapsed = events[i].tick - start;

    if(events[i].type == SCHED_EVENT_DISPATCH){

      dispatches++;

      if(first_run == -1)
        first_run = elapsed;

      gap = elapsed - last_run;

      if(gap > max_wait)
        max_wait = gap;

      last_run = elapsed;

      if(dispatches <= 5)
        printf(1, "Tick +%d: DISPATCH Q%d\n",
               elapsed, events[i].to_queue);
    }

    else if(events[i].type == SCHED_EVENT_AGING){

      aging++;

      printf(1, "Tick +%d: AGING Q%d -> Q%d\n",
             elapsed,
             events[i].from_queue,
             events[i].to_queue);
    }

    else if(events[i].type == SCHED_EVENT_BOOST_START){

      boost_start++;

      printf(1, "Tick +%d: BOOST_START Q%d -> Q%d\n",
             elapsed,
             events[i].from_queue,
             events[i].to_queue);
    }

    else if(events[i].type == SCHED_EVENT_BOOST_END){

      boost_end++;

      printf(1, "Tick +%d: BOOST_END Q%d -> Q%d\n",
             elapsed,
             events[i].from_queue,
             events[i].to_queue);
    }
  }

  gap = end - start - last_run;

  if(gap > max_wait)
    max_wait = gap;

  printf(1, "\n--- Results ---\n");

  printf(1, "Elapsed ticks: %d\n", end - start);
  printf(1, "Initial queue: Q%d\n", queue);
  printf(1, "Final queue: Q%d\n", info.queue);
  printf(1, "Final priority: %d\n", info.priority);
  printf(1, "Total dispatches: %d\n", dispatches);
  printf(1, "Aging events: %d\n", aging);
  printf(1, "Boost start events: %d\n", boost_start);
  printf(1, "Boost end events: %d\n", boost_end);

  if(first_run == -1)
    printf(1, "First execution: NONE\n");
  else
    printf(1, "First execution: +%d ticks\n", first_run);

  printf(1, "Maximum observed dispatch gap: %d ticks\n",
         max_wait);

  kill(pid);
  wait();

  printf(1, "=== Scenario %d Finished ===\n", scenario);
}

int
main(void)
{
  printf(1, "\n=== ViceOS Final Evaluation ===\n");
  printf(1, "VICEOS_VERSION=%d\n", VICEOS_VERSION);

  run_scenario(1);
  run_scenario(2);
  run_scenario(3);

  printf(1, "\n=== Final Evaluation Finished ===\n");

  exit();
}