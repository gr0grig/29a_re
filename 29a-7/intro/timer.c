/* timer.c - performance counter stamps.  Only ever started, never read. */
#include "intro.h"

/* 0040418b; 0040415b, 00404164 and 00404184 are the constructor and destructors */
void Timer_Start(Timer *t, int slot)
{
    QueryPerformanceCounter(&t->stamp[slot]);
}
