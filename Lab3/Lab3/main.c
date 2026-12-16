#include "ltr303.h"
#include <pthread.h>
#include <unistd.h>

/* int pthread_create(pthread_t *thread, const pthread_attr_t *attr,
                        void *(*start_routine)(void *), void *arg); */
/*On success, pthread_create() returns 0; on error, it returns an error code. */

int *n;

void *thread_function(void *arg){
    printf("Hello from Thread\n");

    *n += *(int *)arg; //Gör något med n
    printf("x_thread: %d\n\r", *n);
    return NULL;
}


int main(void){
    printf("BOOTING...\n");

    int x = 3;
    int y = 6;
    n = &x;

    pthread_t thread;
    pthread_create(&thread, NULL, thread_function, &y);
    printf("x: %d\n", x);

    

    printf("...CLOSING\n");
    sleep(1);
}
