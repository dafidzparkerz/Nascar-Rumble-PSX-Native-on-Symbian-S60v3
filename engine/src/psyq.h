/* The recogniser of Sony's library: psyq.c. want: number of a name, -1 not needed. out: in order of the addresses; hook 0: the name lies there (the first one counts), 1: the function to be replaced there (the last one counts) */
#ifndef PSYQ_H
#define PSYQ_H
typedef void (*PsyqOut)(void *arg, unsigned address, int name, int hook);
int psyq_run(const void *sig, const unsigned *words, int n, unsigned base, int (*want)(const char *), PsyqOut out, void *arg);      /* number of objects known, < 0: failed */
#endif
