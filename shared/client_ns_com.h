#ifndef CLIENT_NS_COM_H
#define CLIENT_NS_COM_H

#include "../lib/macros.h"
#include "../lib/shared.h"

typedef enum{
    VIEW,
    READ,
    CREATE,
    WRITE,
    UNDO,
    INFO,
    DELETE,
    STREAM,
    LIST,
    ADDACCESS,
    REMACCESS,
    EXEC,
    EXIT
} OP;

typedef struct{
    OP op;
    char data[MAX_CLIENT_DATA];
} client_op;

typedef struct client_registration_data{
    char username[USERNAME_SIZE];
    int ss_port; // port client is going to bind socket to for SS communication
    // int ns_port; // port client is going to bind socket to for NS communication
}client_ns_registration_data_t;


typedef struct ss_registration_data{
    int ss_id;
    int port_for_client;
    int file_count;
    char filenames[MAX_FILES][MAX_FILENAME];
} ss_registration_data;




#endif