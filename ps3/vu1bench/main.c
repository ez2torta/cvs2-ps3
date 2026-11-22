/* Lanzador x86 del banco VU1 (tarea 2.3). */
#include <stdio.h>
#include <stdlib.h>
void vu1bench_run(int runs, void (*out)(const char *));
int main(int argc, char **argv) { vu1bench_run(argc > 1 ? atoi(argv[1]) : 200, 0); return 0; }
