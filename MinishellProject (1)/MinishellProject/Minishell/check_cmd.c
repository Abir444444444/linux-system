#include "main.h"

/* Function: check_command_type
* Checks whether the given command is: 
* BUILTIN -> Shell built-in command 
* EXTERNAL -> External command 
* NO_COMMAND -> Command not found 
*/

/* Check whether command is:  BUILTIN / EXTERNAL / NO_COMMAND */
int check_command_type(char *command){
    /*List of builtin commands*/
	char *builtins[] = {"echo", "printf", "read", "cd", "pwd", "pushd", "popd", "dirs", "let", "eval",
						"set", "unset", "export", "declare", "typeset", "readonly", "getopts", "source",
						"exit", "exec", "shopt", "caller", "true", "type", "hash", "bind", "help", NULL};
    /* Check whether the command matches any built-in command */
    for(int i = 0; builtins[i] != NULL; i++){
        if(strcmp(command,builtins[i]) == 0)
             return BUILTIN;
    }
    /* Check whether the command exists in the external command list */
    for(int i = 0; external_commands[i] != NULL; i++){
        if(strcmp(command,external_commands[i]) == 0)
             return EXTERNAL;
    }
    /* Command is neither built-in nor external */
    return NO_COMMAND;
}

/* Function: extract_external_commands 
 * Reads external commands from "ext_cmd.txt"  
 * and stores them in the external_commands array 
 * */
void extract_external_commands(char **external_commands){
    char ch;
    /*  Open the file containing the list of external commands */
    int fd = open("ext_cmd.txt",O_RDONLY);
     if (fd == -1){
        perror("open");
        return;
    }
    char *temp = NULL;
    int len = 0;
    int i = 0;
    if(fd==-1){
        perror("read");
    }
    /* Read the file one character at a time */
    while(read(fd,&ch,1)>0){
        // Continue building the current command until a newline is encountered.
        if(ch!='\n'){
        // Increase memory by one byte for the new character.
          temp = realloc(temp,len+1);
          if (temp == NULL){
               
                perror("realloc");
                close(fd);
                return;
            }
          temp[len] = ch;
          len++;  
        }
        else{
            temp = realloc(temp,len+1);
            if (temp == NULL){
                perror("realloc");
                close(fd);
                return;
            }
            temp[len] ='\0';
            external_commands[i] = temp;
            i++;
            temp = NULL;
            len = 0; 
        }
    }
    // Handle last command if file does not end with '\n'
    if (temp != NULL)
    {
        temp = realloc(temp, len + 1);

        if (temp == NULL)
        {
            perror("realloc");
            close(fd);
            return;
        }

        temp[len] = '\0';

        external_commands[i] = temp;
        i++;
    }
    external_commands[i] = NULL; 
    close(fd);
}

/* * Function: execute_internal_commands 
 * Executes shell built-in commands such as: 
 * exit, pwd, cd and echo.
 *  */
void execute_internal_commands(char *input_string){
    /* * exit command 
    * Terminates the shell successfully. 
    */
    if(strcmp(input_string,"exit") == 0){
        exit(EXIT_SUCCESS);
    }
    /* * pwd command 
    * Displays the current working directory. 
    */
    else if(strcmp(input_string,"pwd") == 0){
        char buff[100];
        if(getcwd(buff,sizeof(buff)) != NULL)
          printf("%s\n",buff);
        else 
           perror("getcwd");
    }
     /* * cd command
      * Changes the current working directory.
     */
    else if(strncmp(input_string,"cd",2) == 0){
         //input_string => cd minishell
         char *path = input_string + 2; 
         // Skip spaces 
         while (*path == ' '){ 
            path++; 
        }
        if (chdir(path) == -1){ 
            perror("cd"); 
        }
    }
    /*
     * echo command
     * Prints the supplied argument or special shell variables.
     */
    else if(strncmp(input_string, "echo", 4) == 0 &&(input_string[4] == ' ' || input_string[4] == '\0')){
        // Move the pointer after "echo"
        char *arg = input_string + 4;

        // Skip spaces
        while(*arg == ' ')
            arg++;

        // echo $SHELL -  Displays the SHELL environment variable.
        if(strcmp(arg, "$SHELL") == 0){
            char *shell = getenv("SHELL");
            if(shell != NULL)
                printf("%s\n", shell);
        }

        // echo $$ - Displays the PID of the current shell process
        else if(strcmp(arg, "$$") == 0){
            printf("%d\n", getpid());
        }

        // echo $?-Displays the exit status of the last command.
        else if(strcmp(arg, "$?") == 0)
        {
            printf("%d\n", last_exit_status);
        }

        // normal echo command - Prints the supplied argument
        else
        {
            printf("%s\n", arg);
        }
    }

}