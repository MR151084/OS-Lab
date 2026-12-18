#include "types.h"
#include "stat.h"
#include "user.h"
#include "sched.h"

#define BOOST_TEST_MARGIN 25
#define BOOST_CHECK_BEFORE 200
#define BOOST_MARKER_GROUP 7
#define INITIAL_GROUP 0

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
  printf(1, "\nFAIL: Boost is disabled\n");
  exit();
#endif

  printf(1, "\n=== Boost Hierarchy Test ===\n");
  printf(1, "ViceOS Version: %d\n", VICEOS_VERSION);

  if(pipe(ready_pipe) < 0 ||
     pipe(release_pipe) < 0){
    printf(1, "FAIL: pipe creation\n");
    exit();
  }

  child = fork();

  if(child < 0){
    printf(1, "FAIL: fork\n");
    exit();
  }

  // Child process.
  if(child == 0){

    close(ready_pipe[0]);
    close(release_pipe[1]);

    // Notify parent that child is ready.
    if(write(ready_pipe[1], &token, sizeof(token))
         != sizeof(token))
      exit();

    close(ready_pipe[1]);

    // Wait until parent releases the child.
    if(read(release_pipe[0], &token, sizeof(token))
         != sizeof(token))
      exit();

    close(release_pipe[0]);

    // Marker proves that child received CPU time.
    if(setgroup(getpid(), BOOST_MARKER_GROUP) < 0)
      exit();

    // Remain runnable.
    while(1)
      ;
  }

  // Parent process.
  close(ready_pipe[1]);
  close(release_pipe[0]);

  // Wait until child is ready and sleeping.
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

  // Configure child: Q0, lower priority.
  if(setqueue(child, Q0) < 0 ||
     setpriority(child, 5) < 0 ||
     setgroup(child, INITIAL_GROUP) < 0){

    printf(1, "FAIL: child configuration\n");

    close(release_pipe[1]);
    kill(child);
    wait();
    exit();
  }

  // Configure parent: Q0, higher priority.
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
  printf(1, "Child: Q0, Priority=5\n");

  // Check that child has not executed before Boost.
  while((uint)uptime() - start_tick < BOOST_CHECK_BEFORE)
    ;

  if(getschedinfo(child, &info) < 0){
    printf(1, "FAIL: getschedinfo before Boost\n");
    failed = 1;
  }
  else if(info.group_id == INITIAL_GROUP){
    printf(1, "PASS: Lower-priority child did not run normally\n");
  }
  else{
    printf(1, "FAIL: Child ran before Boost\n");
    failed = 1;
  }

  // Wait until Boost has activated and ended.
  while((uint)uptime() - start_tick <
        BOOST_THRESHOLD + BOOST_TEST_MARGIN)
    ;

  if(getschedinfo(child, &info) < 0){
    printf(1, "FAIL: getschedinfo after Boost\n");
    failed = 1;
  }
  else{

    printf(1, "\nObserved child state:\n");
    printf(1, "Queue: Q%d\n", info.queue);
    printf(1, "Priority: %d\n", info.priority);
    printf(1, "Group: %d\n", info.group_id);

    if(info.group_id == BOOST_MARKER_GROUP){
      printf(1, "PASS: Boost overrode normal Q0 priority\n");
    }
    else{
      printf(1, "FAIL: Child did not execute during Boost\n");
      failed = 1;
    }

    if(info.queue == Q0){
      printf(1, "PASS: Original Q0 restored\n");
    }
    else{
      printf(1, "FAIL: Expected Q0, observed Q%d\n",
             info.queue);
      failed = 1;
    }

    if(info.priority == 5){
      printf(1, "PASS: Original priority preserved\n");
    }
    else{
      printf(1, "FAIL: Priority changed unexpectedly\n");
      failed = 1;
    }
  }

  kill(child);
  wait();

  if(failed == 0)
    printf(1, "\n=== Boost Hierarchy Test PASSED ===\n");
  else
    printf(1, "\n=== Boost Hierarchy Test FAILED ===\n");

  exit();
}