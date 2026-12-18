
#include "types.h"
#include "stat.h"
#include "user.h"
#include "sched.h"

int
main(void)
{
  int pid;
  struct sched_info info;
  int failed = 0;

  pid = getpid();

  printf(1, "\n=== Scheduler Syscall Test ===\n");
  printf(1, "Testing process PID: %d\n", pid);

  // Test initial information retrieval.
  if(getschedinfo(pid, &info) < 0){
    printf(1, "FAIL: getschedinfo initial\n");
    failed++;
  } else {
    printf(1, "Initial: queue=%d priority=%d weight=%d group=%d tickets=%d\n",
           info.queue, info.priority, info.weight,
           info.group_id, info.tickets);
  }

  // Test setting scheduler parameters.
  if(setqueue(pid, Q3) < 0)
    failed++, printf(1, "FAIL: setqueue\n");
  else
    printf(1, "PASS: setqueue\n");

  if(setpriority(pid, 7) < 0)
    failed++, printf(1, "FAIL: setpriority\n");
  else
    printf(1, "PASS: setpriority\n");

  if(setweight(pid, 3) < 0)
    failed++, printf(1, "FAIL: setweight\n");
  else
    printf(1, "PASS: setweight\n");

  if(setgroup(pid, 5) < 0)
    failed++, printf(1, "FAIL: setgroup\n");
  else
    printf(1, "PASS: setgroup\n");

  if(settickets(pid, 50) < 0)
    failed++, printf(1, "FAIL: settickets\n");
  else
    printf(1, "PASS: settickets\n");

  // Verify updated values.
  if(getschedinfo(pid, &info) < 0){
    printf(1, "FAIL: getschedinfo after updates\n");
    failed++;
  } else {
    printf(1, "Updated: queue=%d priority=%d weight=%d group=%d tickets=%d\n",
           info.queue, info.priority, info.weight,
           info.group_id, info.tickets);

    if(info.queue != Q3 ||
       info.priority != 7 ||
       info.weight != 3 ||
       info.group_id != 5 ||
       info.tickets != 50){
      printf(1, "FAIL: returned values do not match\n");
      failed++;
    } else {
      printf(1, "PASS: all updated values verified\n");
    }
  }

  // Test invalid inputs.
  if(setqueue(pid, 4) != -1){
    printf(1, "FAIL: invalid queue accepted\n");
    failed++;
  } else {
    printf(1, "PASS: invalid queue rejected\n");
  }

  if(setpriority(pid, 10) != -1){
    printf(1, "FAIL: invalid priority accepted\n");
    failed++;
  } else {
    printf(1, "PASS: invalid priority rejected\n");
  }

  printf(1, "\n=== Result: %d failure(s) ===\n", failed);

  exit();
}
