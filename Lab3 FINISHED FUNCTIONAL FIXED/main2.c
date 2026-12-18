#include "ltr303.h"
#include <pthread.h>
#include <sched.h>
#include <string.h>
#include <time.h>
#include <limits.h>
#include <stdatomic.h>

#define NS_PER_S     1000000000L
#define PERIOD_NS    100000000L     /* 100 ms */
#define RUN_SECONDS  30
#define SAMPLER_PRIO 80

/* ---------- Delade resurser ---------- */
static pthread_mutex_t sensor_mutex;   /* skyddar I2C / ltr303-anrop */
static pthread_mutex_t data_mutex;     /* skyddar latest */

typedef struct {
    uint16_t ch0, ch1;
    int      gain;
    float    lux;
    int      count;                    /* antal sparade mätningar */
} sample_t;

static sample_t latest;
static atomic_int running = 1;

/* Latensstatistik (skrivs bara av sampler-tråden, läses av main efter join) */
static long lat_min = LONG_MAX, lat_max = LONG_MIN, lat_n = 0;
static double lat_sum = 0;
