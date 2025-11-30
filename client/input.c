#include "input.h"
#include "command_parser.h"
#include <string.h>


client_op*  take_input(){
    char input_buffer[1024] = {0};

    // print prompt
    start:
    printf("client> "); fflush(stdout);
    OP op_type;

    // take input from user
    if (fgets(input_buffer, sizeof(input_buffer)-1, stdin) == NULL){
        fprintf(stderr, "[Error - Client - input.c] - Failed to read input from user\n");
        goto start;
    }

    // trim the last newline character
    int input_len = strlen(input_buffer);
    input_buffer[input_len-1] = '\0'; // removes the newline char at the end
    
    fprintf(stderr, "[DEBUG - Client - input.c] - raw input  before strtok: %s\n", input_buffer);
    // parse first token to determine command type
    char* working_copy = strdup(input_buffer); // create a modifiable copy
    char* command = strtok(working_copy, " "); // returns the FIRST token before space
    fprintf(stderr, "[DEBUG - Client - input.c] - raw input buffer after strtok: %s\n", input_buffer);
    fprintf(stderr, "[DEBUG - Client - input.c] - command: %s\n", command);

    if ( command == NULL || strlen(command) == 0){
        // empty input
        goto start;
    }

    // compare command with known commands
    if (strcmp(command, "VIEW") == 0){
        op_type = VIEW;
        // handle VIEw command
        printf("VIEW command received\n");
        // further processing...
    }
    else if (strcmp(command, "READ") == 0){
        op_type = READ;
        // handle READ command
        printf("READ command received\n");
        // further processing...
    }
    else if (strcmp(command, "CREATE") == 0){
        op_type = CREATE;
        // handle CREATE command
        printf("CREATE command received\n");
        // further processing...
    }
    else if (strcmp(command, "WRITE") == 0){
        op_type = WRITE;
        // handle WRITE command
        printf("WRITE command received\n");
        // further processing...
    }
    else if (strcmp(command, "UNDO") == 0){
        op_type = UNDO;
        // handle UNDO command
        printf("UNDO command received\n");
        // further processing...
    }
    else if (strcmp(command, "DELETE") == 0){
        op_type = DELETE;
        // handle DELETe command
        printf("DELETE command received\n");
    }
    else if (strcmp(command, "STREAM") == 0){
        op_type = STREAM;
        // handle STREAM command - display content of file word by word with a delay of 0.1s
        printf("STREAM command received\n");
        // further processing...
    }
    else if (strcmp(command, "LIST") == 0){
        op_type = LIST;
        // handle LIST command - list all users in the system
        printf("LIST command received\n");
        // further processing...
    }
    else if (strcmp(command, "ADDACCESS") == 0){
        op_type = ADDACCESS;
        printf("ADDACCESS command received\n");
        // further processing...
    }
    else if (strcmp(command, "REMACCESS") == 0){
        op_type = REMACCESS;
        printf("REMACCESS command received\n");
        // further processing...
    }
    else if (strcmp(command, "EXEC") == 0){
        op_type = EXEC;
        // handle EXEC command - execute a file as commands on the name server and pipe output to client
        printf("EXEC command received\n");
        // further processing...
    }
    else if (strcmp(command, "INFO") == 0){
        op_type = INFO;
        // handle INFO command - get metadata info about a file
        printf("INFO command received\n");
        // further processing...
    }
    else if (strcmp(command, "EXIT") == 0){
        op_type = EXIT;
        // handle EXIT command - exit the client
        printf("EXIT command received\n");
        // further processing...
    }
    else{
        printf("Unknown command: %s\n", command);
        goto start;
    }

    client_op* payload;
    if (op_type == LIST){
        // no more args ONLY "LIST" allowed.
        payload = parse_list_command(input_buffer);
    }
    if (op_type != EXIT && op_type != WRITE && op_type != REMACCESS && op_type != ADDACCESS && op_type != VIEW && op_type != LIST){
        // group 1: "<command> <fname>"" argument commands: READ, EXEC, DELETE, UNDO, CREATE, INFO, STREAM
        payload = parse_group1_commands(input_buffer);
        if (payload == NULL){
            printf("User error: Incorrect syntax: <%s> <filename> is expected\n", command);
        }
    } 
    else if (op_type == VIEW){
        // parse VIEW command:
        // "VIEW" OR VIEW -[a|l]*
        payload = parse_view_command(input_buffer);
        if (payload == NULL){
            printf("User error: Incorrect syntax for VIEW command: expected 'VIEW' or 'VIEW -[a|l]*' \n");
        }
    }
    else if (op_type == ADDACCESS){
        payload = parse_add_access(input_buffer);
    }
    else if (op_type == REMACCESS){
        payload = parse_rem_access(input_buffer);
    }
    else if (op_type == WRITE){
        payload = parse_write_command(input_buffer);
    }
    else if (op_type == EXIT){
        payload = malloc(sizeof(client_op));
        if (payload == NULL){
            fprintf(stderr, "[ERROR - Client - input.c : failed to alloc memory for EXIT op struct]\n");
            goto start;
        }
        payload->op = EXIT;
        payload->data[0] = '\0'; // no data needed
        return payload;
    }

    if (payload == NULL){
        printf("User error: Failed to parse command. Please check the syntax and try again.\n");
        goto start;
    }
    payload->op = op_type;
    return payload;
}