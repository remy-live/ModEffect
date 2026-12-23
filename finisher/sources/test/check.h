/* check.h — the smallest test harness: CHECK(what must hold); a count at the end. */
#ifndef CHECK_H
#define CHECK_H
#include <stdio.h>
static int checks_run, checks_failed;
#define CHECK(cond) do { ++checks_run; if (!(cond)) { ++checks_failed; printf("FAILED %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)
static int checks_done(const char* what)
{
    printf("%s: %d checks, %d failed\n", what, checks_run, checks_failed);
    return checks_failed ? 1 : 0;
}
#endif
