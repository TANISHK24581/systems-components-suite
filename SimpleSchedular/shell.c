#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>
#include <signal.h>
#include <time.h>
#include <sys/time.h>
#include "Scheduler.h" // Include your scheduler header
#include <errno.h>

#define MAX_CMD_LEN 1024
#define MAX_ARGS 64
#define MAX_HISTORY 100

typedef struct
{
    pid_t pid;
    char command[MAX_CMD_LEN];
    time_t exec_time;
    double duration;
} history_entry_t;

history_entry_t history[MAX_HISTORY];
int history_count = 0;
volatile sig_atomic_t shell_running = 1;

void sigint_handler(int signum)
{
    shell_running = 0;
}

void add_history(pid_t pid, char *cmd, time_t exec_time, double duration)
{
    if (history_count < MAX_HISTORY)
    {
        history[history_count].pid = pid;
        strncpy(history[history_count].command, cmd, MAX_CMD_LEN);
        history[history_count].exec_time = exec_time;
        history[history_count].duration = duration;
        history_count++;
    }
}

void print_history()
{
    printf("Command History:\n");
    for (int i = 0; i < history_count; i++)
    {
        char time_str[26];
        strncpy(time_str, ctime(&history[i].exec_time), 26);
        time_str[strcspn(time_str, "\n")] = 0;
        printf("[%d] PID: %d | Time: %s | Duration: %.6fs | Command: %s\n",
               i + 1,
               history[i].pid,
               time_str,
               history[i].duration,
               history[i].command);
    }
}

int parse_command(char *cmd, char **argv)
{
    int argc = 0;
    char *token = strtok(cmd, " \t\r\n");
    while (token != NULL && argc < MAX_ARGS - 1)
    {
        argv[argc++] = token;
        token = strtok(NULL, " \t\r\n");
    }
    argv[argc] = NULL;
    return argc;
}

void execute_command(char *cmd, history_entry_t *hist_entry)
{
    char *argv[MAX_ARGS];
    int argc = parse_command(cmd, argv);
    if (argc == 0)
        return;

    struct timeval start, end;
    gettimeofday(&start, NULL);

    pid_t pid = fork();
    if (pid < 0)
    {
        perror("fork failed");
        return;
    }

    if (pid == 0)
    {
        execvp(argv[0], argv);
        perror("exec failed");
        exit(EXIT_FAILURE);
    }
    else
    {
        int status;
        if (waitpid(pid, &status, 0) == -1)
        {
            perror("waitpid failed");
        }
        gettimeofday(&end, NULL);

        if (hist_entry != NULL)
        {
            hist_entry->pid = pid;
            strncpy(hist_entry->command, cmd, MAX_CMD_LEN);
            hist_entry->exec_time = start.tv_sec;
            hist_entry->duration = (end.tv_sec - start.tv_sec) +
                                   (end.tv_usec - start.tv_usec) / 1e6;
        }
    }
}

void execute_multi_pipes(char *command, history_entry_t *hist_entry)
{
    char *commands[MAX_ARGS];
    int n = 0;

    // Split input by pipe
    char *token = strtok(command, "|");
    while (token != NULL && n < MAX_ARGS - 1)
    {
        while (*token == ' ')
            token++; // trim leading spaces
        commands[n++] = token;
        token = strtok(NULL, "|");
    }
    commands[n] = NULL;

    int pipefd[2 * n]; // enough file descriptors

    for (int i = 0; i < n - 1; i++)
    {
        if (pipe(pipefd + i * 2) < 0)
        {
            perror("pipe failed");
            exit(EXIT_FAILURE);
        }
    }

    struct timeval start, end;
    gettimeofday(&start, NULL);

    pid_t pids[n];

    for (int i = 0; i < n; i++)
    {
        pid_t pid = fork();
        if (pid < 0)
        {
            perror("fork failed");
            exit(EXIT_FAILURE);
        }
        else if (pid == 0)
        {
            // Redirect input if not first command
            if (i != 0)
                dup2(pipefd[(i - 1) * 2], STDIN_FILENO);
            // Redirect output if not last command
            if (i != n - 1)
                dup2(pipefd[i * 2 + 1], STDOUT_FILENO);

            // Close all pipe fds in child
            for (int j = 0; j < 2 * (n - 1); j++)
                close(pipefd[j]);

            char *argv[MAX_ARGS];
            parse_command(commands[i], argv);
            execvp(argv[0], argv);
            perror("exec failed");
            exit(EXIT_FAILURE);
        }
        else
        {
            pids[i] = pid;
        }
    }

    // Close all pipe fds in parent
    for (int i = 0; i < 2 * (n - 1); i++)
        close(pipefd[i]);

    // Wait for all children
    for (int i = 0; i < n; i++)
    {
        int status;
        if (waitpid(pids[i], &status, 0) == -1)
        {
            perror("waitpid failed");
        }
        else if (WIFEXITED(status))
        {
            int exit_code = WEXITSTATUS(status);
            if (exit_code != 0)
            {
                fprintf(stderr, "Command '%s' exited with status %d\n", commands[i], exit_code);
            }
        }
        else if (WIFSIGNALED(status))
        {
            fprintf(stderr, "Command '%s' killed by signal %d\n", commands[i], WTERMSIG(status));
        }
    }

    gettimeofday(&end, NULL);

    if (hist_entry != NULL)
    {
        hist_entry->pid = pids[n - 1]; // last process pid
        strncpy(hist_entry->command, command, MAX_CMD_LEN);
        hist_entry->exec_time = start.tv_sec;
        hist_entry->duration = (end.tv_sec - start.tv_sec) +
                               (end.tv_usec - start.tv_usec) / 1e6;
    }
}

int launch(char *command, history_entry_t *hist_entry)
{
    if (strchr(command, '|'))
    {
        execute_multi_pipes(command, hist_entry);
    }
    else
    {
        execute_command(command, hist_entry);
    }
    return 1;
}

void sigchld_handler(int signo)
{
    (void)signo;
    while (waitpid(-1, NULL, WNOHANG) > 0)
    {
    }
}

int main(int argc, char *argv[])
{
    signal(SIGALRM, SIG_IGN);
    signal(SIGCHLD, sigchld_handler);
    if (argc != 3)
    {
        printf("Usage: %s <NCPU> <TSLICE(ms)>\n", argv[0]);
        return 1;
    }

    int NCPU = atoi(argv[1]);
    int TSLICE = atoi(argv[2]);

    char input[MAX_CMD_LEN];
    history_entry_t hist_entry;
    signal(SIGINT, sigint_handler);

    pid_t scheduler_pid = 0;

    while (shell_running)
    {
        printf("simpleshell> ");
        fflush(stdout);

        if (fgets(input, sizeof(input), stdin) == NULL)
        {
            if (feof(stdin))
                break;
            continue;
        }

        input[strcspn(input, "\n")] = 0;
        if (strlen(input) == 0)
            continue;

        if (strcmp(input, "exit") == 0)
        {
            if (scheduler_pid > 0)
            {
                kill(scheduler_pid, SIGTERM);
                waitpid(scheduler_pid, NULL, 0);
            }
            break;
        }

        if (strcmp(input, "history") == 0)
        {
            print_history();
            continue;
        }

        // Scheduler integration
        if (strncmp(input, "submit ", 7) == 0)
        {
            char *job_cmd = input + 7;
            submit_job(job_cmd); // only store the job
           
            continue;
        }

	if (strcmp(input, "run") == 0)
	{
   	 // ---> ADD THIS BLOCK OF CODE <---
   	 // Check if a scheduler was previously started and if it has since terminated.
   	 if (scheduler_pid > 0) {
        	// Use kill with signal 0 to check for the process's existence.
     	   if (kill(scheduler_pid, 0) == -1 && errno == ESRCH) {
            // ESRCH means "No such process". The scheduler finished.
            printf("Previous scheduler (PID %d) has finished.\n", scheduler_pid);
            waitpid(scheduler_pid, NULL, 0); // Clean up the zombie process
            scheduler_pid = 0; // Reset the PID so we can start a new one.
        }
    }
    // ---> END OF ADDED BLOCK <---

    if (scheduler_pid == 0)
    {
        scheduler_pid = fork();
        if (scheduler_pid == 0)
        {
            // Child: run the scheduler and exit when done
            scheduler_run(NCPU, TSLICE);
            exit(0);
        }
        else if (scheduler_pid > 0)
        {
            // Parent: do NOT wait here — allow prompt to appear immediately
            printf("Scheduler started with pid %d\n", scheduler_pid);
            reset_scheduler_state(); 
        }
    }
    else
    {
        printf("Scheduler already running with pid %d\n", scheduler_pid);
    }
    continue;
}
         // Normal command execution
        launch(input, &hist_entry);
        add_history(hist_entry.pid, hist_entry.command, hist_entry.exec_time, hist_entry.duration);
    }

    // printf("\nSubmitted Job Details:\n");
    // printf("%-25s %-8s %-15s %-15s\n", "Command", "PID", "Completion(TSLICE)", "Wait(TSLICE)");
    // printf("\nSubmitted Job Details will be shown when scheduler completes.\n");

    // print_job_summary();

    printf("\nSimpleShell terminated. Execution details:\n");
    print_history();

    return 0;
}
