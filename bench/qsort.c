/*
 * ack.c - call-heavy benchmark: recursive ackermann through a function pointer.
 *
 *   (none)                     unprotected baseline
 *   -DBENCH_FWD                forward edge only  (GUARD_ICALL)
 *   -DBENCH_BWD                backward edge only (GUARD_ENTER/GUARD_RETURN)
 *   -DBENCH_FWD -DBENCH_BWD    both
 */
#include "../libguard/guard.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef BENCH_FWD
#define ICALL(fp) GUARD_ICALL(fp)
#else
#define ICALL(fp) (fp)
#endif

#ifdef BENCH_BWD
#define ENTER() GUARD_ENTER()
#define RETURN(expr) GUARD_RETURN(expr)
#else
#define ENTER() ((void)0)
#define RETURN(expr) return (expr)
#endif

#define ARRAY_SIZE 10000

int comparator(const void *a, const void *b){
    ENTER();
    int v1 = *(int*)a;
    int v2 = *(int*)b;
    RETURN((v1 > v2) - (v1 < v2));
}

static void sort(void *base, size_t nmemb, size_t size, int (*comp)(const void *, const void *))
{
    unsigned char *arr = (unsigned char *)base;
    unsigned char *tmp = (unsigned char *)malloc(size);

    for (size_t i = 1; i < nmemb; i++) {
        memcpy(tmp, arr + i * size, size);

        size_t j = i;
        while (j > 0 && ICALL(comp)(arr + (j - 1) * size, tmp) > 0) {
            memcpy(arr + j * size, arr + (j - 1) * size, size);
            j--;
        }
        memcpy(arr + j * size, tmp, size);
    }

    free(tmp);
}


void init_array(int *array, size_t size, unsigned int seed)
{
    srand(seed);

    for (size_t i = 0; i < size; i++) {
        array[i] = rand();
    }
}

int main()
{   
    guard_register(comparator);
    guard_seal();
    
    struct timespec start,end;

    int array[ARRAY_SIZE];
    init_array(array, ARRAY_SIZE, 67);
    
    if(clock_gettime(CLOCK_MONOTONIC, &start) != 0){
        perror("clock_gettime");
        return 1;
    }

    size_t n = sizeof(array) / sizeof(array[0]);

    sort(array, n, sizeof(int), &comparator);

    if(clock_gettime(CLOCK_MONOTONIC, &end) != 0){
        perror("clock_gettime");
        return 1;
    }

    double secs = (end.tv_sec - start.tv_sec) + (end.tv_nsec - start.tv_nsec) / 1e9;

    fprintf(stderr,"sort[");
    for (size_t i = 0; i < n; i++) {
        fprintf(stderr,"%d ", array[i]);
    }
    fprintf(stderr,"]\n");
    printf("%.6f\n",secs);
    return 0;
}
