// m3
#ifndef SCHED_H
#define SCHED_H

#define Q0 0
#define Q1 1
#define Q2 2
#define Q3 3

#define NQUEUE 4

#define AGING_THRESHOLD 100
#define BOOST_THRESHOLD 250

struct sched_info {
  int queue;
  int priority;
  int weight;
  int group_id;
  int tickets;
};

#endif
