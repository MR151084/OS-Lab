// change 2p


#include "types.h"
#include "stat.h"
#include "user.h"

int
main(void)
{
  int pids[3];
  int delays[3] = {30, 10, 20};
  int pid, result;
  int i;
  int failed = 0;

  printf(1, "Waitpid test started\n");

  // Test 1: Wait for specific children
  printf(1, "\nTest 1: Specific child\n");

  for(i = 0; i < 3; i++){
    pid = fork();

    if(pid < 0){
      printf(1, "fork failed\n");
      exit();
    }

    if(pid == 0){
      sleep(delays[i]);
      printf(1, "Child %d finished\n", getpid());
      exit();
    }

    pids[i] = pid;
  }

  for(i = 0; i < 3; i++){
    result = waitpid(pids[i]);

    printf(1, "waitpid(%d) = %d\n", pids[i], result);

    if(result != pids[i])
      failed = 1;
  }

  // Test 2: Already reaped child
  printf(1, "\nTest 2: Already reaped child\n");

  result = waitpid(pids[0]);
  printf(1, "Result: %d\n", result);

  if(result != -1)
    failed = 1;

  // Test 3: Invalid PIDs
  printf(1, "\nTest 3: Invalid PIDs\n");

  result = waitpid(0);
  printf(1, "waitpid(0) = %d\n", result);

  if(result != -1)
    failed = 1;

  result = waitpid(-2);
  printf(1, "waitpid(-2) = %d\n", result);

  if(result != -1)
    failed = 1;

  // Test 4: Non-child process
  printf(1, "\nTest 4: Non-child process\n");

  result = waitpid(getpid());
  printf(1, "waitpid(self) = %d\n", result);

  if(result != -1)
    failed = 1;

  // Test 5: Wait for any child
  printf(1, "\nTest 5: waitpid(-1)\n");

  pid = fork();

  if(pid < 0){
    printf(1, "fork failed\n");
    exit();
  }

  if(pid == 0)
    exit();

  result = waitpid(-1);
  printf(1, "waitpid(-1) = %d\n", result);

  if(result != pid)
    failed = 1;

  // Test 6: Original wait
  printf(1, "\nTest 6: Original wait()\n");

  pid = fork();

  if(pid < 0){
    printf(1, "fork failed\n");
    exit();
  }

  if(pid == 0)
    exit();

  result = wait();
  printf(1, "wait() = %d\n", result);

  if(result != pid)
    failed = 1;

  // Final result
  if(failed)
    printf(1, "\nwaitpid_test: FAIL\n");
  else
    printf(1, "\nwaitpid_test: PASS\n");

  exit();
}