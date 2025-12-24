#ifndef SCHEDULER_H
#define SCHEDULER_H
#include <sys/types.h>
#include <signal.h>

#define MAX_JOBS 100
#define CMD_LEN 1024

typedef struct {
    pid_t pid;
    char cmd[CMD_LEN];
    int total_slices;    // Number of TSLICE required to finish
    int waited_slices;   // Number of TSLICE waited in queue
    int finished;        // 1 if finished
    
} job_t;

void submit_job(const char *cmd);
void reset_scheduler();
void scheduler_run(int NCPU, int TSLICE);
void print_job_summary();
void reset_scheduler_state();
#endif
