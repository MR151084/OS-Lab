#include "types.h"
#include "stat.h"
#include "user.h"

int
main(void)
{
  int result;

  result = simple_arithmetic_syscall(5, 3);
  printf(1, "Result for (5, 3): %d\n", result);

  result = simple_arithmetic_syscall(0, 4);
  printf(1, "Result for (0, 4): %d\n", result);

  result = simple_arithmetic_syscall(-2, 5);
  printf(1, "Result for (-2, 5): %d\n", result);

  exit();
}