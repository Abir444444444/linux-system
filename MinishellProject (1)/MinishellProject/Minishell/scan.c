#include "main.h"

int pid;

void scan_input(char *prompt, char *input_string){
     // Register signal handlers
    signal(SIGINT,signal_handler);
    signal(SIGTSTP,signal_handler);
    signal(SIGCHLD,signal_handler);

    // Load external commands
    extract_external_commands(external_commands);

   while(1){
      printf("%s",prompt);
      if(scanf(" %99[^\n]", input_string) == EOF){
        printf("\n");
        break;
      }
      getchar();
       // Check for PS1 command
      if(strncmp(input_string,"PS1=",4)==0){
        // Space is not allowed after PS1=
        if(input_string[4]== ' '){
            printf("command not found \n");
        }
        else{
           strcpy(prompt,input_string+4);
        }
      }
      else{
         // Get the command name
        char command_copy[100];
        strcpy(command_copy, input_string);
        char *cmd = get_command(command_copy);
        int ret = check_command_type(cmd);
        // Execute built-in command
        if(ret == BUILTIN){
            execute_internal_commands(input_string);
        }
        // Execute external command
        else if(ret == EXTERNAL){
            // Create child process
            pid = fork();
            if(pid<0){
               perror("fork");
               return;
            }
            if(pid == 0){
                // Child uses default signal handling
                signal(SIGINT,SIG_DFL);
                signal(SIGTSTP,SIG_DFL);
                // Split input using pipe '|'
                char *cmd_list[20];
                char cmd_string[100];
                int cmd_count = 0;
                strcpy(cmd_string,input_string);
                cmd_list[cmd_count] = strtok(cmd_string,"|");

                while(cmd_list[cmd_count] != NULL){
                    cmd_count++;
                    cmd_list[cmd_count] = strtok(NULL,"|");
                }
               // Execute command without pipe
                if(cmd_count < 2){
                    char *args[20];
                    //removing leading spaces
                    while(*cmd_list[0] == ' ')
                        cmd_list[0]++;
                    split_command(cmd_list[0],args);
                    execvp(args[0],args);
                    perror("Execution failed");
                    exit(EXIT_FAILURE);
                }
                // Create pipes for pipeline
                int pipefd[cmd_count-1][2];
        
                for(int i = 0; i<cmd_count -1; i++){
                    if(pipe(pipefd[i]) == -1){
                        perror("Pipe error");
                        exit(EXIT_FAILURE);
                    }
                }
              // Create process for each pipeline command
                for(int i=0; i<cmd_count; i++){
                    pid_t child_pid = fork();
                    if(child_pid < 0){
                        perror("fork");
                        exit(EXIT_FAILURE);
                    }
                    if(child_pid == 0){
                        char*argv[20];
                        while(*cmd_list[i] == ' ')
                           cmd_list[i]++;
                        split_command(cmd_list[i],argv);
                         // Connect first command to pipe output
                         if(i == 0){
                            dup2(pipefd[0][1],STDOUT_FILENO);
                        }
                        // Connect last command to pipe input
                        else if(i == cmd_count -1){
                            dup2(pipefd[i-1][0],STDIN_FILENO);
                        }
                         // Connect middle command to input and output pipes
                        else{
                            dup2(pipefd[i-1][0],STDIN_FILENO);
                            dup2(pipefd[i][1],STDOUT_FILENO);
                        }
                        //close all pipe file descriptors
                        for(int j=0;j<cmd_count-1;j++){
                           close(pipefd[j][0]);
                           close(pipefd[j][1]);
                        }
                        //Execute pipeline command
                        execvp(argv[0],argv);

                        perror("Execution failed");
                        exit(EXIT_FAILURE);
                    }
                }
                // Parent closes its pipe descriptors
                for(int i = 0; i < cmd_count - 1; i++){
                    close(pipefd[i][0]);
                    close(pipefd[i][1]);
                }
                // waits for all pipeline children
                for(int i = 0; i < cmd_count; i++){
                       wait(NULL);
                }
                exit(EXIT_SUCCESS);
            }
             // Parent waits for foreground process
            else{
                int status;
                waitpid(pid, &status , WUNTRACED);
                // Add process to job list if stopped
                if(WIFSTOPPED(status)){
                    printf("\n");
                    add_job(pid,input_string);
                }
                // Store normal exit status
                else if(WIFEXITED(status)){
                    last_exit_status = WEXITSTATUS(status);
                }
                // Store signal exit status
                else if(WIFSIGNALED(status)){
                    last_exit_status = 128+ WTERMSIG(status);
                }
            }

        }
         // Display jobs
        else if(strcmp(input_string , "jobs") == 0){
            //print the list
            list_jobs();
        }
        // Bring stopped job to foreground
        else if(strcmp(input_string , "fg") == 0){
            if(job_lists == NULL){
              printf("No jobs\n");
              continue;
           }
           Job *temp = job_lists;
           Job *prev = NULL;
           // Find first stopped job
           while(temp!= NULL && temp->status != STOPPED){
              prev = temp;
              temp = temp ->next;     
           }
           // Remove selected job from list
           if(prev == NULL) job_lists = temp->next;
           else
              prev -> next = temp -> next;
          // Continue stopped process
               pid = temp->pid;
            kill(temp->pid,SIGCONT);
            int status;
        if(waitpid(temp->pid, &status, WUNTRACED) > 0){
            // Add job again if stopped by Ctrl+Z
            if(WIFSTOPPED(status)){
                 printf("\n");
                 temp->status = STOPPED;
                  temp->next = job_lists;
                  job_lists = temp;
            }
            else{
                free(temp);
            }
        }
            pid = -1;
        }
        // Continue stopped job in background
        else if(strcmp(input_string , "bg") == 0){
            //bg -> continue the stop process in background

             if(job_lists == NULL){
              printf("No jobs\n");
              continue;
            }
           Job *temp = job_lists;
           temp -> status = RUNNING;
            kill(temp ->pid,SIGCONT);
            printf("[%d] [%d] %s &\n",temp->job_id, temp->pid, temp->command);
        }
        //Invalid command
        else{
             printf("No command found\n");
        }

      }
   }

}

// Get command name from input
char *get_command(char *input_string){
    char *token = strtok(input_string," ");
    if(token == NULL)
      return NULL;
    return token;
}

// Split command into argv array
void split_command(char *cmd_list,char** argv){
    int argv_count = 0;
    argv[argv_count] = strtok(cmd_list," ");
    while(argv[argv_count] != NULL){
        argv_count++;
        argv[argv_count] = strtok(NULL, " ");
    }
    argv[argv_count] = NULL;
}