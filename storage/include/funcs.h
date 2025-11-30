#ifndef FUNCS_H
#define FUNCS_H

#include "storage_api.h"
#include "../../lib/macros.h"
#include "../../lib/shared.h"

// Use a fallback if PATH_MAX isn't defined
#ifndef MY_PATH_MAX
#define MY_PATH_MAX 4096
#endif

/* * Call this function once from main.c to set the storage directory path.
 */
void init_funcs(char* storage_dir);

/* --- Functions for Name Server (NS) requests --- */

/* * Creates a new, empty file.
 * Returns 0 on success, -1 on failure (e.g., file exists).
 */
int handle_create(char fname[MAX_FILE_NAME]);

/*
 * Deletes a file and its backup.
 * Returns 0 on success, -1 on failure (e.g., file not found).
 */
int handle_delete(char fname[MAX_FILE_NAME]);

/*
 * Creates a .bak file for the UNDO operation. 
 * This should be called by your WRITE handler *before* writing changes.
 * Returns 0 on success, -1 on failure.
 */
int handle_backup_for_undo(char fname[MAX_FILE_NAME]);

/*
 * Reverts the file to its last backup.
 * Returns 0 on success, -1 on failure (e.g., no backup).
 */
int handle_undo(char fname[MAX_FILE_NAME]);

/* --- Functions for Client requests --- */

/**
 * @brief Opens a file for reading and returns its file descriptor.
 *
 * @param fname The name of the file to open.
 * @return The file descriptor on success, or -1 on failure (e.g., DNE).
 */
int handle_read_open(char fname[MAX_FILE_NAME]);

void ss_file_stats(int ns_socket, char* fname);

void handle_execute(char* filename, int ns_socketfd);

int build_path(const char* fname, char* out_path, size_t out_len);

#endif