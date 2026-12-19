#include "types.h"
#include "defs.h"
#include "param.h"
#include "memlayout.h"
#include "mmu.h"
#include "x86.h"
#include "proc.h"
#include "spinlock.h"
#include "sched.h" // m3

struct {
  struct spinlock lock;
  struct proc proc[NPROC];
} ptable;

static struct proc *initproc;

int nextpid = 1;

//!!Change 3!!
static uint next_ready_order = 0;
static int next_q2_group = 0;// change 3p
// change 3p: state of the Q3 pseudorandom generator
static uint lottery_state = 123456789U;
//static uint lottery_state = 987654321U;
//static uint lottery_state = 246813579U;

extern void forkret(void);
extern void trapret(void);

static void wakeup1(void *chan);

void
pinit(void)
{
  initlock(&ptable.lock, "ptable");
  // change 3p
  schedlog_init();
}

//!!Change 3!!
// Add a process to the ready queue with a new scheduling order.
// Caller must hold ptable.lock.
// Assign a new position in the scheduling order.
// Caller must hold ptable.lock.
static void
refresh_ready_order(struct proc *p)
{
  p->sched.ready_order = ++next_ready_order;
}

// Add a process to the ready queue.
// Caller must hold ptable.lock.
static void
enqueue_runnable(struct proc *p)
{
  refresh_ready_order(p);
  p->state = RUNNABLE;
}

//!!Change 3!!
// End temporary priority boost and restore normal queue.
// Caller must hold ptable.lock.
static void
finish_boost(struct proc *p)
{
  if(!p->boost_active)
    return;

  int old_queue = p->queue;//change 3p

  // Restore the queue saved before boost activation.
  p->queue = p->boost_return_queue;

  schedlog_record(ticks, p->pid, SCHED_EVENT_BOOST_END,old_queue, p->queue);//change 3p
  
  p->boost_active = 0;
  p->boost_return_queue = p->queue;
  p->boost_order = 0;

  // Start a new waiting period after boost.
  p->queue_wait_ticks = 0;
  p->continuous_wait_ticks = 0;
}

// Must be called with interrupts disabled
int
cpuid() {
  return mycpu()-cpus;
}

// Must be called with interrupts disabled to avoid the caller being
// rescheduled between reading lapicid and running through the loop.
struct cpu*
mycpu(void)
{
  int apicid, i;
  
  if(readeflags()&FL_IF)
    panic("mycpu called with interrupts enabled\n");
  
  apicid = lapicid();
  // APIC IDs are not guaranteed to be contiguous. Maybe we should have
  // a reverse map, or reserve a register to store &cpus[i].
  for (i = 0; i < ncpu; ++i) {
    if (cpus[i].apicid == apicid)
      return &cpus[i];
  }
  panic("unknown apicid\n");
}

// Disable interrupts so that we are not rescheduled
// while reading proc from the cpu structure
struct proc*
myproc(void) {
  struct cpu *c;
  struct proc *p;
  pushcli();
  c = mycpu();
  p = c->proc;
  popcli();
  return p;
}

//PAGEBREAK: 32
// Look in the process table for an UNUSED proc.
// If found, change state to EMBRYO and initialize
// state required to run in the kernel.
// Otherwise return 0.
static struct proc*
allocproc(void)
{
  struct proc *p;
  char *sp;

  acquire(&ptable.lock);

  for(p = ptable.proc; p < &ptable.proc[NPROC]; p++)
    if(p->state == UNUSED)
      goto found;

  release(&ptable.lock);
  return 0;

found:
  p->state = EMBRYO;
  p->pid = nextpid++;
  // m3
  // Initialize scheduler fields
  p->queue = Q2;
  p->priority = 5;
  p->weight = 1;
  p->group_id = 0;
  p->tickets = 10;
  p->queue_wait_ticks = 0;
  p->continuous_wait_ticks = 0;

  //!!Change 3!!
  // Initialize shared scheduler runtime state.
  p->sched.ready_order = 0;
  p->sched.cpu_time = 0;
  p->sched.quantum_ticks = 0;
  p->sched.slice_ticks = 0;

  p->boost_active = 0;
  p->boost_return_queue = Q2;
  p->boost_order = 0;
  p->sched.dispatch_queue = Q2;


  release(&ptable.lock);

  // Allocate kernel stack.
  if((p->kstack = kalloc()) == 0){
    p->state = UNUSED;
    return 0;
  }
  sp = p->kstack + KSTACKSIZE;

  // Leave room for trap frame.
  sp -= sizeof *p->tf;
  p->tf = (struct trapframe*)sp;

  // Set up new context to start executing at forkret,
  // which returns to trapret.
  sp -= 4;
  *(uint*)sp = (uint)trapret;

  sp -= sizeof *p->context;
  p->context = (struct context*)sp;
  memset(p->context, 0, sizeof *p->context);
  p->context->eip = (uint)forkret;

  return p;
}

//PAGEBREAK: 32
// Set up first user process.
void
userinit(void)
{
  struct proc *p;
  extern char _binary_initcode_start[], _binary_initcode_size[];

  p = allocproc();
  p->queue = Q0;
  p->priority = 0;
  
  initproc = p;
  if((p->pgdir = setupkvm()) == 0)
    panic("userinit: out of memory?");
  inituvm(p->pgdir, _binary_initcode_start, (int)_binary_initcode_size);
  p->sz = PGSIZE;
  memset(p->tf, 0, sizeof(*p->tf));
  p->tf->cs = (SEG_UCODE << 3) | DPL_USER;
  p->tf->ds = (SEG_UDATA << 3) | DPL_USER;
  p->tf->es = p->tf->ds;
  p->tf->ss = p->tf->ds;
  p->tf->eflags = FL_IF;
  p->tf->esp = PGSIZE;
  p->tf->eip = 0;  // beginning of initcode.S

  safestrcpy(p->name, "initcode", sizeof(p->name));
  p->cwd = namei("/");

  // this assignment to p->state lets other cores
  // run this process. the acquire forces the above
  // writes to be visible, and the lock is also needed
  // because the assignment might not be atomic.
  acquire(&ptable.lock);

  //!!Change 3!!
  enqueue_runnable(p);

  release(&ptable.lock);
}

// Grow current process's memory by n bytes.
// Return 0 on success, -1 on failure.
int
growproc(int n)
{
  uint sz;
  struct proc *curproc = myproc();

  sz = curproc->sz;
  if(n > 0){
    if((sz = allocuvm(curproc->pgdir, sz, sz + n)) == 0)
      return -1;
  } else if(n < 0){
    if((sz = deallocuvm(curproc->pgdir, sz, sz + n)) == 0)
      return -1;
  }
  curproc->sz = sz;
  switchuvm(curproc);
  return 0;
}

// Create a new process copying p as the parent.
// Sets up stack to return as if from system call.
// Caller must set state of returned proc to RUNNABLE.
int
fork(void)
{
  int i, pid;
  struct proc *np;
  struct proc *curproc = myproc();

  // Allocate process.
  if((np = allocproc()) == 0){
    return -1;
  }

  // Copy process state from proc.
  if((np->pgdir = copyuvm(curproc->pgdir, curproc->sz)) == 0){
    kfree(np->kstack);
    np->kstack = 0;
    np->state = UNUSED;
    return -1;
  }
  np->sz = curproc->sz;
  np->parent = curproc;
  *np->tf = *curproc->tf;

  // Clear %eax so that fork returns 0 in the child.
  np->tf->eax = 0;
  //m3
  // Inherit scheduler configuration from parent
  //!!Change 3!!
  np->queue = curproc->boost_active
              ? curproc->boost_return_queue
              : curproc->queue;
  np->priority = curproc->priority;
  np->weight = curproc->weight;
  np->group_id = curproc->group_id;
  np->tickets = curproc->tickets;

  for(i = 0; i < NOFILE; i++)
    if(curproc->ofile[i])
      np->ofile[i] = filedup(curproc->ofile[i]);
  np->cwd = idup(curproc->cwd);

  safestrcpy(np->name, curproc->name, sizeof(curproc->name));

  pid = np->pid;

  acquire(&ptable.lock);

  //!!Change 3!!
  enqueue_runnable(np);

  release(&ptable.lock);

  return pid;
}

// Exit the current process.  Does not return.
// An exited process remains in the zombie state
// until its parent calls wait() to find out it exited.
void
exit(void)
{
  struct proc *curproc = myproc();
  struct proc *p;
  int fd;

  if(curproc == initproc)
    panic("init exiting");

  // Close all open files.
  for(fd = 0; fd < NOFILE; fd++){
    if(curproc->ofile[fd]){
      fileclose(curproc->ofile[fd]);
      curproc->ofile[fd] = 0;
    }
  }

  begin_op();
  iput(curproc->cwd);
  end_op();
  curproc->cwd = 0;

  acquire(&ptable.lock);

  // Parent might be sleeping in wait().
  wakeup1(curproc->parent);

  // Pass abandoned children to init.
  for(p = ptable.proc; p < &ptable.proc[NPROC]; p++){
    if(p->parent == curproc){
      p->parent = initproc;
      if(p->state == ZOMBIE)
        wakeup1(initproc);
    }
  }



  // m3
  // Clear temporary scheduler state
  finish_boost(curproc);

  curproc->queue_wait_ticks = 0;
  curproc->continuous_wait_ticks = 0;

  curproc->state = ZOMBIE;

  sched();
  panic("zombie exit");
}

// Wait for a child process to exit and return its pid.
// Return -1 if this process has no children.
//change 2p
int
waitpid(int pid)
{
  struct proc *p;
  //change 2p
  int havekids, childpid;
  struct proc *curproc = myproc();
  //change 2p
  if(pid == 0 || pid < -1)
  {
    return -1;
  }
  acquire(&ptable.lock);

  for(;;){
    // Scan through table looking for exited children.
    havekids = 0;
    for(p = ptable.proc; p < &ptable.proc[NPROC]; p++){
      //change 2p
      if(p->parent != curproc || (pid != -1 && p->pid != pid))
        continue;

      havekids = 1;
      if(p->state == ZOMBIE){
        // Found one.
        //change 2p
        childpid = p->pid;
        kfree(p->kstack);
        p->kstack = 0;
        freevm(p->pgdir);
        p->pid = 0;
        p->parent = 0;
        p->name[0] = 0;
        p->killed = 0;
        p->state = UNUSED;
        release(&ptable.lock);
        // change 2p
        return childpid;
      }
    }

    // No point waiting if we don't have any children.
    if(!havekids || curproc->killed){
      release(&ptable.lock);
      return -1;
    }

    // Wait for children to exit.  (See wakeup1 call in proc_exit.)
    sleep(curproc, &ptable.lock);  //DOC: wait-sleep
  }
}
// change 2p
int
wait(void)
{
  return waitpid(-1);
}


//!!Change 3!!
// Calculate the time quantum for a process.
static uint
process_quantum_ticks(struct proc *p)
{
  if(p->boost_active)
    return BOOST_QUANTUM_TICKS;

  switch(p->queue){
  case Q0:
    return Q0_QUANTUM_TICKS;

  case Q1:
    return Q1_BASE_QUANTUM_TICKS * p->weight;

  case Q2:
    return Q2_QUANTUM_TICKS;

  case Q3:
    return Q3_QUANTUM_TICKS;

  default:
    panic("scheduler: invalid queue");
    return Q0_QUANTUM_TICKS;
  }
}


//!!Change 3!!
// Select the oldest runnable boosted process.
// Ties are broken by ascending PID.
// Caller must hold ptable.lock.
static struct proc*
pick_next_boost(void)
{
  struct proc *p;
  struct proc *best = 0;

  for(p = ptable.proc; p < &ptable.proc[NPROC]; p++){

    if(p->state != RUNNABLE || !p->boost_active)
      continue;

    if(best == 0 ||
       p->boost_order < best->boost_order ||
       (p->boost_order == best->boost_order &&
        p->pid < best->pid)){
      best = p;
    }
  }

  return best;
}

// change 3p
// Select a runnable Q2 process using group round robin.
// Caller must hold ptable.lock.
static struct proc*
pick_next_q2(void)
{
  struct proc *p;
  struct proc *best;
  int offset;
  int group;
  // Visit groups in round-robin order.
  for(offset = 0; offset < 8; offset++){
    group = (next_q2_group + offset) % 8;
    best = 0;
    // Find the oldest runnable process in this group.
    for(p = ptable.proc; p < &ptable.proc[NPROC]; p++){

      if(p->state != RUNNABLE ||
         p->queue != Q2 ||
         p->boost_active ||
         p->group_id != group)
        continue;

      if(best == 0 ||
         p->sched.ready_order < best->sched.ready_order){
        best = p;
      }
    }
    // Select the group and move to the next group.
    if(best != 0){
      next_q2_group = (group + 1) % 8;
      return best;
    }
  }
  return 0;
}

// change 3p
// Generate a pseudorandom number using xorshift32.
// Caller must hold ptable.lock.
static uint
lottery_random(void)
{
  lottery_state ^= lottery_state << 13;
  lottery_state ^= lottery_state >> 17;
  lottery_state ^= lottery_state << 5;

  return lottery_state;
}


// change 3p
// Select one runnable process from Q3 using Lottery Scheduling.
// Caller must hold ptable.lock.
static struct proc*
pick_next_q3(void)
{
  struct proc *p;
  uint total = 0;
  uint winning_ticket;

  // First pass: count the tickets of eligible processes.
  for(p = ptable.proc; p < &ptable.proc[NPROC]; p++){

    if(p->state == RUNNABLE &&
       p->queue == Q3 &&
       !p->boost_active){

      total += p->tickets;
    }
  }

  // No runnable Q3 process exists.
  if(total == 0)
    return 0;

  // Pick one ticket in the range [0, total - 1].
  winning_ticket = lottery_random() % total;

  // Second pass: find the owner of the winning ticket.
  for(p = ptable.proc; p < &ptable.proc[NPROC]; p++){

    if(p->state != RUNNABLE ||
       p->queue != Q3 ||
       p->boost_active)
      continue;

    if(winning_ticket < (uint)p->tickets)
      return p;

    winning_ticket -= p->tickets;
  }

  // The process table remains locked during both passes,
  // so a valid winning ticket should always have an owner.
  return 0;
}

//!!Change 3!!
// Select a RUNNABLE process from the specified queue.
// Caller must hold ptable.lock.
static struct proc*
pick_next_in_queue(int queue)
{
  struct proc *p;
  struct proc *best = 0;

  // change 3p
  if (queue == Q2)
    return pick_next_q2();

  // change 3p
  if (queue == Q3)
    return pick_next_q3();

  for(p = ptable.proc; p < &ptable.proc[NPROC]; p++){

    if(p->state != RUNNABLE ||
      p->queue != queue ||
      p->boost_active)
      continue;

    if(best == 0){
      best = p;
      continue;
    }

    // Q0: Priority Scheduling.
    if(queue == Q0){

      if(p->priority < best->priority ||
         (p->priority == best->priority &&
          p->sched.ready_order < best->sched.ready_order)){
        best = p;
      }
    }

    // Other queues: temporary FIFO fallback.
    // Q1 uses FIFO order with a weight-based time quantum.
    else{
      if(p->sched.ready_order < best->sched.ready_order)
        best = p;
    }
  }

  return best;
}

// Select a process from the highest-priority non-empty queue.
// Caller must hold ptable.lock.
// Select the next process according to scheduler priority.
// Caller must hold ptable.lock.
//!!Change 3!!
static struct proc*
pick_next_runnable(void)
{
  struct proc *p;
  int queue;

  // Boosted processes have priority over normal Q0 processes.
  p = pick_next_boost();

  if(p != 0)
    return p;

  // Normal queue selection: Q0 -> Q1 -> Q2 -> Q3.
  for(queue = Q0; queue < NQUEUE; queue++){

    p = pick_next_in_queue(queue);

    if(p != 0)
      return p;
  }

  return 0;
}

//!!Change 3!!
// Check whether the running process must yield
// because a higher-priority queue has a runnable process.
// Caller must not hold ptable.lock.
int
scheduler_preempt_needed(struct proc *current)
{
  struct proc *p;
  int preempt = 0;

  if(current == 0)
    return 0;

  acquire(&ptable.lock);

  // A manual queue change must take effect at the
  // next safe scheduling point.
  if(current->sched.dispatch_queue != current->queue){
    preempt = 1;
  }
  else{
    // Only RUNNABLE processes make a queue active.
    for(p = ptable.proc; p < &ptable.proc[NPROC]; p++){

      if(p->state != RUNNABLE)
        continue;

      // Lower queue number means higher queue priority.
      // A waiting boosted process preempts every normal process,
      // including normal Q0 processes.
      if(p->boost_active && !current->boost_active){
        preempt = 1;
        break;
      }

      // Normal queue priority comparison.
      if(!current->boost_active &&
        !p->boost_active &&
        p->queue < current->queue){
        preempt = 1;
        break;
      }
    }
  }

  release(&ptable.lock);

  return preempt;
}


// Yield the CPU due to strict-priority preemption.
// Caller must not hold ptable.lock.
void
scheduler_preempt_yield(void)
{
  struct proc *p = myproc();

  if(p == 0)
    panic("scheduler_preempt_yield");

  acquire(&ptable.lock);

  // A manually changed queue requires a new position.
  // Q1 loses its current turn when preempted by a higher queue.
  if(p->sched.dispatch_queue != p->queue || p->queue == Q1){
    enqueue_runnable(p);
  }
  else{
    // Q2 and Q3 preserve their previous scheduling position.
    p->state = RUNNABLE;
  }

  sched();

  release(&ptable.lock);
}


//PAGEBREAK: 42
// Per-CPU process scheduler.
// Each CPU calls scheduler() after setting itself up.
// Scheduler never returns.  It loops, doing:
//  - choose a process to run
//  - swtch to start running that process
//  - eventually that process transfers control
//      via swtch back to the scheduler.
//!!Change 3!!
void
scheduler(void)
{
  struct proc *p;
  struct cpu *c = mycpu();

  c->proc = 0;

  for(;;){

    // Enable interrupts on this processor.
    sti();

    acquire(&ptable.lock);

    // Select the next process according to queue policies.
    p = pick_next_runnable();

    if(p != 0){

      c->proc = p;

      switchuvm(p);

      // Initialize a fresh scheduling turn.
      p->sched.dispatch_queue = p->queue;
      p->sched.quantum_ticks = process_quantum_ticks(p);
      p->sched.slice_ticks = 0;

      // Reset waiting statistics when dispatching.
      p->queue_wait_ticks = 0;
      p->continuous_wait_ticks = 0;

      p->state = RUNNING;
      
      schedlog_record(ticks, p->pid, SCHED_EVENT_DISPATCH, p->queue, p->queue);      // change 3p

      swtch(&(c->scheduler), p->context);

      switchkvm();

      // The process has stopped running.
      c->proc = 0;
    }

    release(&ptable.lock);
  }
}

// Enter scheduler.  Must hold only ptable.lock
// and have changed proc->state. Saves and restores
// intena because intena is a property of this
// kernel thread, not this CPU. It should
// be proc->intena and proc->ncli, but that would
// break in the few places where a lock is held but
// there's no process.
void
sched(void)
{
  int intena;
  struct proc *p = myproc();

  if(!holding(&ptable.lock))
    panic("sched ptable.lock");
  if(mycpu()->ncli != 1)
    panic("sched locks");
  if(p->state == RUNNING)
    panic("sched running");
  if(readeflags()&FL_IF)
    panic("sched interruptible");
  intena = mycpu()->intena;
  swtch(&p->context, mycpu()->scheduler);
  mycpu()->intena = intena;
}

// Give up the CPU for one scheduling round.
void
yield(void)
{
  struct proc *p = myproc();

  acquire(&ptable.lock);

  // A boosted process loses its boost after releasing the CPU.
  finish_boost(p);

  enqueue_runnable(p);

  sched();

  release(&ptable.lock);
}

// A fork child's very first scheduling by scheduler()
// will swtch here.  "Return" to user space.
void
forkret(void)
{
  static int first = 1;
  // Still holding ptable.lock from scheduler.
  release(&ptable.lock);

  if (first) {
    // Some initialization functions must be run in the context
    // of a regular process (e.g., they call sleep), and thus cannot
    // be run from main().
    first = 0;
    iinit(ROOTDEV);
    initlog(ROOTDEV);
  }

  // Return to "caller", actually trapret (see allocproc).
}
//m3
// Update scheduler waiting statistics on each timer tick.
//!!Change 3!!
// Update scheduler statistics on every timer tick.
// Returns 1 when the running process has exhausted its quantum.
// Update CPU time, waiting statistics, Aging and Boost.
// Returns 1 when the running process has exhausted its quantum.
int
scheduler_tick(void)
{
  struct proc *p;
  int quantum_expired = 0;

  acquire(&ptable.lock);

  for(p = ptable.proc; p < &ptable.proc[NPROC]; p++){

    // Account CPU time for the running process.
    if(p->state == RUNNING){

      p->sched.cpu_time++;
      p->sched.slice_ticks++;

      if(p->sched.quantum_ticks > 0 &&
         p->sched.slice_ticks >= p->sched.quantum_ticks){
        quantum_expired = 1;
      }

      continue;
    }

    if(p->state != RUNNABLE)
      continue;

    #if VICEOS_BOOST_ENABLED
        // A boosted process is excluded from Aging
        // and does not accumulate waiting time during Boost.
        if(p->boost_active)
          continue;
    #endif

        // Count both waiting times for every RUNNABLE tick.
        p->continuous_wait_ticks++;
        p->queue_wait_ticks++;

    #if VICEOS_BOOST_ENABLED
        // Boost takes precedence over Aging.
        if(p->continuous_wait_ticks >= BOOST_THRESHOLD){
          
          int old_queue = p->queue;// change 3p

          p->boost_active = 1;
          p->boost_return_queue = p->queue;

          // Temporarily move the process to Q0.
          p->queue = Q0;

          schedlog_record(ticks, p->pid, SCHED_EVENT_BOOST_START, old_queue, p->queue);// change 3p

          // PID breaks ties between processes boosted
          // during the same tick.
          p->boost_order = ticks;

          p->queue_wait_ticks = 0;

          continue;
        }
    #endif

    #if VICEOS_AGING_ENABLED
        // Promote the process by one queue level.
        if (p->queue > Q0 && p->queue_wait_ticks >= AGING_THRESHOLD)
        {
          int old_queue = p->queue; // change 3p

          p->queue--;
          p->queue_wait_ticks = 0;

          schedlog_record(ticks, p->pid, SCHED_EVENT_AGING, old_queue, p->queue);// change 3p

          // Join the end of the destination queue.
          refresh_ready_order(p);
        }
#endif
  }

  release(&ptable.lock);

  return quantum_expired;
}

// Atomically release lock and sleep on chan.
// Reacquires lock when awakened.
void
sleep(void *chan, struct spinlock *lk)
{
  struct proc *p = myproc();
  
  if(p == 0)
    panic("sleep");

  if(lk == 0)
    panic("sleep without lk");

  // Must acquire ptable.lock in order to
  // change p->state and then call sched.
  // Once we hold ptable.lock, we can be
  // guaranteed that we won't miss any wakeup
  // (wakeup runs with ptable.lock locked),
  // so it's okay to release lk.
  if(lk != &ptable.lock){  //DOC: sleeplock0
    acquire(&ptable.lock);  //DOC: sleeplock1
    release(lk);
  }
  
  //m3
    // End temporary boost when the process sleeps.
  finish_boost(p);
  //m3

  // Go to sleep.
  p->chan = chan;
  p->state = SLEEPING;
  //m3
  // Reset waiting counters when process sleeps
  p->queue_wait_ticks = 0;
  p->continuous_wait_ticks = 0;

  sched();

  // Tidy up.
  p->chan = 0;

  // Reacquire original lock.
  if(lk != &ptable.lock){  //DOC: sleeplock2
    release(&ptable.lock);
    acquire(lk);
  }
}

//PAGEBREAK!
// Wake up all processes sleeping on chan.
// The ptable lock must be held.
static void
wakeup1(void *chan)
{
  struct proc *p;

  //!!Change 3!!
  for(p = ptable.proc; p < &ptable.proc[NPROC]; p++)
    if(p->state == SLEEPING && p->chan == chan)
      enqueue_runnable(p);
}

// Wake up all processes sleeping on chan.
void
wakeup(void *chan)
{
  acquire(&ptable.lock);
  wakeup1(chan);
  release(&ptable.lock);
}

// Kill the process with the given pid.
// Process won't exit until it returns
// to user space (see trap in trap.c).
int
kill(int pid)
{
  struct proc *p;

  acquire(&ptable.lock);
  for(p = ptable.proc; p < &ptable.proc[NPROC]; p++){
    if(p->pid == pid){
      p->killed = 1;
      // Wake process from sleep if necessary.
      if(p->state == SLEEPING)
        //!!Change 3!!
        enqueue_runnable(p);
      release(&ptable.lock);
      return 0;
    }
  }
  release(&ptable.lock);
  return -1;
}


//!!Change 2!!
// Print the ancestry chain of a process.
// Return 0 on success, -1 if the process or its ancestry is invalid.
int
get_ancestors(int pid)
{
  struct proc *p, *parent;
  int ancestors[NPROC];
  int count, i, found;

  count = 0;
  found = 0;

  acquire(&ptable.lock);

  // Find the process with the given pid.
  for(p = ptable.proc; p < &ptable.proc[NPROC]; p++){
    if(p->pid == pid &&
       p->state != UNUSED &&
       p->state != EMBRYO)
      break;
  }

  if(p == &ptable.proc[NPROC])
    goto unlock;

  // Special case: init has no ancestors.
  if(p->pid == 1){
    ancestors[count++] = 1;
    found = 1;
    goto unlock;
  }

  // Traverse the parent chain.
  while(count < NPROC){

    // Detect cycles.
    for(i = 0; i < count; i++){
      if(ancestors[i] == p->pid)
        goto unlock;
    }

    // Save current process pid.
    ancestors[count++] = p->pid;

    // Stop when init is reached.
    if(p->pid == 1){
      found = 1;
      break;
    }

    // Find the parent in the process table.
    for(parent = ptable.proc;
        parent < &ptable.proc[NPROC];
        parent++){
      if(parent == p->parent)
        break;
    }

    // Validate the parent.
    if(parent == &ptable.proc[NPROC] ||
       parent->state == UNUSED ||
       parent->state == EMBRYO)
      goto unlock;

    p = parent;
  }

unlock:
  release(&ptable.lock);

  if(!found)
    return -1;

  // Print the special case of init.
  if(count == 1 && ancestors[0] == 1){
    cprintf("PID 1 (init) has no ancestors\n");
    return 0;
  }

  // Print the ancestry chain.
  for(i = 0; i < count; i++){

    if(i > 0)
      cprintf(" -> ");

    if(ancestors[i] == 1)
      cprintf("Init %d", ancestors[i]);
    else if(i == 0)
      cprintf("PID %d", ancestors[i]);
    else if(i == 1)
      cprintf("Parent %d", ancestors[i]);
    else if(i == 2)
      cprintf("Grandparent %d", ancestors[i]);
    else
      cprintf("Ancestor %d", ancestors[i]);
  }

  cprintf("\n");

  return 0;
}
//m3
int
proc_setqueue(int pid, int queue)
{
  struct proc *p;

  if(queue < Q0 || queue > Q3)
    return -1;

  acquire(&ptable.lock);

  for(p = ptable.proc; p < &ptable.proc[NPROC]; p++){
    if(p->pid == pid &&
       p->state != UNUSED &&
       p->state != EMBRYO)
      break;
  }

  if(p == &ptable.proc[NPROC]){
    release(&ptable.lock);
    return -1;
  }

  if(p->boost_active){
    release(&ptable.lock);
    return -1;
  }

  //!!Change 3!!
  if(p->queue != queue){
    p->queue = queue;
    p->queue_wait_ticks = 0;

    // A runnable process entering another queue
    // must join the end of that queue's scheduling order.
    if(p->state == RUNNABLE)
      refresh_ready_order(p);
  }

  release(&ptable.lock);
  return 0;
}

//!!Change 3!!
int
proc_setpriority(int pid, int priority)
{
  struct proc *p;

  if(priority < 0 || priority > 9)
    return -1;

  acquire(&ptable.lock);

  for(p = ptable.proc; p < &ptable.proc[NPROC]; p++){
    if(p->pid == pid &&
       p->state != UNUSED &&
       p->state != EMBRYO)
      break;
  }

  if(p == &ptable.proc[NPROC]){
    release(&ptable.lock);
    return -1;
  }

  if(p->priority != priority){
    p->priority = priority;

    // A runnable process changing priority in Q0
    // joins the end of its new priority group.
    if(p->queue == Q0 && p->state == RUNNABLE)
      refresh_ready_order(p);
  }

  release(&ptable.lock);
  return 0;
}

int
proc_setgroup(int pid, int group_id)
{
  struct proc *p;

  if(group_id < 0 || group_id > 7)
    return -1;

  acquire(&ptable.lock);

  for(p = ptable.proc; p < &ptable.proc[NPROC]; p++){
    if(p->pid == pid &&
       p->state != UNUSED &&
       p->state != EMBRYO)
      break;
  }

  if(p == &ptable.proc[NPROC]){
    release(&ptable.lock);
    return -1;
  }

  // change 3p
  if (p->group_id != group_id)
  {
    p->group_id = group_id;
    if (p->state == RUNNABLE && p->queue == Q2)
      refresh_ready_order(p);
  }

  release(&ptable.lock);
  return 0;
}

int
proc_setweight(int pid, int weight)
{
  struct proc *p;

  if(weight < 1 || weight > 4){
    return -1;
  }

  acquire(&ptable.lock);

  for(p = ptable.proc; p < &ptable.proc[NPROC]; p++){
    if(p->pid == pid &&
       p->state != UNUSED &&
       p->state != EMBRYO)
      break;
  }

  if(p == &ptable.proc[NPROC]){
    release(&ptable.lock);
    return -1;
  }

  p->weight = weight;

  release(&ptable.lock);
  return 0;
}

int
proc_settickets(int pid, int tickets)
{
  struct proc *p;

  if(tickets < 1 || tickets > 100)
    return -1;

  acquire(&ptable.lock);

  for(p = ptable.proc; p < &ptable.proc[NPROC]; p++){
    if(p->pid == pid &&
       p->state != UNUSED &&
       p->state != EMBRYO)
      break;
  }

  if(p == &ptable.proc[NPROC]){
    release(&ptable.lock);
    return -1;
  }

  p->tickets = tickets;

  release(&ptable.lock);
  return 0;
}

int
proc_getschedinfo(int pid, uint addr)
{
  struct proc *p;
  struct proc *caller;
  struct sched_info info;

  caller = myproc();

  acquire(&ptable.lock);

  for(p = ptable.proc; p < &ptable.proc[NPROC]; p++){
    if(p->pid == pid &&
       p->state != UNUSED &&
       p->state != EMBRYO)
      break;
  }

  if(p == &ptable.proc[NPROC]){
    release(&ptable.lock);
    return -1;
  }

  info.queue = p->queue;
  info.priority = p->priority;
  info.weight = p->weight;
  info.group_id = p->group_id;
  info.tickets = p->tickets;

  release(&ptable.lock);

  if(copyout(caller->pgdir, addr, (char*)&info, sizeof(info)) < 0)
    return -1;

  return 0;
}
//m3

//PAGEBREAK: 36
// Print a process listing to console.  For debugging.
// Runs when user types ^P on console.
// No lock to avoid wedging a stuck machine further.
void
procdump(void)
{
  static char *states[] = {
  [UNUSED]    "unused",
  [EMBRYO]    "embryo",
  [SLEEPING]  "sleep ",
  [RUNNABLE]  "runble",
  [RUNNING]   "run   ",
  [ZOMBIE]    "zombie"
  };
  int i;
  struct proc *p;
  char *state;
  uint pc[10];

  for(p = ptable.proc; p < &ptable.proc[NPROC]; p++){
    if(p->state == UNUSED)
      continue;
    if(p->state >= 0 && p->state < NELEM(states) && states[p->state])
      state = states[p->state];
    else
      state = "???";
    cprintf("%d %s %s", p->pid, state, p->name);
    if(p->state == SLEEPING){
      getcallerpcs((uint*)p->context->ebp+2, pc);
      for(i=0; i<10 && pc[i] != 0; i++)
        cprintf(" %p", pc[i]);
    }
    cprintf("\n");
  }
}
