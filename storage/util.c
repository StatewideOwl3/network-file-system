#include "util.h"

#include <stdio.h>      // for file operations (fopen, fgets, fclose) and snprintf, perror
#include <stdlib.h>     // for atoi
#include <string.h>     // for string functions (not strictly needed by snprintf)
#include <unistd.h>     // for file access (not directly used, but related)
#include <sys/socket.h> // for send()
#include <netinet/in.h> // for htonl()
#include <dirent.h>     // for directory scanning (opendir, readdir, closedir)
#include <stdint.h>     // for uint16_t, int32_t

// program-defined header file
#include "macros.h"
#include "../client/serializing.h"

#define MAX_PATH_LEN 4096

// finds a available thread for the main thread to use
int find_available_thread(sem_t* thread_available, sem_t* thread_bitmap_lock, int* thread_bitmap){
    // wait for a thread to be available
    sem_wait(thread_available);
    // acquire the lock for the bitmap
    sem_wait(thread_bitmap_lock);
    int available_thread = -1;
    // find a available thread
    for(int i=0; i<MAX_THREADS; i++){
        if(thread_bitmap[i] == 0){
            available_thread = i;
            thread_bitmap[i] = 1;
            break;
        }
    }
    // release the lock for the bitmap
    sem_post(thread_bitmap_lock);
    return available_thread;
}


/**
 * @brief Registers a storage server with a nameserver.
 */
int send_meta(int sock_fd, char* storage_dir, int16_t port) {
    char meta_path[MAX_PATH_LEN];
    FILE* meta_file = NULL;
    DIR* dir = NULL;
    struct dirent* entry;
    
    char** filenames = NULL;
    int32_t file_count = 0;
    int32_t id = -1; // Default to -1 (unknown ID)
    int ret_status = -1; // Default to failure

    // --- 1. Construct .meta file path ---
    snprintf(meta_path, sizeof(meta_path), "%s/.meta", storage_dir);

    // --- 2. Try to read existing ID from .meta ---
    meta_file = fopen(meta_path, "r");
    if (meta_file != NULL) {
        char line[32];
        if (fgets(line, sizeof(line), meta_file)) {
            id = (int32_t)atoi(line);
        }
        fclose(meta_file);
        meta_file = NULL; // Reset for later
    } else {
        // This isn't an error, it's expected on first run
        fprintf(stdout, "[LOG] No existing .meta file found. Will request new ID.\n");
    }

    // --- 3. Parse client-facing port ---
    if (port == 0) {
        // Your existing warning log is correct
        fprintf(stderr, "[WARNING] Invalid or '0' port provided: %d\n", port);
    }

    // --- 4. Scan directory (Pass 1: Count files) ---
    dir = opendir(storage_dir);
    if (dir == NULL) {
        fprintf(stderr, "[ERROR] Error opening storage directory '%s': ", storage_dir);
        perror(""); // Prints the system error (e.g., "No such file or directory")
        goto cleanup; 
    }

    while ((entry = readdir(dir)) != NULL) {
        if (strcmp(entry->d_name, ".") == 0 || 
            strcmp(entry->d_name, "..") == 0 ||
            strcmp(entry->d_name, ".meta") == 0) {
            continue;
        }
        file_count++;
    }
    closedir(dir);
    dir = NULL; 

    // --- 5. Scan directory (Pass 2: Store filenames) ---
    if (file_count > 0) {
        filenames = malloc(file_count * sizeof(char*));
        if (filenames == NULL) {
            fprintf(stderr, "[ERROR] Error allocating memory for filenames: ");
            perror("");
            goto cleanup;
        }
        memset(filenames, 0, file_count * sizeof(char*));

        dir = opendir(storage_dir);
        if (dir == NULL) {
            fprintf(stderr, "[ERROR] Error re-opening storage directory '%s': ", storage_dir);
            perror("");
            goto cleanup;
        }

        int i = 0;
        while ((entry = readdir(dir)) != NULL) {
            if (strcmp(entry->d_name, ".") == 0 || 
                strcmp(entry->d_name, "..") == 0 ||
                strcmp(entry->d_name, ".meta") == 0) {
                continue;
            }
            
            if (i < file_count) {
                filenames[i] = strdup(entry->d_name);
                if (filenames[i] == NULL) {
                    fprintf(stderr, "[ERROR] Error duplicating filename: ");
                    perror("");
                    goto cleanup; 
                }
                i++;
            }
        }
        closedir(dir);
        dir = NULL;
    }

    // --- 6. Send all data to nameserver ---

    ss_registration_data reg_data;
    memset(&reg_data, 0, sizeof(ss_registration_data));
    reg_data.ss_id = id;
    reg_data.port_for_client = port;
    reg_data.file_count = file_count; // convert from host to network while serializing
    for (int32_t i = 0; i < file_count; i++) {
        strncpy(reg_data.filenames[i], filenames[i], MAX_FILENAME - 1);
        reg_data.filenames[i][MAX_FILENAME - 1] = '\0'; // Ensure null termination
        // since we memset struct to 0, it should be null terminated if string is short too?
    }
    char serializer_buffer[SERIALIZER_BUFFER_SIZE];
    serialize_ss_registration_data(&reg_data, serializer_buffer);
    if (send(sock_fd, serializer_buffer, SERIALIZER_BUFFER_SIZE, 0) < 0) {
        fprintf(stderr, "[ERROR] Failed sending serialized registration data.\n");
        goto cleanup;
    }

    fprintf(stdout, "[LOG] Sent registration data: ID=%d, Port=%u, Files=%d\n", id, port, file_count);
    // WHAT SHOULD NS DO NOW WITH THIS DATA???

    // --- 7. Receive assigned ID from nameserver ---
    int32_t received_net_id;
    ssize_t bytes_recv = recv(sock_fd, &received_net_id, sizeof(received_net_id), MSG_WAITALL);

    if (bytes_recv == 0) {
        fprintf(stderr, "[ERROR] Nameserver closed connection prematurely.\n");
        goto cleanup;
    }
    if (bytes_recv < 0) {
        fprintf(stderr, "[ERROR] Error receiving new ID: ");
        perror("");
        goto cleanup;
    }
    if (bytes_recv != sizeof(received_net_id)) {
         fprintf(stderr, "[ERROR] Did not receive full ID. Expected %zu bytes, got %zd\n",
                 sizeof(received_net_id), bytes_recv);
        goto cleanup;
    }

    int32_t new_id = ntohl(received_net_id);

    // --- 8. Write the new/confirmed ID to .meta ---
    if (new_id != id) {
        fprintf(stdout, "[LOG] Nameserver assigned new ID: %d (was %d)\n", new_id, id);
    } else {
        fprintf(stdout, "[LOG] Nameserver confirmed ID: %d\n", new_id);
    }

    meta_file = fopen(meta_path, "w");
    if (meta_file == NULL) {
        fprintf(stderr, "[CRITICAL] Error opening .meta file for writing: ");
        perror("");
        // Per your comment, we continue anyway, marking success
    } else {
        fprintf(meta_file, "%d\n", new_id);
        fclose(meta_file);
        meta_file = NULL;
    }

    // If we got this far, it's a success
    ret_status = 0; 


// --- Cleanup ---
cleanup:
    // Free file list memory
    if (filenames != NULL) {
        for (int32_t i = 0; i < file_count; i++) {
            if (filenames[i] != NULL) {
                free(filenames[i]); // Free each string
            }
        }
        free(filenames); // Free the array itself
    }
    
    // Close any lingering file/dir handles
    if (meta_file != NULL) {
        fclose(meta_file);
    }
    if (dir != NULL) {
        closedir(dir);
    }

    return ret_status; // 0 on success, -1 on failure
}

/**
 * @brief Sends a response packet (data or message) to a socket.
 *
 * This function creates a 4096-byte buffer, as expected by
 * the client's `deserialize_dish` function.
 * It serializes the dish components into this buffer at the
 * correct offsets.
 */
void send_response(int sock_fd, Status sc, const char* data, uint32_t len) {
    // We must use the full serializer buffer size
    char serializer_buffer[SERIALIZER_BUFFER_SIZE];
    
    // Zero out the buffer to ensure no garbage data
    memset(serializer_buffer, 0, SERIALIZER_BUFFER_SIZE);
    
    // 1. Check for data overflow
    if (len > MAX_RETURN_DATA) {
        fprintf(stderr, "[WARN] Truncating response data from %u to %d bytes\n", 
                len, MAX_RETURN_DATA);
        len = MAX_RETURN_DATA;
    }

    // 2. Prepare network-order fields
    uint32_t net_sc = htonl(sc);
    uint32_t net_len = htonl(len);

    // 3. Serialize into the buffer in the *exact* order
    //    expected by the client: sc, data, len
    //   
    
    int offset = 0;
    
    // Add status code
    memcpy(serializer_buffer + offset, &net_sc, sizeof(uint32_t));
    offset += sizeof(uint32_t);
    
    // Add the data payload
    if (data != NULL && len > 0) {
        memcpy(serializer_buffer + offset, data, len);
    }
    // *Crucially*, we advance the offset by the *full* data block size
    offset += MAX_RETURN_DATA; 
    
    // Add the length
    memcpy(serializer_buffer + offset, &net_len, sizeof(uint32_t));
    offset += sizeof(uint32_t);


    // 4. Send the full buffer
    if (send(sock_fd, serializer_buffer, SERIALIZER_BUFFER_SIZE, 0) < 0) {
        fprintf(stderr, "[ERROR] Failed sending response dish.\n");
    }
    fprintf(stdout, "[LOG] Sent response: Status=%d, Length=%u bytes\n", sc, len);
}