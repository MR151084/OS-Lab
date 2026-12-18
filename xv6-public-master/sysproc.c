#include "types.h"
#include "x86.h"
#include "defs.h"
#include "date.h"
#include "param.h"
#include "memlayout.h"
#include "mmu.h"
#include "proc.h"
#include "fcntl.h" // change 2
#include "sched.h" //m3

int
sys_fork(void)
{
  return fork();
}

int
sys_exit(void)
{
  exit();
  return 0;  // not reached
}

int
sys_wait(void)
{
  return wait();
}
// change 2p
int
sys_waitpid(void)
{
  int pid;

  if(argint(0, &pid) < 0)
    return -1;

  return waitpid(pid);
}

int
sys_kill(void)
{
  int pid;

  if(argint(0, &pid) < 0)
    return -1;
  return kill(pid);
}

int
sys_getpid(void)
{
  return myproc()->pid;
}

int
sys_sbrk(void)
{
  int addr;
  int n;

  if(argint(0, &n) < 0)
    return -1;
  addr = myproc()->sz;
  if(growproc(n) < 0)
    return -1;
  return addr;
}

int
sys_sleep(void)
{
  int n;
  uint ticks0;

  if(argint(0, &n) < 0)
    return -1;
  acquire(&tickslock);
  ticks0 = ticks;
  while(ticks - ticks0 < n){
    if(myproc()->killed){
      release(&tickslock);
      return -1;
    }
    sleep(&ticks, &tickslock);
  }
  release(&tickslock);
  return 0;
}

// return how many clock tick interrupts have occurred
// since start.
int
sys_uptime(void)
{
  uint xticks;

  acquire(&tickslock);
  xticks = ticks;
  release(&tickslock);
  return xticks;
}

//!!Change 2!!
int
sys_simple_arithmetic_syscall(void)
{
  struct proc *p = myproc();
  int a, b;

  a = p->tf->ebx;
  b = p->tf->ecx;

  int result = (a + b) * (a - b);

  cprintf("Calc: (%d+%d)*(%d-%d) = %d\n",
          a, b, a, b, result);

  return result;
}
// change 2
int
sys_mprotect(void)
{
  int addr, len, prot;

  if(argint(0, &addr) < 0)
    return -1;
  if(argint(1, &len) < 0)
    return -1;
  if(argint(2, &prot) < 0)
    return -1;

  return protectuvm(myproc()->pgdir, (uint)addr,
                    len, prot, myproc()->sz);
}

//!!Change 2!!
int
sys_get_ancestors(void)
{
  int pid;

  if(argint(0, &pid) < 0)
    return -1;

  return get_ancestors(pid);
}
//m3
// Scheduler system calls
int
sys_setqueue(void)
{
  int pid, queue;

  if(argint(0, &pid) < 0)
    return -1;
  if(argint(1, &queue) < 0)
    return -1;

  return proc_setqueue(pid, queue);
}

int
sys_setpriority(void)
{
  int pid, priority;

  if(argint(0, &pid) < 0)
    return -1;
  if(argint(1, &priority) < 0)
    return -1;

  return proc_setpriority(pid, priority);
}

int
sys_setgroup(void)
{
  int pid, group_id;

  if(argint(0, &pid) < 0)
    return -1;
  if(argint(1, &group_id) < 0)
    return -1;

  return proc_setgroup(pid, group_id);
}

int
sys_setweight(void)
{
  int pid, weight;

  if(argint(0, &pid) < 0)
    return -1;
  if(argint(1, &weight) < 0)
    return -1;

  return proc_setweight(pid, weight);
}

int
sys_settickets(void)
{
  int pid, tickets;

  if(argint(0, &pid) < 0)
    return -1;
  if(argint(1, &tickets) < 0)
    return -1;

  return proc_settickets(pid, tickets);
}

int
sys_getschedinfo(void)
{
  int pid;
  struct sched_info *info;

  if(argint(0, &pid) < 0)
    return -1;

  if(argptr(1, (void*)&info, sizeof(struct sched_info)) < 0)
    return -1;

  return proc_getschedinfo(pid, (uint)info);
}

// change 3p
int sys_getschedtrace(void)
{
  char *events;
  int max_events;
  int size;
  struct proc *p = myproc();
  if(argint(1, &max_events) < 0)
    return -1;

  if(max_events < 0)
    return -1;

  if(max_events == 0)
    return 0;

  if(max_events > SCHED_TRACE_CAPACITY)
    max_events = SCHED_TRACE_CAPACITY;

  size = max_events * sizeof(struct sched_event);
  if(argptr(0, &events, size) < 0)
    return -1;

  if(events == 0)
    return -1;

  if(userbuf_writable(p->pgdir, (uint)events, size, p->sz) < 0)
    return -1;

  return schedlog_read(p->pgdir, (uint)events, max_events);
}