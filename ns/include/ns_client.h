#ifndef NS_CLIENT_H
#define NS_CLIENT_H

#define MAX_BACKLOG 100
#define MAX_CLIENTS 50
#define MAX_USERNAME 50

#include <stdio.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <pthread.h>
#include <semaphore.h>
#include <netinet/in.h> // for sockaddr_in
#include <unistd.h> // for close

typedef struct{
    int fd; // new socket fd generated when accept()ing client connection
    struct sockaddr_storage* client_addr;
} client_thread_args;

#endif