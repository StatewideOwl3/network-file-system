#ifndef SHARED_H
#define SHARED_H

// Basic libraries
#include <stdio.h>
#include <stdlib.h>
#include <string.h>


#include <unistd.h>


// Networking / Socket libraries
#include <sys/socket.h> // socket programming
#include <sys/types.h>
#include <netinet/in.h> // internet address family (for sockaddr_in, ...)   
#include <arpa/inet.h> // converting IPs and byte orders
#include <netdb.h> // DNS lookup related functions
#include <fcntl.h> // file control options - can set sockets to non blocking etc...


// Threading libraries
#include <pthread.h>
#include <semaphore.h>

#endif