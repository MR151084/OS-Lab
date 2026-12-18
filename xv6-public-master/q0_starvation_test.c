#include "types.h"
#include "stat.h"
#include "user.h"
#include "sched.h"

#define STARVATION_TICKS 400
#define P1_PRIORITY 1
#define P2_PRIORITY 5

#define EVENT_P1_START  1
#define EVENT_P1_FINISH 2
#define EVENT_P2_START  3

struct starvation_event {
  int type;
  int pid;
  int tick;
};

// Report an execution event to the parent.
static int
report_event(int fd, int type, int tick)
{
  struct starvation_event event;

  event.type = type;
  event.pid = getpid();
  event.tick = tick;

  return write(fd, &event, sizeof(event)) == sizeof(event)
         ? 0 : -1;
}

int
main(void)
{
  int gate1[2];
  int gate2[2];
  int report[2];

  int p1, p2;
  int token = 1;
  int self = getpid();
  int failed = 0;
  int i;

  struct sched_info saved;
  struct starvation_event events[3];

  printf(1, "\n=== Q0 Intra-Queue Starvation Test ===\n");
  printf(1, "ViceOS Version: %d\n", VICEOS_VERSION);

  if(getschedinfo(self, &saved) < 0){
    printf(1, "FAIL: getschedinfo\n");
    exit();
  }

  // Keep the parent in Q0 with the highest priority
  // only during test preparation.
  if(setqueue(self, Q0) < 0 ||
     setpriority(self, 0) < 0){
    printf(1, "FAIL: configure parent\n");
    exit();
  }

  if(pipe(gate1) < 0){
    printf(1, "FAIL: gate1 pipe\n");
    exit();
  }

  if(pipe(gate2) < 0){
    printf(1, "FAIL: gate2 pipe\n");
    close(gate1[0]);
    close(gate1[1]);
    exit();
  }

  if(pipe(report) < 0){
    printf(1, "FAIL: report pipe\n");
    close(gate1[0]);
    close(gate1[1]);
    close(gate2[0]);
    close(gate2[1]);
    exit();
  }

  // Create P1.
  p1 = fork();

  if(p1 < 0){
    printf(1, "FAIL: fork P1\n");
    exit();
  }

  if(p1 == 0){

    close(gate1[1]);
    close(gate2[0]);
    close(gate2[1]);
    close(report[0]);

    // Wait until parent releases P1.
    if(read(gate1[0], &token, sizeof(token))
         != sizeof(token))
      exit();

    close(gate1[0]);

    // Start the 400-tick CPU-bound workload.
    int start_tick = uptime();

    if(report_event(report[1], EVENT_P1_START,
                    start_tick) < 0)
      exit();

    while((uint)uptime() - (uint)start_tick
          < STARVATION_TICKS)
      ;

    if(report_event(report[1], EVENT_P1_FINISH,
                    uptime()) < 0)
      exit();

    close(report[1]);
    exit();
  }

  // Create P2.
  p2 = fork();

  if(p2 < 0){
    printf(1, "FAIL: fork P2\n");

    close(gate1[1]);
    close(gate2[0]);
    close(gate2[1]);
    close(report[0]);
    close(report[1]);

    wait();
    exit();
  }

  if(p2 == 0){

    close(gate1[0]);
    close(gate1[1]);
    close(gate2[1]);
    close(report[0]);

    // Wait until parent releases P2.
    if(read(gate2[0], &token, sizeof(token))
         != sizeof(token))
      exit();

    close(gate2[0]);

    // This event records P2's first CPU execution.
    if(report_event(report[1], EVENT_P2_START,
                    uptime()) < 0)
      exit();

    close(report[1]);
    exit();
  }

  // Parent keeps only the write ends of gate pipes
  // and the read end of the report pipe.
  close(gate1[0]);
  close(gate2[0]);
  close(report[1]);

  // Configure both children in Q0.
  if(setqueue(p1, Q0) < 0 ||
     setpriority(p1, P1_PRIORITY) < 0 ||
     setqueue(p2, Q0) < 0 ||
     setpriority(p2, P2_PRIORITY) < 0){

    printf(1, "FAIL: configure children\n");
    failed = 1;
  }

  // Release both children.
  if(!failed){
    if(write(gate1[1], &token, sizeof(token))
         != sizeof(token))
      failed = 1;

    if(write(gate2[1], &token, sizeof(token))
         != sizeof(token))
      failed = 1;
  }

  close(gate1[1]);
  close(gate2[1]);

  if(failed){
    kill(p1);
    kill(p2);
    close(report[0]);

    wait();
    wait();

    setqueue(self, saved.queue);
    setpriority(self, saved.priority);

    exit();
  }

  printf(1, "P1: Q0, Priority=%d\n", P1_PRIORITY);
  printf(1, "P2: Q0, Priority=%d\n", P2_PRIORITY);
  printf(1, "Measurement interval: %d ticks\n",
         STARVATION_TICKS);

  // The parent sleeps in Q3 while both Q0 processes run.
  if(setqueue(self, Q3) < 0){
    printf(1, "FAIL: configure parent queue\n");
    kill(p1);
    kill(p2);
    close(report[0]);
    wait();
    wait();
    exit();
  }

  // P1 should finish after 400 ticks.
  // P2 should get CPU only after P1 exits.
  sleep(STARVATION_TICKS + 50);

  // Read execution events.
  for(i = 0; i < 3; i++){

    if(read(report[0], &events[i],
            sizeof(events[i])) != sizeof(events[i])){

      printf(1, "FAIL: read event %d\n", i);
      failed = 1;
      break;
    }
  }

  close(report[0]);

  wait();
  wait();

  // Restore parent's original scheduler configuration.
  if(setqueue(self, saved.queue) < 0 ||
     setpriority(self, saved.priority) < 0)
    failed = 1;

  if(!failed){

    printf(1, "\nObserved execution events:\n");

    for(i = 0; i < 3; i++){

      char *name;

      if(events[i].type == EVENT_P1_START)
        name = "P1_START";
      else if(events[i].type == EVENT_P1_FINISH)
        name = "P1_FINISH";
      else
        name = "P2_FIRST_RUN";

      printf(1, "%s: PID=%d Tick=%d\n",
             name, events[i].pid, events[i].tick);
    }

    // P1 must complete at least 400 ticks after starting.
#if VICEOS_VERSION == 3

    // Boost should allow P2 to run before P1 finishes.
    if(events[0].type != EVENT_P1_START ||
       events[1].type != EVENT_P2_START ||
       events[2].type != EVENT_P1_FINISH ||
       events[1].tick >= events[2].tick){
      failed = 1;
    }

    if(events[2].tick - events[0].tick <
       STARVATION_TICKS){
      failed = 1;
    }

#else

    // Without Boost, P2 runs only after P1 finishes.
    if(events[0].type != EVENT_P1_START ||
       events[1].type != EVENT_P1_FINISH ||
       events[2].type != EVENT_P2_START ||
       events[2].tick < events[1].tick){
      failed = 1;
    }

    if(events[1].tick - events[0].tick <
       STARVATION_TICKS){
      failed = 1;
    }

#endif
  }

  if(!failed){

#if VICEOS_VERSION == 3
    printf(1, "PASS: Boost allowed P2 to run before P1 finished\n");
    printf(1, "PASS: P1 completed after temporary Boost\n");
#else
    printf(1, "PASS: P2 received no CPU while P1 was executing\n");
    printf(1, "PASS: P2 received CPU after P1 finished\n");
#endif

  }
  else{
    printf(1, "\nFAIL: Q0 starvation behavior\n");
  }

  printf(1, "=== Q0 Starvation Test Finished ===\n");

  exit();
}