// m3
#ifndef SCHED_H
#define SCHED_H

#define Q0 0
#define Q1 1
#define Q2 2
#define Q3 3

#define NQUEUE 4

//!!Change 3!!
#ifndef VICEOS_VERSION
#define VICEOS_VERSION 3
#endif

#if VICEOS_VERSION == 1

#define VICEOS_AGING_ENABLED 0
#define VICEOS_BOOST_ENABLED 0

#elif VICEOS_VERSION == 2

#define VICEOS_AGING_ENABLED 1
#define VICEOS_BOOST_ENABLED 0

#elif VICEOS_VERSION == 3

#define VICEOS_AGING_ENABLED 1
#define VICEOS_BOOST_ENABLED 1

#else

#error "VICEOS_VERSION must be 1, 2, or 3"

#endif

//!!Change 3!!
#define Q0_QUANTUM_TICKS 1
#define Q1_BASE_QUANTUM_TICKS 2
#define Q2_QUANTUM_TICKS 1
#define Q3_QUANTUM_TICKS 1
#define BOOST_QUANTUM_TICKS 1

#define AGING_THRESHOLD 100
#define BOOST_THRESHOLD 250

struct sched_info {
  int queue;
  int priority;
  int weight;
  int group_id;
  int tickets;
};

//change 3p
#define SCHED_TRACE_CAPACITY 4096
#define SCHED_EVENT_DISPATCH    1
#define SCHED_EVENT_AGING       2
#define SCHED_EVENT_BOOST_START 3
#define SCHED_EVENT_BOOST_END   4

struct sched_event {
  unsigned int tick;
  int pid;
  int type;
  int from_queue;
  int to_queue;
};
#endif
