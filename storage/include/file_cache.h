#ifndef FILE_CACHE_H
#define FILE_CACHE_H

#include <pthread.h>
#include <stdbool.h>

// A single word in a sentence
typedef struct WordNode {
    char* data;
    struct WordNode* next;
    bool is_punct; // true when token is a sentence delimiter such as '.'
} WordNode;

// A sentence (ending in . ! ?)
typedef struct SentenceNode {
    WordNode* words;
    struct SentenceNode* next;
    pthread_mutex_t sent_lock; // Lock for this specific sentence
    bool ends_with_newline;    // Preserve whether this sentence was followed by a newline on disk
} SentenceNode;

// An open file containing a list of sentences
typedef struct FileNode {
    char filename[1024];
    SentenceNode* sentences;
    struct FileNode* next;
    pthread_mutex_t file_lock; // Protects the sentence list structure
    int ref_count;             // How many clients are viewing/editing
} FileNode;

// Global list of open files
extern FileNode* open_files_head;
extern pthread_mutex_t open_files_lock;

void handle_write_request(int client_sock, char* filename, int sent_idx);

#endif