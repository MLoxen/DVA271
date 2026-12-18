#include "ltr303.h"
#include <pthread.h>
#include <sched.h>
#include <string.h>
#include <time.h>
#include <limits.h>
#include <stdatomic.h>
#include <stdbool.h>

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
static atomic_bool running = true;

/* Latensstatistik (skrivs bara av sampler-tråden, läses av main efter join) */
static long lat_min = LONG_MAX, lat_max = LONG_MIN, lat_n = 0;
static double lat_sum = 0;

/* ---------- Hjälpfunktioner ---------- */
static void add_ns(struct timespec *t, long ns) {
    t->tv_nsec += ns;
    while (t->tv_nsec >= NS_PER_S) {
        t->tv_nsec -= NS_PER_S;
        t->tv_sec++;
    }
}

static long diff_ns(const struct timespec *a, const struct timespec *b) {
    return (a->tv_sec - b->tv_sec) * NS_PER_S + (a->tv_nsec - b->tv_nsec);
}

static void sleep_ms(long ms) {
    struct timespec ts = { ms / 1000, (ms % 1000) * 1000000L };
    nanosleep(&ts, NULL);
}

static int next_gain(int g) {
    switch (g) {
        case 1:  return 2;
        case 2:  return 4;
        case 4:  return 8;
        case 8:  return 48;
        case 48: return 96;
        default: return g;
    }
}

static int prev_gain(int g) {
    switch (g) {
        case 96: return 48;
        case 48: return 8;
        case 8:  return 4;
        case 4:  return 2;
        case 2:  return 1;
        default: return g;
    }
}

/* ---------- Trådar ---------- */

/* Realtidstråd: periodisk sampling med absolut väntan */
static void *sampler_task(void *arg) {
    struct timespec next, now;
    clock_gettime(CLOCK_MONOTONIC, &next);

    while (running) {
        add_ns(&next, PERIOD_NS);
        clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &next, NULL);
        clock_gettime(CLOCK_MONOTONIC, &now);

        /* Mät latens innan vi gör I2C (annars mäter vi I2C-tiden) */
        long lat = diff_ns(&now, &next);
        if (lat < lat_min) lat_min = lat;
        if (lat > lat_max) lat_max = lat;
        lat_sum += lat;
        lat_n++;

        /* Läs sensorn, hela avläsningen under samma lås */
        sample_t s;
        int ok = 0;
        pthread_mutex_lock(&sensor_mutex);
        if (has_new_data()) { //has new data ska egentligen va här, fuck den !
            s.ch1  = sample_data_ch1(); // VARFÖR FAN SPELAR DE ROLL OM CH1 E FÖRRE CH0 FÖR HASNEWDATA, DEN FUNKAR INTE OM DET ÄR NUVARANDE ORDNING!!
            s.ch0  = sample_data_ch0(); 
            s.gain = als_gain_read();
            s.lux  = luxConv(s.ch0, s.ch1);
            ok = 1;
        }
        pthread_mutex_unlock(&sensor_mutex);

        /* Spara resultatet (separat lås, aldrig båda på en gång) */
        if (ok) {
            pthread_mutex_lock(&data_mutex);
            s.count = latest.count + 1;
            latest = s;
            pthread_mutex_unlock(&data_mutex);
        }
    }
    return NULL;
}

/* Vanlig tråd: justerar gain utifrån senaste ch0 */
static void *gain_task(void *arg) {
    pthread_mutex_lock(&sensor_mutex);
    int gain = als_gain_read();
    pthread_mutex_unlock(&sensor_mutex);

    while (running) {
        sleep_ms(1000);

        pthread_mutex_lock(&data_mutex);
        sample_t s = latest;
        pthread_mutex_unlock(&data_mutex);

        if (s.count == 0) continue;     /* ingen mätning än */

        int new_gain = gain;
        if (s.ch0 < 1000 && gain != 96)     new_gain = next_gain(gain);
        else if (s.ch0 > 3000 && gain != 1) new_gain = prev_gain(gain);

        if (new_gain != gain) {
            pthread_mutex_lock(&sensor_mutex);
            if (set_als_gain(new_gain) > 0) gain = new_gain;
            pthread_mutex_unlock(&sensor_mutex);
        }
    }
    return NULL;
}

/* Vanlig tråd: skriver ut senaste värdet */
static void *printer_task(void *arg) {
    while (running) {//while(running)
        sleep_ms(500);

        pthread_mutex_lock(&data_mutex);
        sample_t s = latest;
        pthread_mutex_unlock(&data_mutex);

        if (s.count > 0)
            printf("#%d  ch0: %u  ch1: %u  gain: %d  lux: %.2f\n",
                   s.count, s.ch0, s.ch1, s.gain, s.lux);
        else
            printf("Ingen data än\n");
    }
    return NULL;
}

/* ---------- main ---------- */
int main(void) {
    pthread_t t_sampler, t_gain, t_printer;
    int err;

    printf("Initializing sensor...\n");
    init(1);
    if (set_active() < 0) {
        printf("Error setting active\n");
        return 1;
    }
    sleep_ms(100);                      /* sensorn behöver tid att starta */

    /* Mutexar med prioritetsarv */

    /* Deklarerar ett attributobjekt. Det är en "inställningsmall" som beskriver
    hur en mutex ska bete sig. Det är inte en mutex i sig. */
    pthread_mutexattr_t mattr;

    /* Initierar mallen med standardvärden. Måste göras innan man ändrar något i den. */
    pthread_mutexattr_init(&mattr);

    /* Ändrar mallen: mutexar skapade från den får prioritetsarv (priority inheritance).
    Om en tråd med hög prioritet väntar på mutexen höjs ägarens prioritet
    tillfälligt till samma nivå, tills ägaren släpper mutexen. */
    pthread_mutexattr_setprotocol(&mattr, PTHREAD_PRIO_INHERIT);

    /* Skapar själva mutexen sensor_mutex och ger den inställningarna från mallen. */
    pthread_mutex_init(&sensor_mutex, &mattr);

    /* Skapar mutexen data_mutex med exakt samma inställningar. Mallen kan
    återanvändas för flera mutexar. */
    pthread_mutex_init(&data_mutex, &mattr);

    /* Städar bort mallen. Mutexarna som redan skapats påverkas inte, de har
    fått sina egna kopior av inställningarna. */
    pthread_mutexattr_destroy(&mattr);

    /* Sampler-tråden med SCHED_FIFO */
    pthread_attr_t attr;
    struct sched_param param = { .sched_priority = SAMPLER_PRIO };
    pthread_attr_init(&attr);
    pthread_attr_setinheritsched(&attr, PTHREAD_EXPLICIT_SCHED);
    pthread_attr_setschedpolicy(&attr, SCHED_FIFO);
    pthread_attr_setschedparam(&attr, &param);

    err = pthread_create(&t_sampler, &attr, sampler_task, NULL);
    pthread_attr_destroy(&attr);
    if (err != 0) {
        printf("SCHED_FIFO misslyckades: %s (kor med sudo?)\n", strerror(err));
        printf("Fortsatter med vanlig schemalaggning\n");
        err = pthread_create(&t_sampler, NULL, sampler_task, NULL);
        if (err != 0) {
            printf("pthread_create: %s\n", strerror(err));
            return 1;
        }
    }

    pthread_create(&t_gain, NULL, gain_task, NULL);
    pthread_create(&t_printer, NULL, printer_task, NULL);

    sleep(RUN_SECONDS);
    running = false;

    pthread_join(t_sampler, NULL);
    pthread_join(t_gain, NULL);
    pthread_join(t_printer, NULL);

    printf("\nSamplerns latens (%ld varv):\n", lat_n);
    printf("  min:   %.1f us\n", lat_min / 1000.0);
    printf("  medel: %.1f us\n", (lat_sum / lat_n) / 1000.0);
    printf("  max:   %.1f us\n", lat_max / 1000.0);

    pthread_mutex_destroy(&sensor_mutex);
    pthread_mutex_destroy(&data_mutex);
    return 0;
}