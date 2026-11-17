#include "types.h"
#include "stat.h"
#include "user.h"

int
main(void)
{
  int a, b, c;
  int pid, result;
  int p[2];
  char token = 'x';

  // Test 1: Three generations.

  printf(1, "\n[1] Three-generation test\n");

  a = fork();

  if(a < 0){
    printf(1, "fork failed\n");
  }
  else if(a == 0){

    b = fork();

    if(b < 0)
      exit();

    if(b == 0){

      c = fork();

      if(c < 0)
        exit();

      if(c == 0){
        get_ancestors(getpid());
        exit();
      }

      wait();
      exit();
    }

    wait();
    exit();
  }
  else{
    wait();
  }

  // Test 2: Init and invalid PID.

  printf(1, "\n[2] Init and invalid PID test\n");

  get_ancestors(1);

  result = get_ancestors(9999);

  printf(1, "get_ancestors(9999) = %d (expected -1)\n",
         result);

  // Test 3: Zombie process.

  printf(1, "\n[3] Zombie test\n");

  pid = fork();

  if(pid < 0){
    printf(1, "fork failed\n");
  }
  else if(pid == 0){
    exit();
  }
  else{
    sleep(10);

    printf(1, "zombie child: ");

    get_ancestors(pid);

    wait();
  }

  // Test 4: Orphan process.

  printf(1, "\n[4] Orphan test\n");

  if(pipe(p) < 0){
    printf(1, "pipe failed\n");
    exit();
  }

  pid = fork();

  if(pid < 0){
    printf(1, "fork failed\n");
    close(p[0]);
    close(p[1]);
  }
  else if(pid == 0){

    close(p[0]);

    b = fork();

    if(b < 0){
      close(p[1]);
      exit();
    }

    if(b == 0){

      sleep(10);

      printf(1, "orphan: ");

      get_ancestors(getpid());

      write(p[1], &token, 1);

      close(p[1]);

      exit();
    }

    close(p[1]);

    exit();
  }
  else{

    close(p[1]);

    wait();

    while(read(p[0], &token, 1) > 0)
      ;

    close(p[0]);
  }

  printf(1, "\nAll tests completed.\n");

  exit();
}