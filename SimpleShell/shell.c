#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>
#include <signal.h>
#include <time.h>
#include <sys/time.h>


#define MAX_CMD_LEN 1024    //Total lenght of the single command 
#define MAX_ARGS 64         //Total number of arguements of the single command 
#define MAX_HISTORY 100     //Total number of command 

// To maintain the history of each command
typedef struct {
    pid_t pid;               // Process ID 
    char command[MAX_CMD_LEN];   // command
    time_t exec_time;
    double duration;
} history_entry_t;

history_entry_t history[MAX_HISTORY];  // array in which each element is the struct of type history_entry_t history of each command
int history_count = 0;

volatile sig_atomic_t shell_running = 1;

void sigint_handler(int signum) {
    shell_running = 0;  // signal main loop to stop
}

void add_history(pid_t pid, char *cmd, time_t exec_time, double duration) {
    if (history_count < MAX_HISTORY) {
        history[history_count].pid = pid;
        strncpy(history[history_count].command, cmd, MAX_CMD_LEN);
        history[history_count].exec_time = exec_time;
        history[history_count].duration = duration;
        history_count++;
    }
}

void print_history() {
    printf("Command History:\n");
    for (int i = 0; i < history_count; i++) {
        // Get the time string
        char time_str[26];
        strncpy(time_str, ctime(&history[i].exec_time), 26);
        time_str[strcspn(time_str, "\n")] = 0;  // Remove trailing newline

        printf("[%d] PID: %d | Time: %s | Duration: %.6fs | Command: %s\n",
               i + 1,
               history[i].pid,
               time_str,
               history[i].duration,
               history[i].command);
    }
}

int parse_command(char *cmd, char **argv) { //argv is pointer the the array containing command having space 
    int argc = 0;
    char *token = strtok(cmd, " \t\r\n");
    while (token != NULL && argc < MAX_ARGS - 1) {
        argv[argc++] = token;
        token = strtok(NULL, " \t\r\n");
    }
    argv[argc] = NULL;                    //argv is pointer the the array containing command not having 

    return argc;

    // if char cmd[] = "ls -l /home/user"
    // argc = 3
    // argv[0] = "ls"
    // argv[1] = "-l"
    // argv[2] = "/home/user"
    // argv[3] = NULL
}



void execute_command(char *cmd, history_entry_t *hist_entry) {
    char *argv[MAX_ARGS];
    int argc = parse_command(cmd, argv);
    if (argc == 0) return;

    struct timeval start, end;
    gettimeofday(&start, NULL);  // start time in microseconds

    pid_t pid = fork();
    if (pid < 0) {
        perror("fork failed");
        return;
    }

    if (pid == 0) {
        // Child process executes the command
        execvp(argv[0], argv);
        perror("exec failed");
        exit(EXIT_FAILURE);
    } else {
        // Parent waits for child with error checking
        int status;
        if (waitpid(pid, &status, 0) == -1) {
            perror("waitpid failed");
        } else if (WIFEXITED(status)) {
            int exit_code = WEXITSTATUS(status);
            if (exit_code != 0) {
                fprintf(stderr, "Command '%s' exited with status %d\n", argv[0], exit_code);
            }
        } else if (WIFSIGNALED(status)) {
            fprintf(stderr, "Command '%s' killed by signal %d\n", argv[0], WTERMSIG(status));
        }

        gettimeofday(&end, NULL);  // end time

        // Record history
        if (hist_entry != NULL) {
            hist_entry->pid = pid;
            strncpy(hist_entry->command, cmd, MAX_CMD_LEN);
            hist_entry->exec_time = start.tv_sec;  // record seconds
            hist_entry->duration = (end.tv_sec - start.tv_sec) + 
                                   (end.tv_usec - start.tv_usec) / 1e6; // seconds + microseconds
        }
    }
}


void execute_multi_pipes(char *command, history_entry_t *hist_entry) {
    char *commands[MAX_ARGS];
    int n = 0;

    // Split input by pipe
    char *token = strtok(command, "|");
    while (token != NULL && n < MAX_ARGS - 1) {
        while (*token == ' ') token++; // trim leading spaces
        commands[n++] = token;
        token = strtok(NULL, "|");
    }
    commands[n] = NULL;

    int pipefd[2*n]; // enough file descriptors
    for (int i = 0; i < n-1; i++) {
        if (pipe(pipefd + i*2) < 0) {
            perror("pipe failed");
            exit(EXIT_FAILURE);
        }
    }

    struct timeval start, end;
    gettimeofday(&start, NULL);

    pid_t pids[n];

    for (int i = 0; i < n; i++) {
        pid_t pid = fork();
        if (pid < 0) {
            perror("fork failed");
            exit(EXIT_FAILURE);
        } else if (pid == 0) {
            // Redirect input if not first command
            if (i != 0) dup2(pipefd[(i-1)*2], STDIN_FILENO);
            // Redirect output if not last command
            if (i != n-1) dup2(pipefd[i*2+1], STDOUT_FILENO);

            // Close all pipe fds in child
            for (int j = 0; j < 2*(n-1); j++) close(pipefd[j]);

            char *argv[MAX_ARGS];
            parse_command(commands[i], argv);
            execvp(argv[0], argv);
            perror("exec failed");
            exit(EXIT_FAILURE);
        } else {
            pids[i] = pid;
        }
    }

    // Close all pipe fds in parent
    for (int i = 0; i < 2*(n-1); i++) close(pipefd[i]);

    // Wait for all children with error checking
    for (int i = 0; i < n; i++) {
        int status;
        if (waitpid(pids[i], &status, 0) == -1) {
            perror("waitpid failed");
        } else if (WIFEXITED(status)) {
            int exit_code = WEXITSTATUS(status);
            if (exit_code != 0) {
                fprintf(stderr, "Command '%s' exited with status %d\n", commands[i], exit_code);
            }
        } else if (WIFSIGNALED(status)) {
            fprintf(stderr, "Command '%s' killed by signal %d\n", commands[i], WTERMSIG(status));
        }
    }

    gettimeofday(&end, NULL);

    if (hist_entry != NULL) {
        hist_entry->pid = pids[n-1]; // store last process pid
        strncpy(hist_entry->command, command, MAX_CMD_LEN);
        hist_entry->exec_time = start.tv_sec;
        hist_entry->duration = (end.tv_sec - start.tv_sec) + 
                               (end.tv_usec - start.tv_usec)/1e6;
    }
}

int launch(char *command, history_entry_t *hist_entry) {
    if (strchr(command, '|')) {
        execute_multi_pipes(command, hist_entry);
    } else {
        char *argv[MAX_ARGS];
        parse_command(command, argv);
        if (argv[0] == NULL) return 1;

        struct timeval start, end;
        gettimeofday(&start, NULL);

        pid_t pid = fork();
        if (pid < 0) {
            perror("fork failed");
            return 1;
        }

        if (pid == 0) {
            execvp(argv[0], argv);
            perror("exec failed");
            exit(EXIT_FAILURE);
        } else {
            int status;
            if (waitpid(pid, &status, 0) == -1) {
                perror("waitpid failed");
            } else if (WIFEXITED(status)) {
                int exit_code = WEXITSTATUS(status);
                if (exit_code != 0) {
                    fprintf(stderr, "Command '%s' exited with status %d\n", argv[0], exit_code);
                }
            } else if (WIFSIGNALED(status)) {
                fprintf(stderr, "Command '%s' killed by signal %d\n", argv[0], WTERMSIG(status));
            }

            gettimeofday(&end, NULL);
            if (hist_entry != NULL) {
                hist_entry->pid = pid;
                strncpy(hist_entry->command, command, MAX_CMD_LEN);
                hist_entry->exec_time = start.tv_sec;
                hist_entry->duration = (end.tv_sec - start.tv_sec) + 
                                       (end.tv_usec - start.tv_usec)/1e6;
            }
        }
    }
    return 1;
}


int main() {
    char input[MAX_CMD_LEN];
    history_entry_t hist_entry;

    signal(SIGINT, sigint_handler);

    while (shell_running) {
        printf("simpleshell> ");
        fflush(stdout);          //Displays a prompt immediately

        if (fgets(input, sizeof(input), stdin) == NULL) {
            if (feof(stdin)) { //returns true if EOF is reached if control+D is pressed
                break;
            }
            continue;
        }

        if (strlen(input) <= 1) {
            continue;
        }

        input[strcspn(input, "\n")] = 0;  // Remove trailing newline

        if (strcmp(input, "exit") == 0) {
            break;
        }

        if (strcmp(input, "history") == 0) {
            print_history();
            continue;
        }

        launch(input, &hist_entry);  // Call launch to execute command

        add_history(hist_entry.pid, hist_entry.command, hist_entry.exec_time, hist_entry.duration); // to save history
    }

    printf("\nSimpleShell terminated. Execution details:\n");
    print_history();

    return 0;
}
