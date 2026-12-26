// Flat calls into the old MP task queues (oracle_wrap.cpp) for
// mpq_test.cpp, by guest address over the arena memory_base points at; the
// clock and the core are the test's, the tasks' function too
#pragma once
#include <stdint.h>

extern uint64_t oracle_clock;
extern unsigned oracle_core;
uint32_t oracle_task_function(uint32_t func, uint32_t data, uint32_t size);

void oracle_task_init(uint32_t task, uint32_t func, uint32_t data, uint32_t size);
bool oracle_run_task(uint32_t task);
void oracle_task_info(uint32_t task, uint8_t* info);
void oracle_init(uint32_t q, uint32_t tasks, uint32_t count);
bool oracle_enqueue(uint32_t q, uint32_t task);
bool oracle_term(uint32_t q);
void oracle_info(uint32_t q, uint8_t* info);
bool oracle_start(uint32_t q);
bool oracle_run_tasks(uint32_t q, int granularity);
bool oracle_stop(uint32_t q);
// whether a wait for the state ends without waiting
bool oracle_wait_now(uint32_t q, uint32_t wait_state);
uint32_t oracle_deque(uint32_t q);
uint32_t oracle_deque_tasks(uint32_t q, uint32_t* tasks, int32_t max);
bool oracle_reset(uint32_t q);
