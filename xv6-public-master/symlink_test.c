#include "types.h"
#include "stat.h"
#include "user.h"
#include "fcntl.h"

static void
check(int condition, char *message)
{
  if(!condition){
    printf(1, "FAIL: %s\n", message);
    exit();
  }
}

static int
has_content(char *path, char *expected)
{
  char buf[128];
  int fd, n;

  fd = open(path, O_RDONLY);
  if(fd < 0)
    return 0;

  n = read(fd, buf, sizeof(buf) - 1);
  close(fd);

  if(n < 0 || n >= sizeof(buf))
    return 0;

  buf[n] = 0;
  return strcmp(buf, expected) == 0;
}

static int
open_fails(char *path, int flags)
{
  int fd = open(path, flags);
  if(fd < 0)
    return 1;
  close(fd);
  return 0;
}

int
main(void)
{
  int fd, n;
  char buf[128];
  struct stat st;
  char *names[] = {
    "c", "link", "a", "b",
    "dangling", "loopa", "loopb", "newfile"
  };

  int i;

  check(chdir("/") == 0, "go to root");
  mkdir("symreq");
  check(chdir("symreq") == 0, "enter test directory");
  for (i = 0; i < sizeof(names) / sizeof(names[0]); i++)
  {
        unlink(names[i]);
  }
  // Test 1: Read and write through symlink
  fd = open("c", O_CREATE | O_RDWR);
  check(fd >= 0, "create original file");
  check(write(fd, "initial", 7) == 7,"write original file");
  close(fd);

  check(symlink("c", "link") == 0, "create symbolic link");
  check(has_content("link", "initial"),"read through link");

  fd = open("link", O_WRONLY);
  check(fd >= 0, "open link for writing");
  check(write(fd, "updated", 7) == 7, "write through link");
  close(fd);
  check(has_content("c", "updated"), "read modified original file");
  printf(1, "write via link, read via file: ok\n");

  // Test 2: Chain a -> b -> c
  check(symlink("c", "b") == 0, "create b -> c");
  check(symlink("b", "a") == 0, "create a -> b");
  check(has_content("a", "updated"), "follow a -> b -> c");
  printf(1, "chain a -> b -> c: ok\n");

  // Test 3: Dangling symlink
  check(symlink("missing", "dangling") == 0, "create dangling link");
  check(open_fails("dangling", O_RDONLY), "dangling open must return -1");
  printf(1, "dangling link open: -1 (expected)\n");

  // Test 4: Cyclic symlink
  check(symlink("loopb", "loopa") == 0, "create loopa -> loopb");
  check(symlink("loopa", "loopb") == 0, "create loopb -> loopa");
  check(open_fails("loopa", O_RDONLY), "cyclic open must return -1");
  printf(1, "loop a -> b -> a open: -1 (expected)\n");

  // Test 5: O_NOFOLLOW
  fd = open("link", O_RDONLY | O_NOFOLLOW);
  check(fd >= 0, "open link with O_NOFOLLOW");
  check(fstat(fd, &st) == 0 && st.type == T_SYMLINK, "O_NOFOLLOW must return symlink inode");

  n = read(fd, buf, sizeof(buf) - 1);
  close(fd);
  check(n == 2, "read target pathname length");

  buf[n] = 0;
  check(strcmp(buf, "c") == 0, "read target pathname");
  printf(1, "O_NOFOLLOW read target: %s\n", buf);

  // Test 6: Unlink preserves target
  check(unlink("link") == 0, "unlink symbolic link");
  check(has_content("c", "updated"), "original file must remain");
  check(open_fails("link", O_RDONLY), "unlinked name must disappear");
  printf(1, "unlink link: target still exists\n");

  // Test 7: O_CREATE | O_NOFOLLOW
  check(open_fails("newfile", O_CREATE | O_NOFOLLOW), "O_CREATE | O_NOFOLLOW must return -1");
  check(open_fails("newfile", O_RDONLY), "invalid flags must not create a file");
  printf(1, "O_CREATE | O_NOFOLLOW: -1 (expected)\n");

  // Test 8: O_CREATE on existing symlinks
  check(open_fails("a", O_CREATE | O_RDWR), "O_CREATE on existing symlink must return -1");
  check(open_fails("dangling", O_CREATE | O_RDWR), "O_CREATE on dangling symlink must return -1");
  printf(1, "O_CREATE on existing symlink: -1 (expected)\n");
  printf(1, "O_CREATE on dangling symlink: -1 (expected)\n");

  // Cleanup
  for (i = 0; i < sizeof(names) / sizeof(names[0]); i++)
  {
        unlink(names[i]);
  }
  check(chdir("/") == 0, "leave test directory");
  check(unlink("symreq") == 0, "remove test directory");
  printf(1, "\nALL 8 REQUIRED SYMLINK TESTS PASSED\n");
  exit();
}