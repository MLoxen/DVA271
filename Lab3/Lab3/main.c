#include "ltr303.h"
#include <pthread.h>
#include <unistd.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

//enum { THREAD_COUNT = 10 };
#define THREAD_COUNT 10

void *thread_function(void *arg){
    int id = *(int *)arg;

    printf("Thread ID: %d\n", id);
    sleep(1+rand()%10);

    printf("Bye from thread %d\n", id);
    return NULL;

}

void *producent_thread(void *arg) {
    while (1) {
        printf("Producent thread...\n");
        *(int *)arg = rand() % 10 + 1; // Generate a random number between 1 and 10
        sleep(rand() % 10 + 1);
    }
    return NULL;
}

void consumer_thread(int *data) {
    while (1) {
        //printf("Consumer thread...\n");
        printf("Consumer: Data received: %d\n", *data);
        sleep(1);
    }
}

void *ping_thread_function(void *arg) {
    while (1) {
        printf("Ping thread...\n");
        sleep(1);
    }
    return NULL;
}

int main(void){
    pthread_t thread[THREAD_COUNT];
    int thread_ids[THREAD_COUNT];


    pthread_t ping;


    int data = 0;

    srand(time(NULL));
    printf("BOOTING...\n");

    if(pthread_create(&ping, NULL, ping_thread_function, NULL) != 0) {
        printf("Failed to create ping thread\n");
        return 1;
    }
    
    /* Starta de 10 trådarna */
    int created = 0;
    for (int i = 0; i < THREAD_COUNT; i++) {
        thread_ids[i] = i+1;

        int error = pthread_create(&thread[i], NULL, thread_function, &thread_ids[i]);
        if (error != 0) {
            printf("pthread_create failed for thread: %d \n", i);
            break;
        }
        
        created++;
    }

    /* Vänta på de 10 trådarna */
    for (int i = 0; i < created; i++) {
        int error = pthread_join(thread[i], NULL);
        if (error != 0) {
            printf("pthread_join failed for thread %d\n", i);
        }
    }

    /* Avbryt ping-tråden */
    pthread_cancel(ping);
    pthread_join(ping, NULL);

    printf("...CLOSING\n");
    return 0;
}
