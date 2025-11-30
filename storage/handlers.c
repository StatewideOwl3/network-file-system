#include "handlers.h"

#include <stdio.h>
#include <sys/socket.h> // for socket functionality
#include <arpa/inet.h> // for converting between network and host byte orders
#include <unistd.h>     // For read(), usleep()
#include <ctype.h>      // For isspace()
#include <pthread.h>    // For pthread_detach and mutex

// program-defined headers
#include "defs.h"
#include "storage_api.h"
#include "funcs.h"             // Include funcs.h
#include "util.h"              // Include util.h for send_reply
#include "all_com.h"            // Include all_com.h for SUCCESS/FAILURE
#include "file_cache.h"

#include "../../client/serializing.h" // for deserialize_gen_args

extern int ns_socket;

static pthread_mutex_t ns_socket_lock = PTHREAD_MUTEX_INITIALIZER;

static void mark_ns_disconnected(void){
    pthread_mutex_lock(&ns_socket_lock);
    if(ns_socket >= 0){
        close(ns_socket);
        ns_socket = -1;
    }
    pthread_mutex_unlock(&ns_socket_lock);
}

// arbitray (no reason), change if necessary, maybe have to merge them
// in a common file
#define MAX_BUFFER_SIZE 1024

// handles ns requests
void* handle_ns_request(void* arg){
    pthread_detach(pthread_self());
    handler_args* h_args = (handler_args*)arg;
    gen_args args;
    const char* msg;
    
    // Receive the generic arguments structure
    char serializer_buffer[SERIALIZER_BUFFER_SIZE];
    memset(serializer_buffer, 0, SERIALIZER_BUFFER_SIZE);
    
    ssize_t bytes_recv = recv(h_args->socket, serializer_buffer, SERIALIZER_BUFFER_SIZE, MSG_WAITALL);
    if(bytes_recv <= 0){ // might fuck it up
        fprintf(stderr, "[ERROR - TID %ld] couldn't recv info from the nameserver or NS disconnected\n", (long)pthread_self());
        mark_ns_disconnected();
        free(h_args);
        return NULL;
    }
    deserialize_gen_args(serializer_buffer, &args);
    
    // execute correct function based on op;
    switch(args.op) {
        case SS_CREATE:
            fprintf(stdout, "[DEBUG - SS - handlers.c] handling SS_CREATE from NS for file %s\n", args.fname);
            if (handle_create(args.fname) == 0) {
                msg = "File created.";
                send_response(h_args->socket, SUCCESS, msg, (uint32_t)strlen(msg));
            } else {
                msg = "File creation failed (e.g., file exists).";
                send_response(h_args->socket, FAILURE, msg, (uint32_t)strlen(msg));
            }
            break;
            
        case SS_DELETE:
            fprintf(stdout, "[DEBUG - SS - handlers.c] handling SS_DELETE from NS for file %s\n", args.fname);
            if (handle_delete(args.fname) == 0) {
                msg = "File deleted.";
                send_response(h_args->socket, SUCCESS, msg, (uint32_t)strlen(msg));
            } else {
                msg = "File deletion failed (e.g., file not found).";
                send_response(h_args->socket, FAILURE, msg, (uint32_t)strlen(msg));
            }
            break;

        case SS_UNDO:
            fprintf(stdout, "[DEBUG - SS - handlers.c] handling SS_UNDO from NS for file %s\n", args.fname);
            if (handle_undo(args.fname) == 0) {
                msg = "Undo successful.";
                send_response(h_args->socket, SUCCESS, msg, (uint32_t)strlen(msg));
            } else {
                msg = "Undo failed (e.g., no backup exists).";
                send_response(h_args->socket, FAILURE, msg, (uint32_t)strlen(msg));
            }
            break;

        case SS_EXECUTE:
            fprintf(stdout, "[DEBUG - SS - handlers.c] handling SS_EXECUTE from NS for file %s\n", args.fname);
            // The spec says EXEC is handled by the Name Server
            // send contents of below file to NS
            // TO DO
            handle_execute(args.fname, h_args->socket);
            break;

        case SS_WRITE:
            // This would be for NS-initiated writes (e.g., file replication)
            // Stubbed for now.
            msg = "NS-initiated WRITE not implemented.";
            send_response(h_args->socket, FAILURE, msg, (uint32_t)strlen(msg));
            break;

        case SS_READ:
        case SS_STREAM:
            // These are client-direct operations, NS should not ask for them.
            msg = "READ/STREAM are client-direct ops, not NS ops.";
            send_response(h_args->socket, FAILURE, msg, (uint32_t)strlen(msg));
            break;
        
        case SS_FILE_STATS:{
            fprintf(stdout, "[DEBUG - SS - handlers.c] handling SS_FILE_STATS from NS for file %s\n", args.fname);
            // function will sendback file stats struct to the NS
            ss_file_stats(h_args->socket, args.fname);
            break;
        }
        default:
            fprintf(stderr, "[ERROR] Unknown NS operation: %d\n", args.op);
            msg = "Unknown operation.";
            send_response(h_args->socket, FAILURE, msg, (uint32_t)strlen(msg));
            break;
    }
    // free bitmap thread
    free(h_args);
    return NULL;
}

// handles client requests
void* handle_client_request(void* arg){
    pthread_detach(pthread_self());
    fprintf(stdout, "[DEBUG - SS - handlers.c] handling a request from the client\n");
    handler_args* h_args = (handler_args*)arg;
    gen_args args;
    const char* msg;

    // Receive the generic arguments structure
    char serializer_buffer[SERIALIZER_BUFFER_SIZE] = {0};
    ssize_t bytes_recv = recv(h_args->socket, serializer_buffer, SERIALIZER_BUFFER_SIZE, MSG_WAITALL);
    fprintf(stdout, "[DEBUG - SS - handlers.c] received %zd bytes from client\n", bytes_recv);
    if(bytes_recv <= 0){
        fprintf(stderr, "[DEBUG - SS - handlers.c] couldn't recv info from the client or client disconnected\n");
        perror("[DEBUG - SS - handlers.c] recv error");
        // Close the socket and free the handler args
        close(h_args->socket);
        free(h_args);
        return NULL;
    }

    deserialize_gen_args(serializer_buffer, &args);
    Storage_op op = args.op; // already in host order

    // execute correct function based on op;
    switch(op) {
        case SS_READ:
            { 
                int fd = handle_read_open(args.fname);
                if (fd < 0) {
                    msg = "Read failed (file not found?).";
                    send_response(h_args->socket, FAILURE, msg, (uint32_t)strlen(msg));
                    break;
                }
                
                char chunk_buffer[MAX_RETURN_DATA];
                ssize_t bytes_read;
                int error_flag = 0;

                while ((bytes_read = read(fd, chunk_buffer, MAX_RETURN_DATA)) > 0) {
                    // Send data chunk
                    send_response(h_args->socket, SUCCESS, chunk_buffer, (uint32_t)bytes_read);
                }

                if (bytes_read < 0) {
                    // Error during file read
                    perror("[ERROR] File read error during chunking");
                    msg = "File read error.";
                    send_response(h_args->socket, FAILURE, msg, (uint32_t)strlen(msg));
                    error_flag = 1;
                }
                
                close(fd);

                if (!error_flag) {
                    // Send the "STOP" packet (Success, len 0)
                    fprintf(stdout, "[LOG] Finished sending file %s\n", args.fname);
                    send_response(h_args->socket, SUCCESS, "", 0);

                    // send a success dish to NS to indicate successful read completion
                    dish success_dish;
                    success_dish.sc = SUCCESS;
                    success_dish.len = 0;
                    success_dish.data[0] = '\0';
                    char serializer_buffer[SERIALIZER_BUFFER_SIZE];
                    memset(serializer_buffer, 0, SERIALIZER_BUFFER_SIZE);
                    serialize_dish(&success_dish, serializer_buffer);
                    send(ns_socket, serializer_buffer, SERIALIZER_BUFFER_SIZE, 0);
                }
            }
            break;
        case SS_STREAM:
            {
                int fd = handle_read_open(args.fname);
                if (fd < 0) {
                    msg = "Stream failed (file not found?).";
                    send_response(h_args->socket, FAILURE, msg, (uint32_t)strlen(msg));
                    break;
                }

                char word_buffer[MAX_RETURN_DATA]; // Buffer to build one word
                int word_len = 0;
                char read_char; // Read one char at a time
                ssize_t read_status;
                int error_flag = 0;
                
                fprintf(stdout, "[LOG] Streaming %s...\n", args.fname);

                while ((read_status = read(fd, &read_char, 1)) == 1) {
                    if (isspace((unsigned char)read_char)) {
                        // End of a word
                        if (word_len > 0) {
                            send_response(h_args->socket, SUCCESS, word_buffer, (uint32_t)word_len);
                            usleep(100000); // 0.1 second delay
                            word_len = 0; // Reset for next word
                        }
                        // Send the whitespace char itself
                        send_response(h_args->socket, SUCCESS, &read_char, 1);
                        usleep(100000); // 0.1 second delay
                    } else {
                        // Add char to the word
                        if (word_len < MAX_RETURN_DATA - 1) {
                            word_buffer[word_len++] = read_char;
                        } else {
                            // Word is too long, send it as-is
                            send_response(h_args->socket, SUCCESS, word_buffer, (uint32_t)word_len);
                            usleep(100000); // 0.1 second delay
                            word_len = 0;
                            word_buffer[word_len++] = read_char; // Start new word
                        }
                    }
                }

                // Send the last word if file ends without whitespace
                if (word_len > 0) {
                    send_response(h_args->socket, SUCCESS, word_buffer, (uint32_t)word_len);
                    usleep(100000);
                }

                if (read_status < 0) {
                    perror("[ERROR] File read error during stream");
                    msg = "File read error.";
                    send_response(h_args->socket, FAILURE, msg, (uint32_t)strlen(msg));
                    error_flag = 1;
                }
                
                close(fd);

                if (!error_flag) {
                    // Send STOP packet
                    send_response(h_args->socket, SUCCESS, "", 0);

                    // send a success dish to NS to indicate successful read completion
                    dish success_dish;
                    success_dish.sc = SUCCESS;
                    success_dish.len = 0;
                    success_dish.data[0] = '\0';
                    char serializer_buffer[SERIALIZER_BUFFER_SIZE];
                    memset(serializer_buffer, 0, SERIALIZER_BUFFER_SIZE);
                    serialize_dish(&success_dish, serializer_buffer);
                    send(ns_socket, serializer_buffer, SERIALIZER_BUFFER_SIZE, 0);
                }
            }
            break;
        case SS_WRITE: {
            // args.fname currently holds "filename\0sent_idx" string
            char real_fname[MAX_FILE_NAME];
            char real_sent_idx[20];
            int sent_idx = -1;
            int cursor = 0;
            sscanf(args.fname, "%s", real_fname);
            cursor += strlen(real_fname) + 1;
            sscanf(args.fname + cursor, "%s", real_sent_idx);
            sent_idx = atoi(real_sent_idx);
            // Parse the string
            // Format matches the client's sprintf(op->data, "%s %d", ...)
            if(handle_backup_for_undo(real_fname) != 0){
                dish err_data;
                err_data.sc = FAILURE;
                sprintf(err_data.data, "Failed to create backup for undo before write on file %s\n", real_fname);
                err_data.len = strlen(err_data.data);
                char serializer_buffer[SERIALIZER_BUFFER_SIZE];
                serialize_dish(&err_data, serializer_buffer);
                send(h_args->socket, serializer_buffer, SERIALIZER_BUFFER_SIZE, 0);
                break;
            }
            if (strlen(real_fname) > 0 && sent_idx >= 0) {
                printf("[LOG] Write request for file: %s, index: %d\n", real_fname, sent_idx);
                handle_write_request(h_args->socket, real_fname, sent_idx);
            } else {
                fprintf(stderr, "[ERROR] Invalid WRITE packet format: %s %s %d %d", args.fname, real_fname, sent_idx, cursor);
            }
            break;
        }
        case SS_CREATE:
        case SS_DELETE:
        case SS_UNDO:
        case SS_EXECUTE:
            // Client should not send these ops directly to SS.
            msg = "Operation forbidden. Must be requested via Name Server.";
            send_response(h_args->socket, FAILURE, msg, (uint32_t)strlen(msg));
            break;
            
        default:
            fprintf(stderr, "[ERROR] Unknown client operation: %d\n", op);
            msg = "Unknown operation.";
            send_response(h_args->socket, FAILURE, msg, (uint32_t)strlen(msg));
            break;
    }
    // free bitmap thread
    close(h_args->socket);
    free(h_args);   
    return NULL;
}