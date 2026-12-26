#include "stopwatch.h"

#include "flash.h"

static const uint8_t minutes[INTERVALS] FLASH = {5, 10, 35, 42};

uint8_t stopwatch_minutes(const stopwatch_t *w) { return flash_byte(&minutes[w->interval]); }

static uint16_t limit(const stopwatch_t *w) { return stopwatch_minutes(w) * QUARTERS_PER_MINUTE; }

void stopwatch_start_or_pause(stopwatch_t *w) {
    if (w->state == RUNNING) {
        w->state = PAUSED;
        return;
    }
    if (w->state == STOPPED) {
        w->quarters = w->down ? limit(w) : 0;
        w->ms = 0;
    }
    w->state = RUNNING;
}

bool stopwatch_choose(stopwatch_t *w, uint8_t interval) {
    if (w->state != STOPPED || interval >= INTERVALS) return false;
    w->interval = interval;
    return true;
}

stopwatch_event_t stopwatch_step_ms(stopwatch_t *w) {
    stopwatch_event_t e = {false, false, false, NOT_FINISHED};
    if (w->state != RUNNING || ++w->ms < QUARTER_MS) return e;
    w->ms = 0;
    if (!w->down) {
        w->quarters++;
    } else if (w->quarters > 0) {
        w->quarters--;
    }
    e.quarter = true;
    e.second = w->quarters % 4 == 0;
    e.minute = w->quarters % QUARTERS_PER_MINUTE == 0;
    if (!w->down && w->quarters >= limit(w)) e.finish = REACHED_MAXIMUM;
    if (w->down && w->quarters == 0) e.finish = REACHED_ZERO;
    if (e.finish != NOT_FINISHED) w->state = STOPPED;
    return e;
}
