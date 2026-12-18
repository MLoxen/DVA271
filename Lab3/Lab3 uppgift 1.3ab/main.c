#include "ltr303.h"
#include <pthread.h>
#include <unistd.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <stdatomic.h>
#include <stdbool.h>

#define THREAD_COUNT 10

#define NS_PER_S 1000000000L

#define PERIOD_NS 10000000L

/* Lägg till ns nanosekunder till t */
void add_ns(struct timespec *t, long ns) {
    t->tv_nsec += ns;
    while (t->tv_nsec >= NS_PER_S) {
        t->tv_nsec -= NS_PER_S;
        t->tv_sec++;
    }
}

/* Returnerar a - b i nanosekunder */
long diff_ns(const struct timespec *a, const struct timespec *b) {
    return (a->tv_sec - b->tv_sec) * NS_PER_S + (a->tv_nsec - b->tv_nsec);
}

static pthread_mutex_t lock;

atomic_bool running = true;
/*  
    atomic_bool gör att läsningar och skrivningar av flaggan 
    inte kan krocka. Ni kan också skydda flaggan med en mutex.
    Denna teknik kommer ni behöva i labben, där användaren ska 
    kunna avsluta programmet. 
*/

void *producent_thread(void *arg) {
    while (running) {
        pthread_mutex_lock(&lock);
        printf("Producent thread: Producing new data\n");
        *(int *)arg = rand() % 10 + 1; // Generate a random number between 1 and 10
        sleep(rand() % 10 + 1);
        pthread_mutex_unlock(&lock);
    }
    return NULL;
}

void consumer_thread(int *data) {
    while (running) {
        //printf("Consumer thread...\n");
        pthread_mutex_lock(&lock);
        printf("Consumer: Data received: %d\n", *data);
        sleep(1);
        pthread_mutex_unlock(&lock);
    }
}


/* 
    -Vi ska mäta latens och jitter 
    -Kolla på schemaläggningspolicys
*/ 


/* 
    Skriv en tråd som ska vakna var 10:e ms, 1000 gånger. 
    I varje varv mäter ni hur sent tråden vaknade jämfört 
    med när den borde ha vaknat (starttid + varv · period). 
    Spara värdena i en array och skriv ut min, medel och max 
    i mikrosekunder efter loopen.
    */

    
static long latency_relative[1000];
void *relative_time(void *arg){
    struct timespec start, now1, expected;

   
    clock_gettime(CLOCK_MONOTONIC, &start);
    for (int i = 0; i < 1000; i++) {
        usleep(10000);
        clock_gettime(CLOCK_MONOTONIC, &now1);

        expected = start;
        add_ns(&expected, (long)(i + 1) * PERIOD_NS);
        latency_relative[i] = diff_ns(&now1, &expected);
    }
    //int summa;
    //for(int i = 0; i<1000; i++){
    //    summa = (float)latency_relative[i];
    //}
    //float medianvärde = summa/1000;
    //printf("Medianvärde_: %.2f\n", medianvärde);
}

static long latency_absolute[1000];
void *absolute_time(void *arg) {
    struct timespec next, now;
    

    clock_gettime(CLOCK_MONOTONIC, &next);
    for (int i = 0; i < 1000; i++) {
        add_ns(&next, PERIOD_NS);
        clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &next, NULL);
        clock_gettime(CLOCK_MONOTONIC, &now);
        latency_absolute[i] = diff_ns(&now, &next);
    }
    return NULL;
}

void print_stats(const char *name, long* arr) {
    long min = arr[0], max = arr[0];
    double sum = 0;
    for (int i = 0; i < 1000; i++) {
        if (arr[i] < min) min = arr[i];
        if (arr[i] > max) max = arr[i];
        sum += arr[i];
    }
    printf("%s\n", name);
    printf("  min:   %.1f us\n", min / 1000.0);
    printf("  medel: %.1f us\n", (sum / 1000) / 1000.0);
    printf("  max:   %.1f us\n", max / 1000.0);
    printf("  sista varvet: %.1f us\n\n", arr[1000 - 1] / 1000.0);
}

/* 
Varför inte skriva ut inne i loopen?
printf är ett systemanrop som kan ta lång och varierande tid (I/O, buffring, 
ibland blockering). Då mäter ni utskriftens tid i stället för schemaläggningen,
och utskriften kan i sig göra att tråden vaknar för sent. Därför sparar ni värdena
i en array och skriver ut efteråt.

Vad händer med felet över tid i fall 1?
usleep(10000) sover minst 10 ms, och sedan tillkommer väckningsförsening 
och tiden för clock_gettime och beräkningarna. Nästa varv börjar sova först
efter det, så förseningen från varje varv läggs på nästa. Felet ackumuleras
(drift): latensen växer i princip linjärt och är efter 1000 varv kanske 
flera tiotals ms. Kolla raden "sista varvet" i utskriften, där syns det tydligt,
och max är i fall 1 ungefär samma värde.

Varför blir det inte så i fall 2?
next räknas upp med exakt 10 ms från förra next, alltså 
längs en fast tidslinje (start + n · 10 ms), och clock_nanosleep
med TIMER_ABSTIME sover till just den tidpunkten. Vaknar tråden 
sent ett varv påverkas bara det varvet, för nästa varv siktar mot 
sin egen fasta tidpunkt. Felet nollställs alltså hela tiden i stället 
för att läggas på. Latensen stannar på typ 50–200 µs, utan trend.


Förväntat resultat: 
fall 1 ger stor och växande latens (millisekunder), 
fall 2 ger liten och jämn latens (mikrosekunder).
*/



int main(void){
    
    srand(time(NULL));
    printf("BOOTING...\n");
    
    pthread_t t; 
    int err;

    /* Fall 1 */

    err = pthread_create(&t, NULL, relative_time, NULL);
    if(err != 0){
        printf("relative_time: thread create \n\r");
        return 1;
    }

    pthread_join(t,NULL);
    print_stats("FALL 1: usleep (relative wait)", latency_relative);


    /* Fall 2 */
    err = pthread_create(&t, NULL, absolute_time, NULL);
    if (err != 0) {
        printf("absolute_time: thread create \n\r");
        return 1;
    }
    pthread_join(t, NULL);
    print_stats("FALL 2: clock_nanosleep (absolut väntan)", latency_absolute);

    
    /* 
    start = klockan nu
    upprepa för varv i = 0..999:
    sov 10 ms                        (10 ms från NU, oavsett hur sent vi vaknade förra varvet)
        now = klockan nu
        borde = start + (i+1) * 10 ms    (den fasta tidslinjen)
        latens[i] = now - borde
        efter loopen: räkna ut min, medel, max och skriv ut (i µs) */
        

    /* 
    next = klockan nu
    upprepa för varv i = 0..999:
        next = next + 10 ms              (räknas från förra next, inte från "nu")
        sov tills klockan är exakt next
        now = klockan nu
        latens[i] = now - next
    efter loopen: räkna ut min, medel, max och skriv ut (i µs)    */
    //struct timespec next, now;
    //clock_gettime(CLOCK_MONOTONIC, &next);
    //for (int i = 0; i < 1000; i++) {
    //    add_ns(&next, PERIOD_NS);
    //    clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &next, NULL);
    //    clock_gettime(CLOCK_MONOTONIC, &now);
    //    latency[i] = diff_ns(&now, &next);
    //}
//
    //int sum;
    //for(int i=0; i <1000; i++){
    //    sum =(float)latency[i];
    //}
//
    //float median = sum/1000;
//
    //printf("Absolute median, %.2f\n", median);



    printf("...CLOSING\n");
    return 0;
}
