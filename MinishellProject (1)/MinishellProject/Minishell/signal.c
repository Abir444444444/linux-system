#include "main.h"

/* Handle Ctrl+C, Ctrl+Z and background child status */
void signal_handler(int signum){
   if(signum == SIGINT){
      if(pid>0){
         // Send Ctrl+C to foreground process
         kill(pid,SIGINT);  
         printf("\n");
      }
     else{
       printf("\n");
       printf("%s",prompt);
       fflush(stdout);
     }
   }

   else if(signum == SIGTSTP){
      if(pid>0){
         // Stop foreground process
         kill(pid,SIGTSTP); 
      }
     else{
       printf("\n");
       printf("%s",prompt);
       fflush(stdout);
      }
   }
// Reap terminated background children
    else if(signum == SIGCHLD){
       //use wait pid to clear the resources
       int status;
       pid_t child_pid;
       while((child_pid = waitpid(-1,&status,WNOHANG))>0){
         Job *temp = job_lists;
         // Find the child in the job list
         while(temp!=NULL){
            if(temp->pid == child_pid){
               // Mark job done only after exit or signal
             if(WIFEXITED(status) || WIFSIGNALED(status))
               temp->status = DONE;
               break;
            }
            temp = temp->next;
         }
       }
   }

}

/* Add a stopped job to the job list */
void add_job(pid_t pid, char *command){
    // Add a job to the job list
    Job *new = malloc(sizeof(Job));

    if(new == NULL){
        perror("malloc");
        return;
    }
    new->job_id = job_count++;
    new->pid = pid;
    new->status = STOPPED;
    strcpy(new->command , command);
     // Insert new job at the beginning
    new->next = job_lists;
    job_lists = new;

}

/* Display all jobs */
void list_jobs(){
    Job * temp = job_lists;
    Job * prev = NULL;
    while(temp != NULL){
        if(temp -> status == STOPPED)
            printf("[%d] Stopped  %s\n",temp->job_id , temp->command);
        else if(temp -> status == RUNNING)
            printf("[%d] Running  %s\n",temp->job_id , temp->command);
        else if(temp -> status == DONE){
            printf("[%d] Done  %s\n",temp->job_id , temp->command);
          // Remove completed job from the list
        if(prev == NULL) job_lists = temp -> next;
        else 
           prev-> next = temp ->next;
        Job *delete = temp;
        temp = temp->next;
        free(delete);
        continue;
        }
        prev = temp;
        temp = temp->next;
    }    
        
}