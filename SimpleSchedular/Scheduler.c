// Scheduler.c
#include "Scheduler.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>

static job_t job_queue[MAX_JOBS];
static int job_count = 0;

static pid_t ready_queue[MAX_JOBS];
static int rq_front = 0;
static int rq_rear = 0;
static int rq_size = 0;

static int ncpu = 1;
static int tslice = 100; // milliseconds

// --- Ready queue functions ---
void add_to_ready_queue(pid_t pid)
{
    ready_queue[rq_rear] = pid;
    rq_rear = (rq_rear + 1) % MAX_JOBS;
    rq_size++;
}

pid_t pop_from_ready_queue()
{
    if (rq_size == 0)
        return 0;
    pid_t pid = ready_queue[rq_front];
    rq_front = (rq_front + 1) % MAX_JOBS;
    rq_size--;
    return pid;
}

int find_job_index(pid_t pid)
{
    for (int i = 0; i < job_count; i++)
        if (job_queue[i].pid == pid)
            return i;
    return -1;
}

void reset_scheduler()
{
    // Reset job queue
    job_count = 0;
    memset(job_queue, 0, sizeof(job_queue));

    // Reset ready queue
    rq_front = 0;
    rq_rear = 0;
    rq_size = 0;
    memset(ready_queue, 0, sizeof(ready_queue));

    // Reset other variables if needed
    ncpu = 1;
    tslice = 100;
}

void submit_job(const char *cmd)
{
    if (job_count >= MAX_JOBS)
    {
        fprintf(stderr, "Job queue full!\n");
        return;
    }

    pid_t pid = fork();
    if (pid < 0)
    {
        perror("fork failed");
        return;
    }

    if (pid == 0)
    {
        // Child stops itself immediately until scheduler signals
        raise(SIGSTOP);

        // --- MODIFIED PART ---
        char cmd_copy[CMD_LEN];
        strncpy(cmd_copy, cmd, CMD_LEN);
        
        char *argv[64]; // MAX_ARGS is 64
        int argc = 0;
        char *token = strtok(cmd_copy, " \t\r\n");
        while (token != NULL && argc < 63)
        {
            argv[argc++] = token;
            token = strtok(NULL, " \t\r\n");
        }
        argv[argc] = NULL;

        if (argc > 0) {
            execvp(argv[0], argv);
        }
        // --- END MODIFIED PART ---

        perror("exec failed");
        exit(EXIT_FAILURE);
    }

    // Parent records job info and adds to ready queue
    job_t *job = &job_queue[job_count++];
    strncpy(job->cmd, cmd, CMD_LEN - 1);
    job->cmd[CMD_LEN - 1] = '\0';
    job->pid = pid;
    job->total_slices = 0;
    job->waited_slices = 0;
    job->finished = 0;

    add_to_ready_queue(pid);
}
 

// --- Scheduler daemon ---
void scheduler_run(int NCPU, int TSLICE)
{

    ncpu = NCPU;
    tslice = TSLICE;

    int unfinished = job_count;

    printf("\n[Scheduler started] NCPU = %d | Time slice = %d ms\n", ncpu, tslice);

    while (unfinished > 0)
    {
        int cpus_this_slice = (rq_size < ncpu) ? rq_size : ncpu;
        if (cpus_this_slice == 0)
        {
            usleep(tslice * 1000);
            continue;
        }

        pid_t running[cpus_this_slice];

        // Pick jobs from ready queue
        for (int i = 0; i < cpus_this_slice; i++)
        {
            pid_t pid = pop_from_ready_queue();
            int idx = find_job_index(pid);
            if (idx == -1 || job_queue[idx].finished)
            {
                i--; // skip
                continue;
            }
            running[i] = pid;
        }

        // Print currently running PIDs
        printf("\n=== Time Slice ===\n");
        printf("Running PIDs this slice: ");
        for (int i = 0; i < cpus_this_slice; i++)
            printf("%d ", running[i]);
        printf("\n---------------------------\n");

        // Resume jobs
        for (int i = 0; i < cpus_this_slice; i++)
            kill(running[i], SIGCONT);

        // Run for one TSLICE
        usleep(tslice * 1000);

        // Stop jobs and handle completion
        for (int i = 0; i < cpus_this_slice; i++)
        {
            pid_t pid = running[i];
            int idx = find_job_index(pid);
            if (idx == -1)
                continue;

            // Always increment for each time this job was scheduled to run
            job_queue[idx].total_slices++;

            int status;
            pid_t ret = waitpid(pid, &status, WNOHANG);

            if (ret == pid || kill(pid, 0) == -1)
            {
                // Job finished
                if (!job_queue[idx].finished)
                {
                    job_queue[idx].finished = 1;
                    printf("Job PID %d finished\n", pid);
                }
                // Do NOT increment total_slices here (already incremented above)
            }
            else
            {
                // Preempt and requeue
                kill(pid, SIGSTOP);
                add_to_ready_queue(pid);
                // Do NOT increment total_slices here (already incremented above)
            }
        }

        // Increment waiting slices for jobs still in ready queue and not finished
        for (int i = 0; i < rq_size; i++)
        {
            int q_idx = find_job_index(ready_queue[(rq_front + i) % MAX_JOBS]);
            if (q_idx >= 0 && !job_queue[q_idx].finished)
                job_queue[q_idx].waited_slices++;
        }

        // Recompute unfinished jobs
        unfinished = 0;
        for (int i = 0; i < job_count; i++)
            if (!job_queue[i].finished)
                unfinished++;
    }

    printf("\n[Scheduler completed all jobs]\n");

    // Cleanup remaining zombies
    int status;
    while (waitpid(-1, &status, WNOHANG) > 0)
        ;

    // Print final job summary
    print_job_summary();
    reset_scheduler();

    exit(0);
}

// --- Print job summary ---
void print_job_summary()
{
    printf("\n%-25s %-8s %-20s %-20s\n", "Command", "PID", "Completion(TSLICE)", "Wait(TSLICE)");
    for (int i = 0; i < job_count; i++)
    {
        int completion = job_queue[i].total_slices > 0 ? job_queue[i].total_slices : 1;
        printf("%-25s %-8d %-20d %-20d\n",
               job_queue[i].cmd, job_queue[i].pid, completion, job_queue[i].waited_slices);
    }
}

void reset_scheduler_state()
{
    job_count = 0;
    rq_front = 0;
    rq_rear = 0;
    rq_size = 0;
}
