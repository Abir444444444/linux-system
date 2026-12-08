#include "main.h"

/* Shell prompt */
char prompt[26]="minishell$";
/* Array to store external command names */
char *external_commands[200];
/* Head pointer of the job linked list */
Job *job_lists = NULL;
/* Job ID counter */
int job_count = 1;
/* Stores the exit status of the last executed command */
int last_exit_status = 0;

int main(){
    // Clear the terminal screen when minishell starts
    system("clear");
    //Buffer to store user input
    char input_string[100];
    //Start the shell and continuously scan user input
    scan_input(prompt,input_string);

    return 0;
}
