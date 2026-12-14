#include <stdio.h>
#include <stdlib.h>
//#include "../libguard/guard.h"


int comparator(const void *a, const void *b){
    int v1 = *(int*)a;
    int v2 = *(int*)b;
    return((v1 > v2) - (v1 < v2));
}

int main()
{   

    int arr[] = {12,48,45,36,97,2,5,157,59,36,75};
    size_t n = sizeof(arr) / sizeof(arr[0]);

    //TODO: Implement my own qsort with foword edges as the stdlib one doesn't like this
    //qsort(arr, n, sizeof(int), GUARD_ICALL(&comparator));

    for (size_t i = 0; i < n; i++) {
        printf("%d ", arr[i]);
    }
    return 0;
}
