// contains definitions of structs required in the program
#include "../../lib/macros.h"
#include <semaphore.h>
#ifndef DEFS_H
#define DEFS_H

typedef struct handler_args{
    int socket;
} handler_args;



extern int ns_socket, client_socket;


#endif