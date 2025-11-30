// contains all the struct defs to call functions of storage server
#ifndef STORAGE_API_H
#define STORAGE_API_H

// defining macros necessary here for now, need to combine them later maybe
#define MAX_FILE_NAME 1024

// enum to identify incoming command
typedef enum Storage_op{
    SS_WRITE,
    SS_READ,
    SS_STREAM,
    SS_CREATE,
    SS_DELETE,
    SS_EXECUTE,
    SS_UNDO,
    SS_FILE_STATS,
} Storage_op;

// common args for all commands except write
typedef struct gen_args{
    Storage_op op; // expected to be sent in network format (htonl())
    char fname[MAX_FILE_NAME];
} gen_args;


// TODO, implement write args

#endif