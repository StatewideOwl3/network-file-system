// contains general utils for the program

#ifndef UTIL_H
#define UTIL_H

#include <semaphore.h>
#include <stdint.h> // for uint32_t
#include "../../shared/all_com.h" // shared types like dish
#include "../../shared/client_ns_com.h" // for ss_registration_data

#define MAX_THREADS 256

// finds a available thread for the main thread to use
int find_available_thread(sem_t* thread_available, sem_t* thread_bitmap_lock, int* thread_bitmap);

// gets the meta-data of the storage directory and sends it to the nameserver
int send_meta(int sock_fd, char* storage_dir, int16_t port);

/**
 * @brief Sends a response packet (data or message) to a socket.
 *
 * This function serializes a dish struct into a fixed-size buffer
 * (as expected by the client) and sends it.
 *
 * @param sock_fd The socket to send the reply to.
 * @param sc The status code (SUCCESS or FAILURE).
 * @param data A pointer to the data buffer to send.
 * @param len The length of the data in the buffer.
 */
void send_response(int sock_fd, Status sc, const char* data, uint32_t len);


#endif