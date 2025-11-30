#include "hashing.h"


int hash_string(char* username, int table_size){
    char* string = (char*)malloc(strlen(username) + 1);
    strcpy(string, username); // make a copy to avoid modifying original
    if (string == NULL || table_size <= 0) {
        return -1;
    }
    unsigned int hash = 5381;
    int c;
    while ((c = (unsigned char)*string++))
        hash = ((hash << 5) + hash) + c;
    return (int)(hash % (unsigned int)table_size);
}

int insert_user_into_hash_table(user_entry* new_entry){ // assume caller already created and filled in struct w user details
    if (new_entry == NULL || new_entry->username == NULL) {
        return -1;
    }

    /* ensure next is initialized to avoid corrupting the list */
    new_entry->next = NULL;

    int index = hash_string(new_entry->username, MAX_USERS);
    if (index < 0) {
        return -1;
    }

    fprintf(stderr, "[DEBUG - NS - hashing.c] Inserting user %s into hash table at index %d\n", new_entry->username, index);
    if (user_entry_hash_table[index] == NULL){
        user_entry_hash_table[index] = new_entry;
    } else {
        user_entry* current = user_entry_hash_table[index];
        while (current->next != NULL){
            current = current->next;
        }
        current->next = new_entry;
    }
    return 0;
}

// take a prefilled struct by caller - malloc and fill when create is called
int insert_filemeta_into_hash_table(filemeta_entry* new_entry){
    int index = hash_string(new_entry->filename, MAX_FILES);

    if (filemeta_hash_table[index] == NULL){
        filemeta_hash_table[index] = new_entry;
    } else {
        filemeta_entry* current = filemeta_hash_table[index];
        while (current->next != NULL){
            current = current->next;
        }
        current->next = new_entry;
    }
    return 0;
}

int remove_filemeta_from_hash_table(char* filename){ // heap de-alloc memory for filemeta and do?
    int index = hash_string(filename, MAX_FILES);

    if (filemeta_hash_table[index] == NULL){
        sem_post(&filemeta_list_lock);
        return -1; // not found
    } 
    else {
        filemeta_entry* current = filemeta_hash_table[index];
        filemeta_entry* prev = NULL;
        while (current != NULL){
            if (strcmp(current->filename, filename) == 0){
                // found
                if (prev == NULL){
                    // first entry
                    filemeta_hash_table[index] = current->next;
                } else {
                    prev->next = current->next;
                }
                free(current);
                return 0; // success
            }
            prev = current;
            current = current->next;
        }
        return -1;
    }
}

user_entry* find_user_in_hash_table(char* username){
    int index = hash_string(username, MAX_USERS);

    user_entry* current = user_entry_hash_table[index];
    while (current != NULL){
        if (strcmp(current->username, username) == 0){
            return current; // found
        }
        current = current->next;
    }
    return NULL; // not found
}

filemeta_entry* find_filemeta_in_hash_table(char* filename){
    int index = hash_string(filename, MAX_FILES);

    filemeta_entry* current = filemeta_hash_table[index];
    while (current != NULL){
        if (strcmp(current->filename, filename) == 0){
            return current; // found
        }
        current = current->next;
    }
    return NULL; // not found
}