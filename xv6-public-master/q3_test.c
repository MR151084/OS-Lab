// change 3p: Q3 lottery scheduling experiment
#include "types.h"
#include "stat.h"
#include "user.h"
#include "sched.h"

#define CHILDREN 3
#define SHORT_SAMPLES 60
#define LONG_SAMPLES 1200
#define MEASURE_TICKS 1450

static struct sched_event events[SCHED_TRACE_CAPACITY];
static int pids[CHILDREN];
static int tickets[CHILDREN] = {10, 20, 30};
static int short_count[CHILDREN];
static int long_count[CHILDREN];

static void
print_results(char *title, int count[], int total)
{
  int i, percent100;
  printf(1, "\n%s (%d dispatches)\n", title, total);
  printf(1, "PID  Tickets  Dispatches  Share\n");
  for(i = 0; i < CHILDREN; i++){
    percent100 = total ? count[i] * 10000 / total : 0;
    printf(1, "%d    %d       %d         %d.%d%d%%\n",
           pids[i], tickets[i], count[i], percent100 / 100,
           (percent100 / 10) % 10, percent100 % 10);
  }
}

int
main(void)
{
  int ready[2], gate[2];
  int i, j, n, pid, sample_count = 0;
  int created = 0;
  char token = 'R';
  uint start, end;

  printf(1, "\n=== Q3 Lottery Test ===\n");
  printf(1, "VICEOS_VERSION=%d\n", VICEOS_VERSION);
#if VICEOS_VERSION != 1
  printf(1, "FAIL: rebuild using VICEOS_VERSION=1\n");
  exit();
#endif

  if(setqueue(getpid(), Q0) < 0 || setpriority(getpid(), 0) < 0){
    printf(1, "FAIL: cannot configure controller\n");
    exit();
  }
  if(pipe(ready) < 0){
    printf(1, "FAIL: ready pipe\n");
    exit();
  }
  if(pipe(gate) < 0){
    printf(1, "FAIL: gate pipe\n");
    close(ready[0]); close(ready[1]);
    exit();
  }

  for(i = 0; i < CHILDREN; i++){
    pid = fork();
    if(pid < 0){
      printf(1, "FAIL: fork\n");
      goto cleanup;
    }
    if(pid == 0){
      close(ready[0]);
      close(gate[1]);
      if(write(ready[1], &token, 1) != 1) exit();
      close(ready[1]);
      if(read(gate[0], &token, 1) != 1) exit();
      close(gate[0]);
      for(;;) ;
    }
    pids[created++] = pid;
  }

  close(ready[1]);
  close(gate[0]);
  for(i = 0; i < CHILDREN; i++){
    if(read(ready[0], &token, 1) != 1){
      printf(1, "FAIL: child readiness\n");
      goto stop_children;
    }
  }
  close(ready[0]);

  for(i = 0; i < CHILDREN; i++){
    if(setqueue(pids[i], Q3) < 0 || settickets(pids[i], tickets[i]) < 0){
      printf(1, "FAIL: child configuration\n");
      goto stop_children;
    }
  }

  start = uptime();
  for(i = 0; i < CHILDREN; i++){
    if(write(gate[1], &token, 1) != 1){
      printf(1, "FAIL: release child\n");
      goto stop_children;
    }
  }
  close(gate[1]);
  printf(1, "Measuring for %d ticks; start=%d\n", MEASURE_TICKS, start);
  sleep(MEASURE_TICKS);
  end = uptime();

  // Capture trace before child teardown can add extra dispatches.
  n = getschedtrace(events, SCHED_TRACE_CAPACITY);
  if(n < 0){
    printf(1, "FAIL: getschedtrace\n");
    goto stop_children;
  }
  printf(1, "First 20 Q3 dispatches (tick:PID):\n");
  for(i = 0; i < n; i++){
    if(events[i].type != SCHED_EVENT_DISPATCH ||
       events[i].from_queue != Q3 ||
       events[i].tick < start || events[i].tick >= end)
      continue;
    for(j = 0; j < CHILDREN; j++){
      if(events[i].pid != pids[j]) continue;
      if(sample_count < 20)
        printf(1, "%d:%d ", events[i].tick, events[i].pid);
      if(sample_count < SHORT_SAMPLES) short_count[j]++;
      if(sample_count < LONG_SAMPLES) long_count[j]++;
      sample_count++;
      break;
    }
  }

  printf(1, "\nWindow: [%d, %d); child dispatches: %d\n", start, end, sample_count);
  if(sample_count < LONG_SAMPLES){
    printf(1, "FAIL: fewer than %d child dispatches; inspect trace and environment\n", LONG_SAMPLES);
  } else {
    print_results("Short sample", short_count, SHORT_SAMPLES);
    print_results("Long sample", long_count, LONG_SAMPLES);
    printf(1, "Expected shares: 16.67%%, 33.33%%, 50.00%%\n");
    printf(1, "Repeat with three different nonzero seeds and average long shares.\n");
  }

stop_children:
  close(gate[1]);
  close(ready[0]);
  for(i = 0; i < created; i++) kill(pids[i]);
  for(i = 0; i < created; i++) wait();
  exit();

cleanup:
  close(ready[0]); close(ready[1]);
  close(gate[0]); close(gate[1]);
  for(i = 0; i < created; i++) kill(pids[i]);
  for(i = 0; i < created; i++) wait();
  exit();
}
