#include "./include/storage_func.h"

void create_new_file_entries_on_registration(storage_entry* new_storage_entry, int storage_sockfd){
    // go through each file, create a new meta entry, populate it by using request_for_file_stats
    // finally add it to the filemeta_entry hash map we have
    fprintf(stderr, "[DEBUG - ns - storage_func.c] Creating new filemeta entries for newly registered SS with ss_id %d\n", new_storage_entry->reg_data->ss_id);
    sem_wait(&new_storage_entry->storage_entry_lock);
    int number_of_files = new_storage_entry->reg_data->file_count;
    // for each file query for stats
    for (int i=0; i<number_of_files; i++){
        filemeta_entry* new_file_entry = (filemeta_entry*)malloc(sizeof(filemeta_entry));
        if (!new_file_entry){
            fprintf(stderr, "[ERROR - ns - storage_func.c] Memory allocation failed for new filemeta_entry during SS registration.\n");
            continue; // skip this file
        }
        memset(new_file_entry, 0, sizeof(filemeta_entry));
        char* filename = new_storage_entry->reg_data->filenames[i];

        // send request to storage server for file stats
        file_stats stats;
        if (!request_for_file_stats(storage_sockfd, filename, &stats)){
            fprintf(stderr, "[ERROR - ns - storage_func.c] Failed retrieving file stats for file %s during SS registration.\n", filename);
            free(new_file_entry);
            continue; // skip this file
        }

        // populate new_file_entry with stats
        sem_init(&new_file_entry->file_lock, 0, 1);
        sem_wait(&new_file_entry->file_lock);

        new_file_entry->filesize = stats.filesize;
        new_file_entry->word_count = stats.word_count;
        new_file_entry->char_count = stats.char_count;
        strncpy(new_file_entry->filename, filename, MAX_FILENAME);
        new_file_entry->create_time = (time_t)0;
        new_file_entry->last_access = (time_t)0;
        new_file_entry->last_access_user[0] = '\0'; // no access yet
        new_file_entry->next = NULL;
        strcpy(new_file_entry->owner, "\0");  // unknown owner since already existing file on SS
        new_file_entry->r_users_count = 0;
        new_file_entry->w_users_count = 0;
        new_file_entry->store_id = new_storage_entry->reg_data->ss_id;
        new_file_entry->everyone_has_access = true; // existing files on SS, assume everyone has access
        sem_post(&new_file_entry->file_lock);
        
        
        // add to hash table
        sem_wait(&filemeta_list_lock);
        int hash_index = hash_string(filename, MAX_FILES);
        if (filemeta_hash_table[hash_index] == NULL){
            filemeta_hash_table[hash_index] = new_file_entry;
        } else {
            filemeta_entry* current = filemeta_hash_table[hash_index];
            while (current->next != NULL){
                current = current->next;
            }
            current->next = new_file_entry;
        }
        fprintf(stderr, "[DEBUG - ns - storage_func.c] Created filemeta entry for file %s at index %d in filemeta_list during SS registration.\n", filename, hash_index);
        sem_post(&filemeta_list_lock);
    }
    sem_post(&new_storage_entry->storage_entry_lock);
}

void update_file_entries_on_reregistration(storage_entry* existing_entry, int storage_sockfd){
    // go through each file, find the existing meta entry, update its stats by using request_for_file_stats
    sem_wait(&existing_entry->storage_entry_lock);
    int number_of_files = existing_entry->reg_data->file_count;
    // for each file query for stats
    for (int i=0; i<number_of_files; i++){
        char* filename = existing_entry->reg_data->filenames[i];

        // send request to storage server for file stats
        file_stats stats;
        if (!request_for_file_stats(storage_sockfd, filename, &stats)){
            fprintf(stderr, "[ERROR - ns - storage_func.c] - Failed retrieving file stats for file %s during SS re-registration.\n", filename);
            continue; // skip this file
        }

        // find existing filemeta entry
        sem_wait(&filemeta_list_lock);
        int hash_index = hash_string(filename, MAX_FILES);
        filemeta_entry* current = filemeta_hash_table[hash_index];
        while (current != NULL){
            if (strcmp(current->filename, filename) == 0){
                // found
                sem_wait(&current->file_lock);
                current->filesize = stats.filesize;
                current->word_count = stats.word_count;
                current->char_count = stats.char_count;
                sem_post(&current->file_lock);
                break;
            }
            current = current->next;
        }
        sem_post(&filemeta_list_lock);
    }
    sem_post(&existing_entry->storage_entry_lock);
}

file_stats* request_for_file_stats(int storage_sockfd, char* filename, file_stats* stats){
    // send request to storage server for file stats of filename
    char serializer_buffer[SERIALIZER_BUFFER_SIZE] = {0};
    // prepare request dish
    gen_args args;
    args.op = SS_FILE_STATS;
    strncpy(args.fname, filename, MAX_FILE_NAME);
    serialize_gen_args(&args, serializer_buffer);
    // send request
    if (send(storage_sockfd, serializer_buffer, SERIALIZER_BUFFER_SIZE, 0) < 0){
        fprintf(stderr, "[ERROR - ns - storage_func.c] Failed sending file_stats request to storage server for file %s.\n", filename);
        return NULL;
    }
    // receive response
    memset(serializer_buffer, 0, SERIALIZER_BUFFER_SIZE);
    ssize_t bytes_recved = recv(storage_sockfd, serializer_buffer, SERIALIZER_BUFFER_SIZE, MSG_WAITALL);
    if (bytes_recved <= 0){
        fprintf(stderr, "[ERROR - ns - storage_func.c] Failed receiving file_stats response from storage server for file %s.\n", filename);
        return NULL;
    }

    // deserialize response into stats struct
    deserialize_file_stats(serializer_buffer, stats);
    

    // check if stats->filename is empty, indicates failure
    if (strlen(stats->filename) == 0){
        fprintf(stderr, "[ERROR - ns - storage_func.c] Storage server reported failure retrieving stats for file %s.\n", filename);
        return NULL;
    }
    return stats;
}


storage_entry* load_balancer(){
    fprintf(stderr, "[DEBUG - ns - storage_func.c] Load balancer called to select storage server for new file creation.\n");
    // returns ss entry of currently active ss with least number of files:
    int num_files = MAX_FILES + 1;
    storage_entry* target_server = NULL;

    sem_wait(&storage_server_list_lock);
    for (int i=0; i<current_store_id; i++){
        if (storage_server_list[i]->active == 0) continue;
        fprintf(stderr, "[DEBUG - ns - storage_func.c] Checking storage server %d with %d files.\n", i, storage_server_list[i]->reg_data->file_count);
        if (storage_server_list[i]->reg_data->file_count < num_files){
            num_files = storage_server_list[i]->reg_data->file_count;
            target_server = storage_server_list[i];
        }
    }
    sem_post(&storage_server_list_lock);
    fprintf(stderr, "[DEBUG - ns - storage_func.c] Load balancer selected storage server with ss_id %d having %d files.\n", target_server->reg_data->ss_id, num_files);
    return target_server;
}

