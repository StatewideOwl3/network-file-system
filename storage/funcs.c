#include "funcs.h"
#include "../shared/all_com.h"
#include "../client/serializing.h"
#include "./include/defs.h"

#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include <unistd.h>     // For read, write, unlink, rename
#include <fcntl.h>      // For open, O_CREAT, O_RDONLY
#include <sys/stat.h>   // For mode constants (S_IRUSR)
#include <errno.h>      // For errno
#include <limits.h>     // For PATH_MAX


// This global pointer will be set by init_funcs() from main.c
static char* storage_dir_g = NULL;

/**
 * Helper function to safely build the full file path.
 * Returns 0 on success, -1 on failure (e.g., path too long).
 */
int build_path(const char* fname, char* out_path, size_t out_len) {
    if (!storage_dir_g) {
        fprintf(stderr, "[ERROR] Storage directory is not initialized!\n");
        return -1;
    }
    
    // snprintf is safer than sprintf
    int len = snprintf(out_path, out_len, "%s/%s", storage_dir_g, fname);
    
    if (len < 0 || (size_t)len >= out_len) {
        fprintf(stderr, "[ERROR] Path construction failed or was truncated for %s\n", fname);
        return -1;
    }
    return 0;
}

/**
 * Call this from main.c
 */
void init_funcs(char* storage_dir) {
    storage_dir_g = storage_dir;
    printf("[LOG] Storage functions initialized with directory: %s\n", storage_dir_g);
}

/**
 * Creates an empty file.
 */
int handle_create(char fname[MAX_FILE_NAME]) {
    char file_path[MY_PATH_MAX];
    if (build_path(fname, file_path, sizeof(file_path)) != 0) {
        return -1;
    }

    // O_EXCL flag ensures this call fails if the file already exists.
    int fd = open(file_path, O_CREAT | O_WRONLY | O_EXCL, S_IRUSR | S_IWUSR);
    
    if (fd == -1) {
        if (errno == EEXIST) {
            fprintf(stderr, "[LOG] File already exists: %s\n", file_path);
        } else {
            perror("[ERROR] handle_create failed");
        }
        return -1; // Failure
    }
    fprintf(stderr, "[DEBUG - SS - funcs.c] Created file successfully: %s\n", file_path);
    close(fd);
    printf("[LOG] Created file: %s\n", file_path);
    return 0; // Success
}

/**
 * Deletes a file and its backup.
 */
int handle_delete(char fname[MAX_FILE_NAME]) {
    char file_path[MY_PATH_MAX];
    if (build_path(fname, file_path, sizeof(file_path)) != 0) {
        return -1;
    }

    // 1. Delete the main file
    if (unlink(file_path) == -1) {
        perror("[ERROR] handle_delete failed");
        return -1; // Failure
    }
    
    // 2. Attempt to delete the backup file (if it exists)
    char backup_path[MY_PATH_MAX + 4];
    snprintf(backup_path, sizeof(backup_path), "%s.bak", file_path);
    unlink(backup_path); // We don't care if this fails (file might not exist)

    printf("[LOG] Deleted file: %s\n", file_path);
    return 0; // Success
}

/**
 * @brief Helper function to copy file contents from src to dst.
 * Returns 0 on success, -1 on failure.
 */
static int copy_file(const char* src_path, const char* dst_path) {
    int src_fd, dst_fd;
    char buffer[4096]; // 4KB chunk size
    ssize_t bytes_read, bytes_written;
    int ret_val = 0; // Assume success

    src_fd = open(src_path, O_RDONLY);
    if (src_fd == -1) {
        perror("[ERROR] copy_file: could not open source");
        return -1;
    }

    // O_TRUNC ensures we overwrite any *old* backup
    dst_fd = open(dst_path, O_WRONLY | O_CREAT | O_TRUNC, S_IRUSR | S_IWUSR);
    if (dst_fd == -1) {
        perror("[ERROR] copy_file: could not open destination");
        close(src_fd);
        return -1;
    }

    while ((bytes_read = read(src_fd, buffer, sizeof(buffer))) > 0) {
        bytes_written = write(dst_fd, buffer, bytes_read);
        if (bytes_written != bytes_read) {
            perror("[ERROR] copy_file: write error");
            ret_val = -1; // Mark as failure
            break;
        }
    }

    if (bytes_read == -1) {
        perror("[ERROR] copy_file: read error");
        ret_val = -1;
    }

    close(src_fd);
    close(dst_fd);
    return ret_val;
}

/**
 * @brief Creates a backup of the current file by COPYING it.
 * This is the CORRECTED function.
 */
int handle_backup_for_undo(char fname[MAX_FILE_NAME]) {
    char file_path[MY_PATH_MAX];
    char backup_path[MY_PATH_MAX + 4];
    
    if (build_path(fname, file_path, sizeof(file_path)) != 0) {
        return -1;
    }
    snprintf(backup_path, sizeof(backup_path), "%s.bak", file_path);

    fprintf(stderr, "[DEBUG - SS - funcs.c] - Creating backup for file: %s to %s\n", file_path, backup_path);
    // Use copy_file, not rename. This leaves file_path intact.
    if (copy_file(file_path, backup_path) == -1) {
         fprintf(stderr, "[ERROR] handle_backup_for_undo failed to copy file.\n");
         return -1;
    }

    printf("[LOG] Created backup: %s\n", backup_path);
    return 0;
}

/**
 * @brief Restores the file from its backup.
 * This function was already correct.
 */
int handle_undo(char fname[MAX_FILE_NAME]) {
    char file_path[MY_PATH_MAX];
    char backup_path[MY_PATH_MAX + 4];
    
    if (build_path(fname, file_path, sizeof(file_path)) != 0) {
        return -1;
    }
    snprintf(backup_path, sizeof(backup_path), "%s.bak", file_path);
    fprintf(stderr, "[DEBUG - SS - funcs.c] - Restoring file from backup: %s to %s\n", backup_path, file_path);

    // rename() is correct here, as it atomically replaces
    // the modified file with the backup.
    if (rename(backup_path, file_path) == -1) {
        perror("[ERROR] handle_undo failed (maybe no backup exists?)");
        return -1;
    }

    printf("[LOG] Restored %s from %s\n", file_path, backup_path);
    return 0; // Success
}

/**
 * Opens a file for reading and returns its file descriptor.
 */
int handle_read_open(char fname[MAX_FILE_NAME]) {
    char file_path[MY_PATH_MAX];
    if (build_path(fname, file_path, sizeof(file_path)) != 0) {
        return -1;
    }

    int fd = open(file_path, O_RDONLY);
    
    if (fd == -1) {
        perror("[ERROR] handle_read_open could not open file");
        return -1;
    }
    
    // The handler is now responsible for closing this fd
    return fd; 
}



// ...existing code...
void ss_file_stats(int ns_socket, char* fname){
    // return a file_stats struct to the NS
    file_stats stats;
    // keep user comment
    strcpy(stats.filename, fname);

    // Initialize all stats to safe defaults in case we fail to inspect the file
    stats.word_count = -1;
    stats.char_count = -1;
    stats.filesize = -1; // "size" here assumes the field is named 'size' in the struct
    char serializer_buffer[SERIALIZER_BUFFER_SIZE];
    // Build full path to the file in the storage directory
    char file_path[MY_PATH_MAX];
    if (build_path(fname, file_path, sizeof(file_path)) != 0) {
        // Can't build path; send back a zeroed/default stats struct
        // NS should check for EMPTY filename back to detect FAILED case!!!
        memset(serializer_buffer, 0, SERIALIZER_BUFFER_SIZE);
        memset(&stats, 0, sizeof(file_stats));
        serialize_file_stats(&stats, serializer_buffer);
        if (send(ns_socket, serializer_buffer, SERIALIZER_BUFFER_SIZE, 0) < 0) {
            fprintf(stderr, "[ERROR] Failed sending serialized file_stats data.\n");
        }
        return;
    }

    // Try to stat the file to obtain the byte size quickly
    struct stat st;
    if (stat(file_path, &st) == 0) {
        // store the file size in bytes (cast to int - adjust type if your struct uses a different type)
        stats.filesize = (int)st.st_size;
    } else {
        // File does not exist or cannot be stat'd; still try to read to compute words/chars if possible
        stats.filesize = -1;
    }

    // Open the file and compute word and character counts.
    // Word count: count sequences of non-whitespace chars separated by isspace()
    // Char count: count all bytes read (we use this for 'chars' field)
    int fd = open(file_path, O_RDONLY);
    if (fd != -1) {
        ssize_t bytes_read;
        char buffer[4096];
        long words = 0;
        long chars = 0;
        bool in_word = false;

        while ((bytes_read = read(fd, buffer, sizeof(buffer))) > 0) {
            for (ssize_t i = 0; i < bytes_read; i++) {
                unsigned char c = (unsigned char)buffer[i];
                chars++;

                if (isspace(c)) {
                    in_word = false;
                } else {
                    if (!in_word) {
                        words++;
                        in_word = true;
                    }
                }
            }
        }

        if (bytes_read < 0) {
            perror("[ERROR] ss_file_stats: read error");
        }

        // Close file descriptor once done
        close(fd);

        // Populate stats fields
        stats.word_count = (int)words;
        stats.char_count = (int)chars;
        // Note: stats.size already set from stat(); could also use 'chars' as bytes if you prefer.
        if (stats.filesize == -1){
            // stat failed earlier, use chars as filesize
            stats.filesize = (int)chars;
        }
        // send successful stats
        fprintf(stderr, "[DEBUG - SS - funcs.c] - Sending File stats for %s: size=%d, words=%d, chars=%d to NS\n", fname, stats.filesize, stats.word_count, stats.char_count);
        memset(serializer_buffer, 0, SERIALIZER_BUFFER_SIZE);
        serialize_file_stats(&stats, serializer_buffer);
        if (send(ns_socket, serializer_buffer, SERIALIZER_BUFFER_SIZE, 0) < 0) {
            fprintf(stderr, "[ERROR] Failed sending serialized file_stats data.\n");
        }
        return;
    } else {
        // If file can't be opened, leave words/chars at 0; optionally log.
        // perror won't always be desirable; log concise message
        fprintf(stderr, "[LOG] ss_file_stats: could not open %s for reading; errno=%d\n", file_path, errno);
    }

    // Serialize this file_stats struct and send to NS as A FAILURE indication
    memset(serializer_buffer, 0, SERIALIZER_BUFFER_SIZE);
    memset(&stats, 0, sizeof(file_stats)); // zero out to indicate failure
    serialize_file_stats(&stats, serializer_buffer);
    if (send(ns_socket, serializer_buffer, SERIALIZER_BUFFER_SIZE, 0) < 0) {
        fprintf(stderr, "[ERROR] Failed sending serialized file_stats data.\n");
    }
    return;
}


void handle_execute(char* filename, int ns_socket){
    int fd = handle_read_open(filename);
    if (fd < 0) {
        char* msg = "Read failed (file not found?).";
        send_response(ns_socket, FAILURE, msg, (uint32_t)strlen(msg));
        return;
    }
 
    char chunk_buffer[MAX_RETURN_DATA];
    ssize_t bytes_read;
    int error_flag = 0;

    while ((bytes_read = read(fd, chunk_buffer, MAX_RETURN_DATA)) > 0) {
        // Send data chunk
        send_response(ns_socket, SUCCESS, chunk_buffer, (uint32_t)bytes_read);
    }

    if (bytes_read < 0) {
        // Error during file read
        perror("[ERROR] File read error during chunking");
        char* msg = "File read error.";
        send_response(ns_socket, FAILURE, msg, (uint32_t)strlen(msg));
        error_flag = 1;
    }
                
    close(fd);

    if (!error_flag) {
        // Send the "STOP" packet (Success, len 0)
        fprintf(stdout, "[LOG] Finished sending file %s\n", filename);
        send_response(ns_socket, SUCCESS, "", 0);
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
