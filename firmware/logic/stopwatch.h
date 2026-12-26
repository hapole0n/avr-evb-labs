/* stopwatch.h: the timer of project 1 without any hardware. Time is counted in quarters of a second. */
#ifndef STOPWATCH_H
#define STOPWATCH_H

#include <stdbool.h>
#include <stdint.h>

#define QUARTER_MS 250u
#define QUARTERS_PER_MINUTE 240u
#define INTERVALS 4u

typedef enum { STOPPED, RUNNING, PAUSED } run_state_t;
typedef enum { NOT_FINISHED, REACHED_MAXIMUM, REACHED_ZERO } finish_t;

typedef struct {
    run_state_t state;
    bool down;         /* direction */
    uint8_t interval;  /* index: 5, 10, 35 or 42 minutes */
    uint16_t quarters; /* measured time */
    uint8_t ms;        /* milliseconds inside the present quarter, stands still during a pause */
} stopwatch_t;

typedef struct {
    bool quarter, second, minute; /* what has just been completed */
    finish_t finish;
} stopwatch_event_t;

uint8_t stopwatch_minutes(const stopwatch_t *w);
void stopwatch_start_or_pause(stopwatch_t *w); /* stop -> run, run -> pause, pause -> run */
bool stopwatch_choose(stopwatch_t *w, uint8_t interval); /* only when stopped */
stopwatch_event_t stopwatch_step_ms(stopwatch_t *w);

#endif
