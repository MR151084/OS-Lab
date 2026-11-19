#include "types.h"
#include "stat.h"
#include "user.h"
#include "fcntl.h"

#define PGSIZE 4096

int passed = 0;
int failed = 0;

void
check(int condition, char *message)
{
  if(condition){
    printf(1, "PASS: %s\n", message);
    passed++;
  } else {
    printf(1, "FAIL: %s\n", message);
    failed++;
  }
}


// Allocate page-aligned memory.
char*
alloc_pages(int count)
{
  char *old;
  uint padding;

  old = sbrk(0);

  if(old == (char*)-1)
    return (char*)-1;

  padding = (PGSIZE - ((uint)old % PGSIZE)) % PGSIZE;

  if(sbrk(padding + count * PGSIZE) == (char*)-1)
    return (char*)-1;

  return old + padding;
}


// Test 1: chdir through symlink.
void
test_chdir(void)
{
  int fd;
  int result;
  int ok = 0;

  unlink("bonus_dir_link");
  unlink("bonus_dir/inside_marker");
  unlink("bonus_dir");

  if(mkdir("bonus_dir") < 0){
    check(0, "chdir through symlink");
    return;
  }

  if(symlink("bonus_dir", "bonus_dir_link") < 0){
    check(0, "chdir through symlink");
    return;
  }

  result = chdir("bonus_dir_link");

  printf(1, "chdir(\"bonus_dir_link\") = %d\n", result);

  if(result < 0){
    check(0, "chdir through symlink");
    return;
  }

  fd = open("inside_marker", O_CREATE | O_RDWR);

  if(fd >= 0){
    write(fd, "ok", 2);
    close(fd);
  }

  if(chdir("..") < 0){
    check(0, "chdir through symlink");
    return;
  }

  fd = open("bonus_dir/inside_marker", O_RDONLY);

  if(fd >= 0){
    ok = 1;
    close(fd);
  }

  printf(1, "File found in target directory: %s\n",
         ok ? "yes" : "no");

  check(ok, "chdir through symlink");

  unlink("bonus_dir_link");
  unlink("bonus_dir/inside_marker");
  unlink("bonus_dir");
}


// Test 2: link through symlink.
void
test_link(void)
{
  int fd;
  struct stat original, hard;
  int ok = 1;
  char buf[8];

  unlink("bonus_original");
  unlink("bonus_symlink");
  unlink("bonus_hardlink");

  fd = open("bonus_original", O_CREATE | O_RDWR);

  if(fd < 0){
    check(0, "link through symlink");
    return;
  }

  if(write(fd, "hello", 5) != 5)
    ok = 0;

  close(fd);

  if(symlink("bonus_original", "bonus_symlink") < 0)
    ok = 0;

  if(ok && link("bonus_symlink", "bonus_hardlink") < 0)
    ok = 0;

  if(ok){
    fd = open("bonus_original", O_RDONLY);

    if(fd < 0){
      ok = 0;
    } else {
      if(fstat(fd, &original) < 0)
        ok = 0;
      close(fd);
    }
  }

  if(ok){
    fd = open("bonus_hardlink", O_RDONLY);

    if(fd < 0){
      ok = 0;
    } else {
      if(fstat(fd, &hard) < 0)
        ok = 0;
      close(fd);
    }
  }

  if(ok){
    printf(1, "Original inode: %d\n", original.ino);
    printf(1, "Hard link inode: %d\n", hard.ino);
    printf(1, "Same inode: %s\n",
           original.ino == hard.ino ? "yes" : "no");
  }

  if(ok && original.ino != hard.ino)
    ok = 0;

  if(ok && unlink("bonus_original") < 0)
    ok = 0;

  if(ok && unlink("bonus_symlink") < 0)
    ok = 0;

  if(ok){
    fd = open("bonus_hardlink", O_RDONLY);

    if(fd < 0){
      ok = 0;
    } else {
      memset(buf, 0, sizeof(buf));

      if(read(fd, buf, 5) != 5 ||
         strcmp(buf, "hello") != 0)
        ok = 0;

      if(ok)
        printf(1, "Content after removing original: %s\n", buf);

      close(fd);
    }
  }

  check(ok, "link through symlink");

  unlink("bonus_original");
  unlink("bonus_symlink");
  unlink("bonus_hardlink");
}


// Test 3: exec through symlink.
void
test_exec(void)
{
  int pid;
  int fd;
  int ok = 0;
  char buf[8];

  char *argv[] = {
    "bonus_exec_link",
    "exec-child",
    0
  };

  unlink("bonus_exec_link");
  unlink("bonus_exec_marker");

  if(symlink("bonus_test", "bonus_exec_link") < 0){
    check(0, "exec through symlink");
    return;
  }

  pid = fork();

  if(pid < 0){
    check(0, "exec through symlink");
    return;
  }

  if(pid == 0){
    exec("bonus_exec_link", argv);
    printf(1, "FAIL: exec syscall\n");
    exit();
  }

  wait();

  fd = open("bonus_exec_marker", O_RDONLY);

  if(fd >= 0){
    memset(buf, 0, sizeof(buf));

    if(read(fd, buf, 4) == 4){
      printf(1, "Child marker content: %s\n", buf);

      if(strcmp(buf, "EXEC") == 0)
        ok = 1;
    }

    close(fd);
  }

  printf(1, "exec(\"bonus_exec_link\"): %s\n",
         ok ? "success" : "failed");

  check(ok, "exec through symlink");

  unlink("bonus_exec_link");
  unlink("bonus_exec_marker");
}


// Test 4: read into a read-only buffer.
void
test_mprotect_read(void)
{
  char *buf;
  int fd, result;
  int ok = 1;
  int i;

  buf = alloc_pages(1);

  if(buf == (char*)-1){
    check(0, "mprotect read-only buffer");
    return;
  }

  fd = open("bonus_readfile", O_CREATE | O_RDWR);

  if(fd < 0){
    check(0, "mprotect read-only buffer");
    return;
  }

  if(write(fd, "ABCDEFGH", 8) != 8){
    close(fd);
    unlink("bonus_readfile");
    check(0, "mprotect read-only buffer");
    return;
  }

  close(fd);

  fd = open("bonus_readfile", O_RDONLY);

  if(fd < 0){
    check(0, "mprotect read-only buffer");
    return;
  }

  for(i = 0; i < 8; i++)
    buf[i] = 'X';

  if(mprotect(buf, PGSIZE, PROT_READ) < 0){
    close(fd);
    unlink("bonus_readfile");
    check(0, "mprotect read-only buffer");
    return;
  }

  result = read(fd, buf, 8);

  printf(1, "read(fd, read_only_buffer, 8) = %d\n", result);

  printf(1, "Buffer after failed read: ");
  for(i = 0; i < 8; i++)
    printf(1, "%c", buf[i]);
  printf(1, "\n");

  if(result != -1)
    ok = 0;

  for(i = 0; i < 8; i++){
    if(buf[i] != 'X')
      ok = 0;
  }

  printf(1, "Buffer unchanged: %s\n",
         ok ? "yes" : "no");

  if(mprotect(buf, PGSIZE,
              PROT_READ | PROT_WRITE) < 0)
    ok = 0;

  close(fd);
  unlink("bonus_readfile");

  check(ok, "mprotect read-only buffer returns -1");
}


// Test 5: No partial copy across two pages.
void
test_mprotect_atomic(void)
{
  char *pages, *buf;
  int fd, result;
  int ok = 1;
  int unchanged = 1;
  int i;

  pages = alloc_pages(2);

  if(pages == (char*)-1){
    check(0, "mprotect atomic buffer check");
    return;
  }

  buf = pages + PGSIZE - 4;

  fd = open("bonus_atomicfile", O_CREATE | O_RDWR);

  if(fd < 0){
    check(0, "mprotect atomic buffer check");
    return;
  }

  if(write(fd, "ABCDEFGH", 8) != 8){
    close(fd);
    unlink("bonus_atomicfile");
    check(0, "mprotect atomic buffer check");
    return;
  }

  close(fd);

  fd = open("bonus_atomicfile", O_RDONLY);

  if(fd < 0){
    check(0, "mprotect atomic buffer check");
    return;
  }

  for(i = 0; i < 8; i++)
    buf[i] = 'X';

  if(mprotect(pages + PGSIZE, PGSIZE,
              PROT_READ) < 0){
    close(fd);
    unlink("bonus_atomicfile");
    check(0, "mprotect atomic buffer check");
    return;
  }

  result = read(fd, buf, 8);

  printf(1, "read(fd, two_page_buffer, 8) = %d\n", result);

  printf(1, "Writable page bytes: ");
  for(i = 0; i < 4; i++)
    printf(1, "%c", buf[i]);
  printf(1, "\n");

  printf(1, "Read-only page bytes: ");
  for(i = 4; i < 8; i++)
    printf(1, "%c", buf[i]);
  printf(1, "\n");

  if(result != -1)
    ok = 0;

  for(i = 0; i < 8; i++){
    if(buf[i] != 'X')
      unchanged = 0;
  }

  if(!unchanged)
    ok = 0;

  printf(1, "Partial copy occurred: %s\n",
         unchanged ? "NO" : "YES");

  if(mprotect(pages + PGSIZE, PGSIZE,
              PROT_READ | PROT_WRITE) < 0)
    ok = 0;

  close(fd);
  unlink("bonus_atomicfile");

  check(ok, "mprotect atomic buffer check");
}


int
main(int argc, char *argv[])
{
  int fd;

  if(argc > 1 && strcmp(argv[1], "exec-child") == 0){
    fd = open("bonus_exec_marker", O_CREATE | O_RDWR);

    if(fd >= 0){
      write(fd, "EXEC", 4);
      close(fd);
    }

    exit();
  }

  if(chdir("/") < 0){
    printf(1, "FAIL: cannot enter root directory\n");
    exit();
  }

  printf(1, "\n=== SYMLINK BONUS TESTS ===\n\n");

  test_chdir();
  printf(1, "\n");

  test_link();
  printf(1, "\n");

  test_exec();

  printf(1, "\n=== MPROTECT BONUS TESTS ===\n\n");

  test_mprotect_read();
  printf(1, "\n");

  test_mprotect_atomic();

  printf(1, "\n===========================\n");
  printf(1, "Passed: %d\n", passed);
  printf(1, "Failed: %d\n", failed);

  if(failed == 0)
    printf(1, "ALL BONUS TESTS PASSED\n");
  else
    printf(1, "SOME BONUS TESTS FAILED\n");

  exit();
}