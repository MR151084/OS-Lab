#include "types.h"
#include "stat.h"
#include "user.h"
#include "sched.h"

#define BOOST_TEST_MARGIN 25
#define BOOST_MARKER_GROUP 7
#define INITIAL_GROUP 0

//change 3p
static struct sched_event events[SCHED_TRACE_CAPACITY];
static int run_boost_end_test(int use_sleep)
{
  int ready[2], release[2];
  int child, token = 1;
  int i, n;
  int seen_start = 0;
  int seen_end = 0;
  uint start;
  struct sched_info info;

  printf(1, "\n=== Boost End on %s Test ===\n",
         use_sleep ? "Sleep" : "Exit");

  if(pipe(ready) < 0)
    return -1;

  if(pipe(release) < 0){
    close(ready[0]);
    close(ready[1]);
    return -1;
  }

  child = fork();

  if(child < 0){
    close(ready[0]);
    close(ready[1]);
    close(release[0]);
    close(release[1]);
    return -1;
  }

  if(child == 0){
    close(ready[0]);
    close(release[1]);

    if(write(ready[1], &token, sizeof(token))
       != sizeof(token))
      exit();

    close(ready[1]);

    if(read(release[0], &token, sizeof(token))
       != sizeof(token))
      exit();

    close(release[0]);

    // End boost by sleeping or exiting.
    if(use_sleep){
      sleep(100);
      while(1)
        ;
    }

    exit();
  }

  close(ready[1]);
  close(release[0]);

  if(read(ready[0], &token, sizeof(token))
     != sizeof(token)){
    close(ready[0]);
    close(release[1]);
    kill(child);
    wait();
    return -1;
  }

  close(ready[0]);

  if(setqueue(getpid(), Q0) < 0 ||
     setpriority(getpid(), 1) < 0 ||
     setqueue(child, Q3) < 0 ||
     setpriority(child, 5) < 0){

    close(release[1]);
    kill(child);
    wait();
    return -1;
  }

  start = uptime();

  if(write(release[1], &token, sizeof(token))
     != sizeof(token)){
    close(release[1]);
    kill(child);
    wait();
    return -1;
  }

  close(release[1]);

  while((uint)(uptime() - start) <
        BOOST_THRESHOLD + BOOST_TEST_MARGIN)
    ;

  n = getschedtrace(events, SCHED_TRACE_CAPACITY);

  for(i = 0; i < n; i++){

    if(events[i].pid != child)
      continue;

    if(events[i].type == SCHED_EVENT_BOOST_START &&
       events[i].from_queue == Q1 &&
       events[i].to_queue == Q0){

      seen_start = 1;
      printf(1, "PASS: Boost started at tick %d\n",
             events[i].tick);
    }

    if(seen_start &&
       events[i].type == SCHED_EVENT_BOOST_END &&
       events[i].from_queue == Q0 &&
       events[i].to_queue == Q1){

      seen_end = 1;
      printf(1, "PASS: Boost ended at tick %d\n",
             events[i].tick);
    }
  }

  if(use_sleep){
    if(getschedinfo(child, &info) < 0 ||
       info.queue != Q1){
      printf(1, "FAIL: Queue restoration\n");
      seen_end = 0;
    }
    else{
      printf(1, "PASS: Queue restored to Q1\n");
    }
  }

  kill(child);
  wait();

  if(seen_start && seen_end){
    printf(1, "=== Boost End Test PASSED ===\n");
    return 0;
  }

  printf(1, "=== Boost End Test FAILED ===\n");
  return -1;
}

int
main(void)
{
  int ready_pipe[2];
  int release_pipe[2];
  int child;
  int token = 1;
  int failed = 0;

  uint start_tick;

  struct sched_info info;

#if !VICEOS_BOOST_ENABLED
  printf(1, "\nFAIL: Boost is disabled in this ViceOS version\n");
  exit();
#endif

  printf(1, "\n=== Temporary Boost Test ===\n");
  printf(1, "ViceOS Version: %d\n", VICEOS_VERSION);

  // Create synchronization pipes.
  if(pipe(ready_pipe) < 0){
    printf(1, "FAIL: ready pipe creation\n");
    exit();
  }

  if(pipe(release_pipe) < 0){
    printf(1, "FAIL: release pipe creation\n");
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

  // Child process.
  if(child == 0){

    close(ready_pipe[0]);
    close(release_pipe[1]);

    // Notify parent that the child is ready.
    if(write(ready_pipe[1], &token, sizeof(token))
         != sizeof(token))
      exit();

    close(ready_pipe[1]);

    // Wait until parent releases the child.
    if(read(release_pipe[0], &token, sizeof(token))
         != sizeof(token))
      exit();

    close(release_pipe[0]);

    // This marker is set only after child receives CPU time.
    if(setgroup(getpid(), BOOST_MARKER_GROUP) < 0)
      exit();

    // Remain runnable.
    while(1)
      ;

    exit();
  }

  // Parent process.
  close(ready_pipe[1]);
  close(release_pipe[0]);

  // Wait until child is ready.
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

  // Configure child before releasing it.
  if(setqueue(child, Q3) < 0 ||
     setpriority(child, 5) < 0 ||
     setgroup(child, INITIAL_GROUP) < 0){

    printf(1, "FAIL: child configuration\n");

    close(release_pipe[1]);
    kill(child);
    wait();
    exit();
  }

  // Parent continuously occupies Q0.
  if(setqueue(getpid(), Q0) < 0 ||
     setpriority(getpid(), 1) < 0){

    printf(1, "FAIL: parent configuration\n");

    close(release_pipe[1]);
    kill(child);
    wait();
    exit();
  }

  start_tick = uptime();

  // Release child into RUNNABLE state.
  if(write(release_pipe[1], &token, sizeof(token))
       != sizeof(token)){

    printf(1, "FAIL: child release\n");

    close(release_pipe[1]);
    kill(child);
    wait();
    exit();
  }

  close(release_pipe[1]);

  printf(1, "Parent: Q0, Priority=1\n");
  printf(1, "Child: Q3, Priority=5\n");

  printf(1, "Waiting %d ticks...\n",
         BOOST_THRESHOLD + BOOST_TEST_MARGIN);

  // Parent stays CPU-bound in Q0.
  while((uint)uptime() - start_tick <
        BOOST_THRESHOLD + BOOST_TEST_MARGIN)
    ;

  // Read child's scheduler information.
  if(getschedinfo(child, &info) < 0){

    printf(1, "FAIL: getschedinfo\n");

    kill(child);
    wait();
    exit();
  }

  printf(1, "\nObserved child state:\n");
  printf(1, "Queue: Q%d\n", info.queue);
  printf(1, "Priority: %d\n", info.priority);
  printf(1, "Group: %d\n", info.group_id);

  // Check that child received CPU time.
  if(info.group_id == BOOST_MARKER_GROUP){
    printf(1, "PASS: Boosted child received CPU time\n");
  }
  else{
    printf(1, "FAIL: Child did not execute during Boost\n");
    failed = 1;
  }

  // Check restoration of original queue.
  if(info.queue == Q1){
    printf(1, "PASS: Original queue restored to Q1\n");
  }
  else{
    printf(1, "FAIL: Expected Q1, observed Q%d\n",
           info.queue);
    failed = 1;
  }

  // Check that original priority is preserved.
  if(info.priority == 5){
    printf(1, "PASS: Original priority preserved\n");
  }
  else{
    printf(1, "FAIL: Priority changed unexpectedly\n");
    failed = 1;
  }

  // Stop and reap child.
  kill(child);
  wait();
  // Test boost termination on sleep.
  if (run_boost_end_test(1) < 0)
    failed = 1;

  // Test boost termination on exit.
  if (run_boost_end_test(0) < 0)
    failed = 1;

  if(failed == 0)
    printf(1, "\n=== Boost Test PASSED ===\n");
  else
    printf(1, "\n=== Boost Test FAILED ===\n");

  exit();
}