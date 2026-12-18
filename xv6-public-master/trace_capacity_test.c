// change 3p
#include "types.h"
#include "stat.h"
#include "user.h"
#include "sched.h"
#define SMALL_COUNT 8
#define WAIT_TICKS 4300

static struct sched_event events[SCHED_TRACE_CAPACITY];
static struct sched_event small[SMALL_COUNT];
static struct sched_event baseline[1];

int main(void)
{
  int n, n2, i;
  int failed = 0;
  uint start;
  
  printf(1, "\n=== Scheduler Trace Validation Test ===\n");

  // Keep the test process in Q0.
  if(setqueue(getpid(), Q0) < 0){
    printf(1, "FAIL: setqueue\n");
    exit();
  }

  // Save the latest event before generating new events.
  if(getschedtrace(baseline, 1) < 0){
    printf(1, "FAIL: baseline read\n");
    exit();
  }

  // Generate enough scheduler events to fill the buffer.
  start = uptime();

  while(uptime() - start < WAIT_TICKS)
    ;

  // Test 1: Full capacity.
  n = getschedtrace(events, SCHED_TRACE_CAPACITY);

  if(n != SCHED_TRACE_CAPACITY){
    printf(1, "FAIL: Expected 4096, got %d\n", n);
    failed++;
  }
  else{
    printf(1, "PASS: Full buffer capacity (%d)\n", n);
  }

  // Test 2: Chronological ordering.
  if(n > 1){
    for(i = 1; i < n; i++){
      if(events[i].tick < events[i-1].tick){
        printf(1, "FAIL: Chronological ordering\n");
        failed++;
        break;
      }
    }

    if(i == n)
      printf(1, "PASS: Chronological ordering\n");
  }

  // Test 3: Old events have been overwritten.
  if(n == SCHED_TRACE_CAPACITY &&
     events[0].tick > baseline[0].tick){
    printf(1, "PASS: Old events overwritten\n");
  }
  else{
    printf(1, "FAIL: Circular overwrite verification\n");
    failed++;
  }

  // Test 4: Limited read.
  n2 = getschedtrace(small, SMALL_COUNT);

  if(n2 == SMALL_COUNT){
    printf(1, "PASS: Limited read (%d events)\n", n2);
  }
  else{
    printf(1, "FAIL: Limited read returned %d\n", n2);
    failed++;
  }

  // Test 5: Non-destructive read.
  n2 = getschedtrace(events, SCHED_TRACE_CAPACITY);

  if(n2 == SCHED_TRACE_CAPACITY){
    printf(1, "PASS: History preserved after read\n");
  }
  else{
    printf(1, "FAIL: History was not preserved\n");
    failed++;
  }

  // Test 6: Zero events.
  if(getschedtrace(events, 0) == 0){
    printf(1, "PASS: Zero event request\n");
  }
  else{
    printf(1, "FAIL: Zero event request\n");
    failed++;
  }

  // Test 7: Negative count.
  if(getschedtrace(events, -1) == -1){
    printf(1, "PASS: Negative count rejected\n");
  }
  else{
    printf(1, "FAIL: Negative count validation\n");
    failed++;
  }

  // Test 8: Request greater than capacity.
  n2 = getschedtrace(events, SCHED_TRACE_CAPACITY + 1);

  if(n2 == SCHED_TRACE_CAPACITY){
    printf(1, "PASS: Oversized request capped\n");
  }
  else{
    printf(1, "FAIL: Oversized request returned %d\n", n2);
    failed++;
  }

  if(failed == 0)
    printf(1, "\n=== TRACE VALIDATION PASSED ===\n");
  else
    printf(1, "\n=== TRACE VALIDATION FAILED: %d ===\n",
           failed);

  exit();
}