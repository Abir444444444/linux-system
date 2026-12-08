#ifndef MAIN_H
#define MAIN_H

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stdio_ext.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include <signal.h>
#include <sys/wait.h>

#define MAX_INPUT_SIZE 50
 
typedef struct Job {
    int job_id;
    pid_t pid;
    int status;
    char command[MAX_INPUT_SIZE];
    struct Job *next;
}Job;

#define BUILTIN		1
#define EXTERNAL	2
#define NO_COMMAND  3

#define STOPPED 4
#define RUNNING 5
#define DONE    6

extern char prompt[26];
extern char *external_commands[200];
extern int last_exit_status;
extern Job *job_lists;
extern int job_count;
extern int pid;


void scan_input(char *prompt, char *input_string);
char *get_command(char *input_string);
int check_command_type(char *command);
void execute_internal_commands(char *input_string);
void signal_handler(int sig_num);
void extract_external_commands(char **external_commands);
void split_command(char *cmd_list,char** args);
void add_job(pid_t pid, char *command);
void list_jobs();

#endif