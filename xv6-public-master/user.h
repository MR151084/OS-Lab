#include "sched.h"
struct stat;
struct rtcdate;

// system calls
int fork(void);
int exit(void) __attribute__((noreturn));
int wait(void);
int waitpid(int pid); // change 2p
int pipe(int*);
int write(int, const void*, int);
int read(int, void*, int);
int close(int);
int kill(int);
int exec(char*, char**);
int open(const char*, int);
int mknod(const char*, short, short);
int unlink(const char*);
int fstat(int fd, struct stat*);
int link(const char*, const char*);
int mkdir(const char*);
int chdir(const char*);
int dup(int);
int getpid(void);
char* sbrk(int);
int sleep(int);
int uptime(void);
int simple_arithmetic_syscall(int a, int b); //!!Change 2!!
int mprotect(void *addr, int len, int prot); // change 2
int get_ancestors(int pid); //!!Change 2!!
int symlink(const char*, const char*); // change 2p
// m3
// Scheduler system calls
int setqueue(int pid, int queue);
int setpriority(int pid, int priority);
int setweight(int pid, int weight);
int setgroup(int pid, int group_id);
int settickets(int pid, int tickets);
int getschedinfo(int pid, struct sched_info *info);
int getschedtrace(struct sched_event *events, int max_events);// change 3p

// ulib.c
int stat(const char*, struct stat*);
char* strcpy(char*, const char*);
void *memmove(void*, const void*, int);
char* strchr(const char*, char c);
int strcmp(const char*, const char*);
void printf(int, const char*, ...);
char* gets(char*, int max);
uint strlen(const char*);
void* memset(void*, int, uint);
void* malloc(uint);
void free(void*);
int atoi(const char*);
