
#include "types.h"
#include "stat.h"
#include "user.h"
#include "fcntl.h"

int
main(void)
{
  char *p;
  int pid;

  p = sbrk(4096);
  if(p == (char*)-1){
    printf(1, "sbrk failed\n");
    exit();
  }

  p[0] = 'A';
  printf(1, "Initial value: %c\n", p[0]);

  if(mprotect(p, 4096, PROT_READ) < 0){
    printf(1, "mprotect read-only failed\n");
    exit();
  }

  printf(1, "Read-only value: %c\n", p[0]);

  pid = fork();
  if(pid < 0){
    printf(1, "fork failed\n");
    exit();
  }

  if(pid == 0){
    p[0] = 'B';
    printf(1, "ERROR: child write succeeded\n");
    exit();
  }

  wait();

  if(mprotect(p, 4096, PROT_READ | PROT_WRITE) < 0){
    printf(1, "mprotect read-write failed\n");
    exit();
  }

  p[0] = 'C';
  printf(1, "Restored value: %c\n", p[0]);

    // change 2
  printf(1, "\nInvalid argument tests:\n");

  printf(1, "Unaligned address: %d\n",
         mprotect(p + 1, 4096, PROT_READ));

  printf(1, "Zero length: %d\n",
         mprotect(p, 0, PROT_READ));

  printf(1, "Negative length: %d\n",
         mprotect(p, -1, PROT_READ));

  printf(1, "Invalid protection: %d\n",
         mprotect(p, 4096, 0));

  printf(1, "Out of range: %d\n",
         mprotect(p + 4096, 4096, PROT_READ));


    //change 2
    // Atomicity test
  char *q;

  printf(1, "\nAtomicity test:\n");

  q = sbrk(4096);
  if(q == (char*)-1){
    printf(1, "sbrk failed\n");
    exit();
  }

  q[0] = 'X';

  // The second page is not allocated.
  printf(1, "mprotect on two pages: %d\n",
         mprotect(q, 8192, PROT_READ));

  // The first page must still be writable.
  q[0] = 'Y';
  printf(1, "First page is still writable: %c\n", q[0]);

  exit();
}
