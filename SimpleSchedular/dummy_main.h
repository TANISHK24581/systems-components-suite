#ifndef DUMMY_MAIN_H
#define DUMMY_MAIN_H

#include <stdio.h>
#include <unistd.h>
#include <signal.h>
#include <stdlib.h>


static void scheduler_job_init() {
    printf("[Job PID %d started]\n", getpid());
    fflush(stdout);
}


static void scheduler_job_exit() {
    printf("[Job PID %d finished]\n", getpid());
    fflush(stdout);
}


int dummy_main(int argc, char **argv);

int main(int argc, char **argv) {
    scheduler_job_init();  
    int ret = dummy_main(argc, argv);
    scheduler_job_exit();   
    return ret;
}

#define main dummy_main

#endif
