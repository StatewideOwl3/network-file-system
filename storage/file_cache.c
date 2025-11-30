#include "funcs.h"
#include "./include/defs.h"
#include "../shared/all_com.h"
#include "../client/serializing.h"

#include "file_cache.h" // Assuming structs are here
#include "storage_api.h"
#include "util.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <ctype.h>

// Global head (define this in main.c usually)
FileNode* open_files_head = NULL;
pthread_mutex_t open_files_lock = PTHREAD_MUTEX_INITIALIZER;

static bool is_sentence_delimiter(int ch) {
    return ch == '.' || ch == '!' || ch == '?';
}

static bool should_split_after_delimiter_int(int next_ch) {
    return next_ch == EOF || next_ch == '\0' || isspace((unsigned char)next_ch);
}

static WordNode** append_token(WordNode** slot, const char* text, bool is_punct) {
    if (!slot || !text) return slot;
    WordNode* wn = calloc(1, sizeof(WordNode));
    wn->data = strdup(text);
    wn->is_punct = is_punct;
    wn->next = NULL;
    *slot = wn;
    return &wn->next;
}

static WordNode** flush_pending_word(char* buffer, int* buf_idx, WordNode** cursor) {
    if (!buffer || !buf_idx || !cursor) return cursor;
    if (*buf_idx == 0) return cursor;
    buffer[*buf_idx] = '\0';
    cursor = append_token(cursor, buffer, false);
    *buf_idx = 0;
    return cursor;
}

// Helper: Creates a new initialized sentence
SentenceNode* create_sentence() {
    SentenceNode* s = calloc(1, sizeof(SentenceNode));
    pthread_mutex_init(&s->sent_lock, NULL);
    s->ends_with_newline = false;
    return s;
}

FileNode* load_file_from_disk(char* fname) {
    char filepath[2048];
    snprintf(filepath, 2048, "./%s", fname); // Ensure path is correct relative to storage cwd

    FILE* fp = fopen(filepath, "r");
    if (!fp) return NULL; // File doesn't exist

    FileNode* fnode = calloc(1, sizeof(FileNode));
    strncpy(fnode->filename, fname, 1023);
    pthread_mutex_init(&fnode->file_lock, NULL);
    fnode->ref_count = 1;

    // Initialize first sentence
    fnode->sentences = create_sentence();
    SentenceNode* curr_sent = fnode->sentences;
    WordNode** word_ptr = &curr_sent->words;

    char buffer[1024];
    int buf_idx = 0;
    int c;

    while ((c = fgetc(fp)) != EOF) {
        if (c == '\r') {
            continue;
        }

        if (c == '\n') {
            word_ptr = flush_pending_word(buffer, &buf_idx, word_ptr);
            if (curr_sent->words) {
                curr_sent->ends_with_newline = true;
                curr_sent->next = create_sentence();
                curr_sent = curr_sent->next;
                word_ptr = &curr_sent->words;
            }
            continue;
        }

        if (isspace(c)) {
            word_ptr = flush_pending_word(buffer, &buf_idx, word_ptr);
            continue;
        }

        if (is_sentence_delimiter(c)) {
            int next_char = fgetc(fp);
            if (next_char != EOF) {
                ungetc(next_char, fp);
            }

            if (should_split_after_delimiter_int(next_char)) {
                word_ptr = flush_pending_word(buffer, &buf_idx, word_ptr);
                char punct[2] = {(char)c, '\0'};
                word_ptr = append_token(word_ptr, punct, true);

                curr_sent->ends_with_newline = false;
                curr_sent->next = create_sentence();
                curr_sent = curr_sent->next;
                word_ptr = &curr_sent->words;
                continue;
            }
        }

        if (buf_idx < (int)sizeof(buffer) - 1) {
            buffer[buf_idx++] = (char)c;
        }
    }

    word_ptr = flush_pending_word(buffer, &buf_idx, word_ptr);

    fclose(fp);
    return fnode;
}

// Modified getter to use the loader
FileNode* get_or_load_file(char* fname) {
    pthread_mutex_lock(&open_files_lock);
    
    // 1. Search Memory
    FileNode* curr = open_files_head;
    while (curr) {
        if (strcmp(curr->filename, fname) == 0) {
            curr->ref_count++;
            pthread_mutex_unlock(&open_files_lock);
            return curr;
        }
        curr = curr->next;
    }

    // 2. Load from Disk
    FileNode* new_file = load_file_from_disk(fname);
    if (new_file) {
        new_file->next = open_files_head;
        open_files_head = new_file;
    }
    
    pthread_mutex_unlock(&open_files_lock);
    return new_file;
}

void flush_and_free_file(FileNode* file) {
    fprintf(stderr, "[DEBUG - SS - file_cache.c] - Flushing and freeing file: %s\n", file->filename);
    char filepath[2048];
    snprintf(filepath, 2048, "./%s", file->filename);
    FILE* fp = fopen(filepath, "w");
    if (fp) {
        SentenceNode* s = file->sentences;
        while(s) {
            WordNode* w = s->words;
            WordNode* prev = NULL;
            while(w) {
                if (!w->is_punct && prev && !prev->is_punct) {
                    fprintf(fp, " ");
                }
                fprintf(fp, "%s", w->data);
                prev = w;
                w = w->next;
            }
            SentenceNode* next_non_empty = s->next;
            while (next_non_empty && !next_non_empty->words) {
                next_non_empty = next_non_empty->next;
            }
            if (next_non_empty) {
                if (s->ends_with_newline) fprintf(fp, "\n");
                else fprintf(fp, " ");
            }
            s = s->next;
        }
        fclose(fp);
    }

    SentenceNode* s = file->sentences;
    while(s) {
        WordNode* w = s->words;
        while(w) {
            WordNode* temp = w;
            w = w->next;
            free(temp->data);
            free(temp);
        }
        SentenceNode* temp_s = s;
        s = s->next;
        pthread_mutex_destroy(&temp_s->sent_lock);
        free(temp_s);
    }
    pthread_mutex_destroy(&file->file_lock);
    free(file);
}

void release_file(FileNode* file) {
    pthread_mutex_lock(&open_files_lock);
    file->ref_count--;
    if (file->ref_count == 0) {
        if (open_files_head == file) {
            open_files_head = file->next;
        } else {
            FileNode* prev = open_files_head;
            while (prev && prev->next != file) {
                prev = prev->next;
            }
            if (prev) {
                prev->next = file->next;
            }
        }
        flush_and_free_file(file);
    }
    pthread_mutex_unlock(&open_files_lock);
}

void send_failure_dishes(int client_sock, char* message) {
    // send a failure dish to client
    dish r_data;
    r_data.sc = FAILURE;
    sprintf(r_data.data, "%s", message);
    r_data.len = strlen(r_data.data);
    char serializer_buffer[SERIALIZER_BUFFER_SIZE];
    serialize_dish(&r_data, serializer_buffer);
    send(client_sock, serializer_buffer, SERIALIZER_BUFFER_SIZE, 0);
    
    // send failure dish to NAME server as well
    memset(serializer_buffer, 0, SERIALIZER_BUFFER_SIZE);
    file_stats fs;
    memset(&fs, 0, sizeof(file_stats));
    serialize_file_stats(&fs, serializer_buffer);
    send(ns_socket, serializer_buffer, SERIALIZER_BUFFER_SIZE, 0);
}


void handle_write_request(int client_sock, char* filename, int sent_idx) {
    char file_path[MY_PATH_MAX];
    if (build_path(filename, file_path, sizeof(file_path)) != 0) {
        return;
    }
    fprintf(stderr, "[DEBUG - SS - file_cache.c] - Handling write request for file: %s, sentence index: %d\n", file_path, sent_idx);
    FileNode* file = get_or_load_file(file_path);
    if (!file){  // Handle error
        // send a failure dish to client and server
        send_failure_dishes(client_sock, "File not found on server.\n");
        return;
    }

    // 1. Traverse to the specific sentence
    pthread_mutex_lock(&file->file_lock); 
    SentenceNode* curr_sent = file->sentences;
    for(int i = 0; i < sent_idx && curr_sent; i++) {
        curr_sent = curr_sent->next;
    }

    if (!curr_sent) {
        fprintf(stderr, "[ERROR] Sentence index %d out of bounds for file %s\n", sent_idx, filename);
        pthread_mutex_unlock(&file->file_lock);
        release_file(file);

        send_failure_dishes(client_sock, "Sentence index out of bounds.\n");
        return;
    }

    // 2. Lock the specific sentence (Fine-grained concurrency)
    // Other users can edit other sentences, but not this one.
    // try to obtain the lock, if not available, return failure
    if(pthread_mutex_trylock(&curr_sent->sent_lock) != 0) {
        fprintf(stderr, "[ERROR] Sentence %d in file %s is currently locked by another user.\n", sent_idx, filename);
        pthread_mutex_unlock(&file->file_lock);
        release_file(file);

        // send a failure dish to client
        send_failure_dishes(client_sock, "Sentence is currently locked by another user.\n");
        return;
    }

    // Sentence is being rewritten; drop any previous newline separator so we don’t
    // force subsequent sentences onto a new line after this write completes.
    curr_sent->ends_with_newline = false;


    // send an ACK dish to client to indicate sentence found and ready for updates
    dish ack_data;
    ack_data.sc = SUCCESS;
    sprintf(ack_data.data, "Sentence %d in file %s locked for writing.\n", sent_idx, filename);
    ack_data.len = strlen(ack_data.data);
    char serializer_buffer[SERIALIZER_BUFFER_SIZE];
    serialize_dish(&ack_data, serializer_buffer);
    send(client_sock, serializer_buffer, SERIALIZER_BUFFER_SIZE, 0);

    fprintf(stderr, "[DEBUG - SS - file_cache.txt] - Locked sentence %d in file %s for writing.\n", sent_idx, filename);
    pthread_mutex_unlock(&file->file_lock);

    // 3. Process Update Packets Loop
    char buffer[1024];
    while (1) {
        fprintf(stderr, "[DEBUG - SS - file_cache.c - TID %ld] - Waiting for update packet from client...\n", pthread_self());
        memset(buffer, 0, 1024);
        int bytes = recv(client_sock, buffer, 1024, MSG_WAITALL);
        fprintf(stderr, "[DEBUG - SS - file_cache.c] - Received %d bytes from client.\n", bytes);
        if (bytes <= 0){
            pthread_mutex_unlock(&curr_sent->sent_lock);
            // send failure dish to NAME server as well
            send_failure_dishes(client_sock, "Failed to receive update from client.\n");
            return;
        }
        fprintf(stderr, "[DEBUG - SS - file_cache.c] - Received buffer:");
        write(STDERR_FILENO, buffer, bytes);
        fprintf(stderr, "\n");
        // Parse update: "<word_idx>\0<content>"
        int word_idx;
        char word_idx_str[20];
        char content[MAX_CLIENT_DATA];
        int cursor = 0;
        sscanf(buffer, "%s", word_idx_str);
        cursor += strlen(word_idx_str) + 1;
        sscanf(buffer + cursor, "%[^\n]", content);
        word_idx = atoi(word_idx_str);

        fprintf(stderr, "[DEBUG - SS - file_cache.c] - Parsed update for WRITE OP - word_idx: %d, content: %s\n", word_idx, content);

        // Check for End of Write
        if (strstr(content, "ETIRW")) {
            // End of Write dish ack
            dish ack_data;
            ack_data.sc = SUCCESS;
            sprintf(ack_data.data, "End of write received for sentence %d in file %s.\n", sent_idx, filename);
            ack_data.len = strlen(ack_data.data);
            char serializer_buffer[SERIALIZER_BUFFER_SIZE];
            serialize_dish(&ack_data, serializer_buffer);
            send(client_sock, serializer_buffer, SERIALIZER_BUFFER_SIZE, 0);
            printf("[LOG] Received ETIRW. Unlocking sentence.\n");
            break;
        }


        // Update Logic (Simplified insertion)
        WordNode** w_ptr = &curr_sent->words;
        int k = 0;
        for(; k < word_idx && *w_ptr; k++) {
            fprintf(stderr, "[DEBUG - SS - file_cache.c] - Traversing to word index: k=%d\n", k);
            w_ptr = &(*w_ptr)->next;
        }

        if(k != word_idx) {
            fprintf(stderr, "[ERROR] Word index %d out of bounds for sentence in file %s\n", word_idx, filename);
            dish err_data;
            err_data.sc = FAILURE;
            sprintf(err_data.data, "Word index %d out of bounds for sentence in file %s\n", word_idx, filename);
            err_data.len = strlen(err_data.data);
            char serializer_buffer[SERIALIZER_BUFFER_SIZE];
            serialize_dish(&err_data, serializer_buffer);
            send(client_sock, serializer_buffer, SERIALIZER_BUFFER_SIZE, 0);
            continue;
        }
        WordNode* remaining_words = *w_ptr;
        SentenceNode* working_sent = curr_sent;
        WordNode** insert_cursor = w_ptr;
        bool file_locked = false;
        bool inserted_any_token = false;
        size_t inserted_word_count = 0;

        char token_buf[MAX_CLIENT_DATA];
        size_t buf_idx = 0;

        for(size_t i = 0;; i++) {
            char ch = content[i];
            bool at_end = (ch == '\0');
            char next_ch = at_end ? '\0' : content[i + 1];
            bool is_space = (!at_end) && isspace((unsigned char)ch);
            bool split_sentence = (!at_end) && is_sentence_delimiter(ch) && should_split_after_delimiter_int(next_ch);

            if (!at_end && !is_space && !split_sentence) {
                if (buf_idx < sizeof(token_buf) - 1) {
                    token_buf[buf_idx++] = ch;
                }
            }

            if (split_sentence) {
                if (buf_idx > 0) {
                    token_buf[buf_idx] = '\0';
                    insert_cursor = append_token(insert_cursor, token_buf, false);
                    inserted_any_token = true;
                    inserted_word_count++;
                    buf_idx = 0;
                }

                char punct_token[2] = {ch, '\0'};
                insert_cursor = append_token(insert_cursor, punct_token, true);
                inserted_any_token = true;

                if (!file_locked) {
                    pthread_mutex_lock(&file->file_lock);
                    file_locked = true;
                }

                working_sent->ends_with_newline = false;
                SentenceNode* new_sent = create_sentence();
                new_sent->next = working_sent->next;
                working_sent->next = new_sent;
                working_sent = new_sent;
                insert_cursor = &working_sent->words;
                continue;
            }

            bool should_flush_word = (is_space || at_end) && buf_idx > 0;
            if (should_flush_word) {
                token_buf[buf_idx] = '\0';
                insert_cursor = append_token(insert_cursor, token_buf, false);
                inserted_any_token = true;
                inserted_word_count++;
                buf_idx = 0;
            }

            if (at_end) {
                break;
            }
        }

        if (!inserted_any_token) {
            fprintf(stderr, "[ERROR] No valid words parsed from input for sentence %d in file %s\n", sent_idx, filename);
            dish err_data;
            err_data.sc = FAILURE;
            sprintf(err_data.data, "No valid words parsed from input for sentence %d in file %s\n", sent_idx, filename);
            err_data.len = strlen(err_data.data);
            char serializer_buffer[SERIALIZER_BUFFER_SIZE];
            serialize_dish(&err_data, serializer_buffer);
            send(client_sock, serializer_buffer, SERIALIZER_BUFFER_SIZE, 0);
            if (file_locked) {
                pthread_mutex_unlock(&file->file_lock);
            }
            continue; // read next update
        }

        *insert_cursor = remaining_words;

        if (file_locked) {
            pthread_mutex_unlock(&file->file_lock);
        }

        dish ack_data;
        ack_data.sc = SUCCESS;
        sprintf(ack_data.data, "Inserted %d word(s) starting at index %d in sentence %d of file %s\n", (int)inserted_word_count, word_idx, sent_idx, filename);
        ack_data.len = strlen(ack_data.data);
        char serializer_buffer[SERIALIZER_BUFFER_SIZE] = {0};
        serialize_dish(&ack_data, serializer_buffer);
        send(client_sock, serializer_buffer, SERIALIZER_BUFFER_SIZE, 0);
    }

    // 4. Unlock and Release
    pthread_mutex_unlock(&curr_sent->sent_lock);
    
    // Send final success ACK to client
    char* ack = "Write Successful!";
    dish ss_final_ack;
    ss_final_ack.sc = SUCCESS;
    strncpy(ss_final_ack.data, ack, MAX_RETURN_DATA - 1);
    ss_final_ack.len = strlen(ack);
    memset(serializer_buffer, 0, SERIALIZER_BUFFER_SIZE);
    serialize_dish(&ss_final_ack, serializer_buffer);
    send(client_sock, serializer_buffer, SERIALIZER_BUFFER_SIZE, 0);


    // send a file_stats packet to NS to indicate successful write completion
    release_file(file);
    ss_file_stats(ns_socket, filename);
}