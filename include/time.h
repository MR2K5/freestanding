#pragma once

#include <stddef.h>
#include <stdint.h>

typedef int64_t time_t;
typedef intptr_t clock_t;

struct timespec {
    time_t tv_sec;
    int64_t tv_nsec;
};