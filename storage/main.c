#include <stdio.h>
#include <stdbool.h>
#include <sys/socket.h> // socket functionality
#include <netinet/in.h> // internet domain sockets
#include <sys/select.h> // synchronous I/O multiplexing
#include <sys/time.h> // timeval struct
#include <semaphore.h> // for concurrency
#include <pthread.h> // for threads

// program-defined headers
#include "defs.h"
#include "util.h"
#include "handlers.h" 
#include "funcs.h"

// arbitray (no reason), change if necessary, maybe have to merge them
// in a common file
#define MAX_LISTEN_QUEUE 32

// util macros
#define MAX(X, Y) (((X) > (Y)) ? (X) : (Y))


int ns_socket, client_socket;

int main(int argc, char* argv[]){
    // initialize all the threads to be used
    pthread_t processing_thread;

    // check if client port is provided
    if(argc < 5){
        fprintf(stderr, "[ERROR] usage ./storage <nameserver-ip> <nameserver-port> <port-for-client> <directory-of-storage>\n");
        exit(1);
    }
    int ns_port = atoi(argv[2]);
    int port_for_client = atoi(argv[3]);
    char* storage_dir = argv[4]; // globalized in defs.h

    // Initialize your file functions
    init_funcs(storage_dir);

    // initialize address structs
    struct sockaddr_in serv_addr, my_addr;
    memset(&serv_addr, 0, sizeof(serv_addr));
    if (inet_pton(AF_INET, argv[1], &serv_addr.sin_addr) != 1){
        fprintf(stderr, "[ERROR] failed to convert ip from presentation to network form\n");
        exit(1);
    }
    serv_addr.sin_family = AF_INET;
    serv_addr.sin_port = htons(ns_port);

    my_addr.sin_addr.s_addr = INADDR_ANY;
    my_addr.sin_family = AF_INET;
    my_addr.sin_port = htons(port_for_client);

    

    // create sockets (ipv4 address family, stream(tcp), 0(auto))
    ns_socket = socket(AF_INET, SOCK_STREAM, 0);
    client_socket = socket(AF_INET, SOCK_STREAM, 0);

    // connect to the nameserver
    fprintf(stdout, "[LOG] connecting to the name server\n");
    if(connect(ns_socket, (const struct sockaddr*) &serv_addr, sizeof(serv_addr)) != 0){
        fprintf(stderr, "[ERROR] couldn't connect to the name server\n");
        exit(1);
    }

    // TELL NS IT IS A SS THAT CONNECTED TO IT:
    char whoami[] = "SS_INIT";
    send(ns_socket, whoami, sizeof(whoami), 0);

    // scan the directory and send all the metadata
    if(send_meta(ns_socket, argv[4], port_for_client) == -1){
        fprintf(stderr, "[ERROR] couldn't send meta-data to the nameserver\n");
        exit(1);
    }

    // bind client_socket to port
    fprintf(stdout, "[LOG] binding port-for-client to socket\n");
    if(bind(client_socket, (const struct sockaddr*) &my_addr, sizeof(my_addr)) != 0){
        fprintf(stderr, "[ERROR] couldn't bind socket with port\n");
        exit(1);
    }

    // listen for clients
    fprintf(stdout, "[LOG] listening for clients\n");
    if(listen(client_socket, MAX_LISTEN_QUEUE) != 0){
        fprintf(stderr, "[ERROR] couldn't listen for new connections\n");
        exit(1);
    }
    
    struct sockaddr_storage clientAddrStorage;
    socklen_t addr_size = sizeof(clientAddrStorage);



    // main loop
    while(true){
        // initialize fd set for select
        fd_set fds;
        FD_ZERO(&fds);
        FD_SET(client_socket, &fds);
        int max_fd = client_socket;
        if(ns_socket >= 0){
            FD_SET(ns_socket, &fds);
            max_fd = MAX(max_fd, ns_socket);
        }

        // initialize timeval struct for select
        struct timeval tv;
        tv.tv_sec = 1;
        tv.tv_usec = 0;

        // wait for either of both of the sockets to get readable
        int ready = select(max_fd+1, &fds, NULL, NULL, &tv);
        if(ready <= 0){
            continue;
        }

        // check if new packet from the nameserver
        if(ns_socket >= 0 && FD_ISSET(ns_socket, &fds)){
            handler_args* ns_args = malloc(sizeof(handler_args)); 
            ns_args->socket = ns_socket;
            pthread_create(&processing_thread, NULL, &handle_ns_request, ns_args);
        }

        // check if a client is trying to connect
        if(FD_ISSET(client_socket, &fds)){
            int newSocket = accept(client_socket, (struct sockaddr *)&clientAddrStorage, &addr_size);
            if (newSocket < 0){
                perror("[ERROR] accept failed");
            } 
            else {
                handler_args* argp = malloc(sizeof(handler_args));
                argp->socket = newSocket;
                pthread_create(&processing_thread, NULL, &handle_client_request, argp);
            }
        }
    }

    return 0;
}