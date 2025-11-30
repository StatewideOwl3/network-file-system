#include "client_func.h"
#include "../../shared/all_com.h"
#include "client_ns_com.h"
#include "stdbool.h"
#include <string.h>
#include <stdio.h>
#include <sys/socket.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include "macros.h"
#include <arpa/inet.h>
#include "../client/serializing.h"
#include "../hashing.h"
#include "include/storage_func.h"
#include "../storage/include/storage_api.h"

int ns_view(char* data, char* username, int client_sockfd){
    // data here is only the flags part of the command - no reps also - processed on client side
    printf("[DEBUG - NS - client_func.c] - ns_view called with data: %s, username: %s\n", data, username);
    // bools to determine flags and hence data to send back
    bool list_all = false;
    bool details = false;

    // set flags based on data
    if(strstr(data, "a"))
        list_all = true;
    if(strstr(data, "l"))
        details = true;
    
    dish r_data;
    r_data.sc = SUCCESS;
    int output_data_offset=0; // offset to keep track of where to write next in data buffer in dish
    
    // if details table print formatting related vars 
    int w_fn = 20;    // filename column width
    int w_words = 8;  // words column width
    int w_chars = 8;  // chars column width
    int w_time = 24;  // last access time column width
    int w_owner = 16; // owner column width
    if (details){
        // compute total width for the separator (includes pipes and spaces)
        int total_width = 1 + 1 + w_fn + 3 + w_words + 3 + w_chars + 3 + w_time + 3 + w_owner + 2; // approximate safe width
        char sep[256];
        if (total_width > (int)sizeof(sep) - 1) total_width = sizeof(sep) - 1;
        memset(sep, '-', total_width);
        sep[total_width] = '\0';

        // top separator
        output_data_offset += sprintf(r_data.data + output_data_offset, "%s\n", sep);

        // header with dynamic widths so columns stay uniform for different sizes
        output_data_offset += sprintf(
            r_data.data + output_data_offset,
            "| %-*s | %*s | %*s | %-*s | %-*s |\n",
            w_fn, "Filename",
            w_words, "Words",
            w_chars, "Chars",
            w_time, "Last Access Time",
            w_owner, "Owner"
        );

        // separator under header
        output_data_offset += sprintf(r_data.data + output_data_offset, "%s\n", sep);
        fprintf(stderr, "[DEBUG - NS - client_func.c] - Prepared table header for detailed view with widths fn:%d, words:%d, chars:%d, time:%d, owner:%d\n", w_fn, w_words, w_chars, w_time, w_owner);
    }

    sem_wait(&filemeta_list_lock);
    fprintf(stderr, "[DEBUG - NS - client_func.c] - Acquired filemeta_list_lock for ns_view operation.\n");
    if (!list_all && !details){
        // just return file names of files user has read access to
        for (int i=0; i<MAX_FILES; i++){
            filemeta_entry* file = filemeta_hash_table[i];
            if (file == NULL) continue;
            while(file!=NULL){
                sem_wait(&file->file_lock);
                bool has_access = file->everyone_has_access; // visible to all if true
                for(int j=0; j<file->r_users_count && !has_access; j++){
                    if(strcmp(file->read_users[j], username) == 0){
                        has_access = true;
                        break;
                    }
                }
                if (!has_access && strcmp(file->owner, username) == 0){
                    has_access = true;
                }
                if (has_access){
                    output_data_offset += sprintf(r_data.data + output_data_offset, "%s\n", file->filename);
                }
                sem_post(&file->file_lock);
                file = file->next;  
            }
        }
    }
    else if (details){ // -l flag
        // return detailed info of all files user has read or write access to
        for (int i=0; i<MAX_FILES; i++){
            filemeta_entry* file = filemeta_hash_table[i];
            while(file!=NULL){
                sem_wait(&file->file_lock);
                fprintf(stderr, "[DEBUG - NS - client_func.c] - acquired file_lock for file %s during ns_view operation.\n", file->filename);
                if (!list_all){
                    bool include_entry = file->everyone_has_access;
                    // check read access
                    for (int j=0; j<file->r_users_count && !include_entry; j++){
                        if(strcmp(file->read_users[j], username) == 0){
                            include_entry = true;
                            break;
                        }
                    }
                    // also treat users with write access as having details readable
                    for (int j=0; j<file->w_users_count && !include_entry; j++){
                        if(strcmp(file->write_users[j], username) == 0){
                            include_entry = true;
                            break;
                        }
                    }
                    if (!include_entry && strcmp(file->owner, username) == 0){
                        include_entry = true;
                    }
                    if (include_entry){
                        char last_access_buf[32];
                        strncpy(last_access_buf, ctime(&file->last_access), sizeof(last_access_buf));
                        last_access_buf[sizeof(last_access_buf) - 1] = '\0';
                        last_access_buf[strcspn(last_access_buf, "\n")] = '\0';
                        output_data_offset += sprintf(
                            r_data.data + output_data_offset,
                            "| %-*s | %*d | %*d | %-*s | %-*s |\n",
                            w_fn, file->filename, w_words, file->word_count, w_chars, file->char_count, w_time, last_access_buf, w_owner, file->owner
                        );
                    }
                }
                else if (list_all){
                    char last_access_buf[32];
                    strncpy(last_access_buf, ctime(&file->last_access), sizeof(last_access_buf));
                    last_access_buf[sizeof(last_access_buf) - 1] = '\0';
                    last_access_buf[strcspn(last_access_buf, "\n")] = '\0';
                    output_data_offset += sprintf(
                        r_data.data + output_data_offset,
                        "| %-*s | %*d | %*d | %-*s | %-*s |\n",
                        w_fn, file->filename, w_words, file->word_count, w_chars, file->char_count, w_time, last_access_buf, w_owner, file->owner
                    );
                }
                sem_post(&file->file_lock);

                file = file->next;
            }
        }
    }
    else if (list_all){
        if (details){
            for (int i=0;i<MAX_FILES; i++){
                filemeta_entry* file = filemeta_hash_table[i];
                // add entry to table
                while(file!=NULL){
                    sem_wait(&file->file_lock);
                    fprintf(stderr, "[DEBUG - NS - client_func.c] - acquired file_lock for file %s during ns_view operation.\n", file->filename);
                    char last_access_buf[32];
                    strncpy(last_access_buf, ctime(&file->last_access), sizeof(last_access_buf));
                    last_access_buf[sizeof(last_access_buf) - 1] = '\0';
                    last_access_buf[strcspn(last_access_buf, "\n")] = '\0';
                    output_data_offset += sprintf(
                        r_data.data + output_data_offset,
                        "| %-*s | %*d | %*d | %-*s | %-*s |\n",
                        w_fn, file->filename, w_words, file->word_count, w_chars, file->char_count, w_time, last_access_buf, w_owner, file->owner
                    );
                    sem_post(&file->file_lock);
                    file = file->next;
                }
            }
        }
        else{
            for (int i=0; i<MAX_FILES; i++){
                filemeta_entry* file = filemeta_hash_table[i];
                if (file == NULL) continue;
                while(file!=NULL){
                    sem_wait(&file->file_lock);
                    fprintf(stderr, "[DEBUG - NS - client_func.c] - acquired file_lock for file %s during ns_view operation.\n", file->filename);
                    output_data_offset += sprintf(r_data.data + output_data_offset, "%s\n", file->filename);
                    sem_post(&file->file_lock);
                    file = file->next;
                }
            }
        }   
    }
    sem_post(&filemeta_list_lock);
    fprintf(stderr, "[DEBUG - NS - client_func.c] - Released filemeta_list_lock for ns_view operation.\n");

    r_data.len = output_data_offset;
    char serializer_buffer[SERIALIZER_BUFFER_SIZE];
    serialize_dish(&r_data, serializer_buffer);
    send(client_sockfd, serializer_buffer, SERIALIZER_BUFFER_SIZE, 0);
    return 0;
}

int ns_read(char* data, char* username, int client_sockfd){
    // send back the storage server's IP and client-port to client for it to directly connect, to the SS
    // data should just be the filename username wants to read...
    fprintf(stderr, "[DEBUG - NS - client_func.c] - ns_read called with data: %s, username: %s\n", data, username);
    // check if file exists
    int hash_index = hash_string(data, MAX_FILES);
    sem_wait(&filemeta_list_lock);
    filemeta_entry* file_entry = filemeta_hash_table[hash_index];
    while(file_entry!=NULL){
        if (strcmp(file_entry->filename, data) != 0){
            file_entry = file_entry->next;
        }
        else{
            sem_wait(&file_entry->file_lock); // should have been initialized when filemeta_entry was created
            break;
        }
    }
    sem_post(&filemeta_list_lock);
    
    if (file_entry == NULL){
        // send back a failed dish with message saying file not found
        dish r_data;
        r_data.sc = FAILURE;
        sprintf(r_data.data, "File %s does not exist!\n", data);
        r_data.len = strlen(r_data.data);
        char serializer_buffer[SERIALIZER_BUFFER_SIZE];
        memset(serializer_buffer, 0, SERIALIZER_BUFFER_SIZE);
        serialize_dish(&r_data, serializer_buffer);
        send(client_sockfd, serializer_buffer, SERIALIZER_BUFFER_SIZE, 0);
        return 1;
    }

    // if file exist, check if this user has perms to read:
    bool read_access = file_entry->everyone_has_access | (strcmp(username, file_entry->owner) == 0); // visible to all if true
    // check explicit read users
    for (int i = 0; i < file_entry->r_users_count && !read_access; i++){
        if (strcmp(file_entry->read_users[i], username) == 0){
            read_access = true;
            break;
        }
    }
    // write implies read - check write users if no read access yet
    for (int i = 0; i < file_entry->w_users_count && !read_access; i++){
        if (strcmp(file_entry->write_users[i], username) == 0){
            read_access = true;
            break;
        }
    }

    
    if (!read_access){
        // send back failed dish with message saying no read access
        sem_post(&file_entry->file_lock);
        dish r_data;
        r_data.sc = FAILURE;
        sprintf(r_data.data, "You do not have read access to file %s!\n", data);
        r_data.len = strlen(r_data.data);
        char serializer_buffer[SERIALIZER_BUFFER_SIZE];
        memset(serializer_buffer, 0, SERIALIZER_BUFFER_SIZE);
        serialize_dish(&r_data, serializer_buffer);
        send(client_sockfd, serializer_buffer, SERIALIZER_BUFFER_SIZE, 0);
        return 1;
    }

    // if file exists, and user has perms to read, CHECK if SS is currently connected
    // "ss_ip\0ss_port" string
    sem_wait(&storage_server_list_lock);
    // validate store id and storage existence
    storage_entry* storage = NULL;
    if (file_entry->store_id >= 0 && file_entry->store_id < MAX_STORAGE){
        storage = storage_server_list[file_entry->store_id];
    }
    if (storage == NULL || storage->active == 0){
        // send back failed dish with message saying SS is not connected currently
        dish r_data;
        r_data.sc = FAILURE;
        sprintf(r_data.data, "Storage Server for file %s is currently disconnected. Please try again later.\n", data);
        r_data.len = strlen(r_data.data);
        char serializer_buffer[SERIALIZER_BUFFER_SIZE];
        memset(serializer_buffer, 0, SERIALIZER_BUFFER_SIZE);
        serialize_dish(&r_data, serializer_buffer);
        send(client_sockfd, serializer_buffer, SERIALIZER_BUFFER_SIZE, 0);
        sem_post(&file_entry->file_lock);
        sem_post(&storage_server_list_lock);
        return 1;
    }
    sem_post(&file_entry->file_lock);
    
    if (storage->active == 1){
        struct sockaddr_in* ss_addr = (struct sockaddr_in*)(&storage->server_addr);
        char ss_ip[64];
        inet_ntop(AF_INET, &(ss_addr->sin_addr), ss_ip, sizeof(ss_ip));
        int ss_port_for_client = storage->reg_data->port_for_client;
        // send back successful dish with ss_ip and ss_port_for_client
        dish r_data;
        r_data.sc = SUCCESS;
        int output_data_offset = 0;
        // SPRINTF AUTOMATICALLY NULL TERMINATES STRINGS AFTER EACH CALL?? WTF?
        output_data_offset += sprintf(r_data.data + output_data_offset, "%s", ss_ip);
        r_data.data[output_data_offset++] = '\0';
        output_data_offset += sprintf(r_data.data + output_data_offset, "%d", ss_port_for_client);
        r_data.len = output_data_offset;
        fprintf(stderr, "[DEBUG - NS - client_func.c] - ns_read sending SS IP: %s; SS Port: %s\n", r_data.data, r_data.data + strlen(r_data.data) + 1);

        char serializer_buffer[SERIALIZER_BUFFER_SIZE];
        memset(serializer_buffer, 0, SERIALIZER_BUFFER_SIZE);
        serialize_dish(&r_data, serializer_buffer);
        send(client_sockfd, serializer_buffer, SERIALIZER_BUFFER_SIZE, 0);
    }
    
    sem_post(&storage_server_list_lock);

    // recieve a dish from SS to know if read was successful or NOT to update last_access info
    char serializer_buffer[SERIALIZER_BUFFER_SIZE];
    int bytes_received = recv(storage->sockfd, serializer_buffer, SERIALIZER_BUFFER_SIZE, MSG_WAITALL);
    if (bytes_received <= 0){
        fprintf(stderr, "[ERROR - NS - client_func.c - ns_read] Failed receiving read response from storage server for file %s.\n", data);
    }
    dish r_data;
    deserialize_dish(serializer_buffer, &r_data);
    if (r_data.sc == SUCCESS){
        // update filemeta_entry last_access and last_access_user
        sem_wait(&file_entry->file_lock);
        file_entry->last_access = time(NULL);
        strncpy(file_entry->last_access_user, username, USERNAME_SIZE);
        sem_post(&file_entry->file_lock);
    }
    return 0;
}

// TO DO: load balancing among multiple storage servers
int ns_create(char* data, char* username, int client_sockfd){
    // data is just the filename to create
    // check if file already exists
    fprintf(stderr, "[DEBUG - NS - client_func.c] - ns_create called with data: %s, username: %s\n", data, username);

    sem_wait(&storage_server_list_lock);
    if (current_store_id <= 0){
        // no storage servers connected
        // send back failed dish with message saying no SS connected
        dish r_data;
        r_data.sc = FAILURE;
        sprintf(r_data.data, "No Storage Servers are currently connected. Please try again later.\n");
        r_data.len = strlen(r_data.data);
        char serializer_buffer[SERIALIZER_BUFFER_SIZE];
        memset(serializer_buffer, 0, SERIALIZER_BUFFER_SIZE);
        serialize_dish(&r_data, serializer_buffer);
        send(client_sockfd, serializer_buffer, SERIALIZER_BUFFER_SIZE, 0);
        sem_post(&storage_server_list_lock);
        return 1;
    }
    sem_post(&storage_server_list_lock);


    int hash_index = hash_string(data, MAX_FILES);
    sem_wait(&filemeta_list_lock);
    filemeta_entry* file_entry = filemeta_hash_table[hash_index];
    while(file_entry!=NULL){
        if (strcmp(file_entry->filename, data) != 0){
            file_entry = file_entry->next;
        }
        else{
            break;
        }
    }
    if (file_entry != NULL){
        // file already exists
        // send back failed dish with message saying file already exists
        dish r_data;
        r_data.sc = FAILURE;
        sprintf(r_data.data, "File %s already exists!\n", data);
        r_data.len = strlen(r_data.data);
        char serializer_buffer[SERIALIZER_BUFFER_SIZE];
        memset(serializer_buffer, 0, SERIALIZER_BUFFER_SIZE);
        serialize_dish(&r_data, serializer_buffer);
        send(client_sockfd, serializer_buffer, SERIALIZER_BUFFER_SIZE, 0);
        sem_post(&filemeta_list_lock);
        return 1;
    }
    sem_post(&filemeta_list_lock);

    // else, create new filemeta entry and add to hash table
    // for now, assign to storage server 0 always - later can do load balancing
    int assigned_ssid = 0;

    filemeta_entry* new_filemeta = (filemeta_entry*)malloc(sizeof(filemeta_entry));
    strncpy(new_filemeta->filename, data, MAX_FILENAME);
    strncpy(new_filemeta->owner, username, USERNAME_SIZE);
    sem_init(&new_filemeta->file_lock, 0, 1);
    sem_wait(&new_filemeta->file_lock);
    new_filemeta->r_users_count = 0;
    new_filemeta->w_users_count = 0;
    new_filemeta->store_id = assigned_ssid;
    new_filemeta->create_time = time(NULL);
    new_filemeta->last_access = time(NULL);
    strncpy(new_filemeta->last_access_user, username, USERNAME_SIZE);
    new_filemeta->everyone_has_access = false;
    new_filemeta->filesize = 0;
    new_filemeta->word_count = 0;
    new_filemeta->char_count = 0;
    new_filemeta->next = NULL;


    // pick a target server to currently store on:
    // pick server that is currently connected that has the least number of files:
    storage_entry* target_server = load_balancer();
    if (target_server == NULL){
        fprintf(stderr, "[ERROR - NS - client_func.c] - could not load balance\n");
        free(new_filemeta);
        return 1;
    }

    // send to SS to complete create op on its end
    // if it replies with sucess then add to hash table
    gen_args ss_req;
    memset(&ss_req, 0, sizeof(gen_args));
    ss_req.op = SS_CREATE;
    strncpy(ss_req.fname, data, strlen(data));
    fprintf(stderr, "[DEBUG - NS - client_func.c] - ns_create sending create request to SS ID %d for file %s\n", target_server->reg_data->ss_id, ss_req.fname);
    char serializer_buffer[SERIALIZER_BUFFER_SIZE];
    memset(serializer_buffer, 0, SERIALIZER_BUFFER_SIZE);
    serialize_gen_args(&ss_req, serializer_buffer);

    // PROBLEM : WHAT IF TARGET SERVER DISCONNECTS JUST BEFORE THE SEND!!!???
    send(target_server->sockfd, serializer_buffer, SERIALIZER_BUFFER_SIZE, 0);

    // wait for a success dish from the target server, and update NS data structures to reflect this change:
    dish r_data;
    memset(&r_data, 0, sizeof(dish));
    memset(serializer_buffer, 0, SERIALIZER_BUFFER_SIZE);
    fprintf(stderr, "[DEBUG - NS - client_func.c] - ns_create waiting for create response from SS ID %d for file %s\n", target_server->reg_data->ss_id, ss_req.fname);
    recv(target_server->sockfd, serializer_buffer, SERIALIZER_BUFFER_SIZE, MSG_WAITALL);
    fprintf(stderr, "[DEBUG - NS - client_func.c] - ns_create received create response from SS ID %d for file %s\n", target_server->reg_data->ss_id, ss_req.fname);
    deserialize_dish(serializer_buffer, &r_data);
    if (r_data.sc == FAILURE){
        fprintf(stderr, "[ERROR - NS - client_func.c] - Storage Server failed to create file %s on its end.\n", data);
        // free the created struct
        free(new_filemeta);
        
        // send a failed dish to client:
        memset(&r_data, 0, sizeof(dish));
        memset(serializer_buffer, 0, SERIALIZER_BUFFER_SIZE);

        r_data.sc = FAILURE;
        strcpy(r_data.data, "[FAILURE] Failed to create file on server end\n");
        r_data.len = strlen(r_data.data);
        serialize_dish(&r_data, serializer_buffer);
        // WRITE A WRAPPER AND HANDLE ERRORS AND FREEING FDS??? AAAAAAAAHHHHHHHHHHHHHHHHHHHHHHHHHHH
        send(client_sockfd, serializer_buffer, SERIALIZER_BUFFER_SIZE, 0);
        return 1; // error
    }

    // was successfully created on target sever:
    fprintf(stderr, "[DEBUG - NS - client_func.c] - Storage Server successfully created file %s on its end.\n", data);
    // updated target_server_info:
    sem_wait(&target_server->storage_entry_lock);
    strncpy(target_server->reg_data->filenames[target_server->reg_data->file_count++], data, MAX_FILE_NAME); // add file to storage server entry
    sem_post(&target_server->storage_entry_lock);

    // add filemeta struct into file hash table:
    sem_wait(&filemeta_list_lock);
    new_filemeta->store_id = target_server->reg_data->ss_id; // add ss_id of target storage server
    filemeta_entry* file = filemeta_hash_table[hash_index];
    if (file == NULL){
        filemeta_hash_table[hash_index] = new_filemeta; // add to hash table
        
    }
    else {
        while(file->next != NULL){
            file = file->next;
        }
        file->next = new_filemeta;
    }
    sem_post(&filemeta_list_lock);
    sem_post(&new_filemeta->file_lock);

    // send success message to client:
    fprintf(stderr, "[DEBUG - NS - client_func.c] - ns_create successfully created file %s and updated NS data structures.\n", data);
    memset(&r_data, 0, sizeof(dish));
    r_data.sc = SUCCESS;
    sprintf(r_data.data, "Created file!\n");
    r_data.len = strlen(r_data.data);
    memset(serializer_buffer, 0, SERIALIZER_BUFFER_SIZE);
    serialize_dish(&r_data, serializer_buffer);
    send(client_sockfd, serializer_buffer, SERIALIZER_BUFFER_SIZE, 0);

    return 0; // success
}

int ns_write(char* data, char* username, int client_sockfd){
    // to do:
    // same as read
    // check if file exists
    // check if user has write access
    // check if SS is connected
    // send back SS ip and port for client to connect to

    // recv a dish from SS to know if write was successful or NOT to update last_access info
    // and filemeta entry struct.....
    // send back the storage server's IP and client-port to client for it to directly connect, to the SS
    // data should just be the filename username wants to read...
    
    fprintf(stderr, "[DEBUG - NS - client_func.c] - ns_write called with data: %s, username: %s\n", data, username);
    
    // check if file exists
    int hash_index = hash_string(data, MAX_FILES);
    sem_wait(&filemeta_list_lock);
    filemeta_entry* file_entry = filemeta_hash_table[hash_index];
    while(file_entry!=NULL){
        if (strcmp(file_entry->filename, data) != 0){
            file_entry = file_entry->next;
        }
        else{
            sem_wait(&file_entry->file_lock); // should have been initialized when filemeta_entry was created
            break;
        }
    }
    sem_post(&filemeta_list_lock);
    
    if (file_entry == NULL){
        // send back a failed dish with message saying file not found
        dish r_data;
        r_data.sc = FAILURE;
        sprintf(r_data.data, "File %s does not exist!\n", data);
        r_data.len = strlen(r_data.data);
        char serializer_buffer[SERIALIZER_BUFFER_SIZE];
        memset(serializer_buffer, 0, SERIALIZER_BUFFER_SIZE);
        serialize_dish(&r_data, serializer_buffer);
        send(client_sockfd, serializer_buffer, SERIALIZER_BUFFER_SIZE, 0);
        return 1;
    }

    // if file exist, check if this user has perms to write:
    bool write_access = file_entry->everyone_has_access | (strcmp(file_entry->owner, username) == 0); // visible to all if true

    
    // check explicit write users
    for (int i = 0; i < file_entry->w_users_count && !write_access; i++){
        if (strcmp(file_entry->write_users[i], username) == 0){
            write_access = true;
            break;
        }
    }
    
    if (!write_access){
        // send back failed dish with message saying no write access
        dish r_data;
        r_data.sc = FAILURE;
        sprintf(r_data.data, "You do not have write access to file %s!\n", data);
        r_data.len = strlen(r_data.data);
        char serializer_buffer[SERIALIZER_BUFFER_SIZE];
        memset(serializer_buffer, 0, SERIALIZER_BUFFER_SIZE);
        serialize_dish(&r_data, serializer_buffer);
        send(client_sockfd, serializer_buffer, SERIALIZER_BUFFER_SIZE, 0);
        return 1;
    }

    // if file exists, and user has perms to read, CHECK if SS is currently connected
    // "ss_ip\0ss_port" string
    sem_wait(&storage_server_list_lock);
    // validate store id and storage existence
    storage_entry* storage = NULL;
    if (file_entry->store_id >= 0 && file_entry->store_id < MAX_STORAGE){
        storage = storage_server_list[file_entry->store_id];
    }
    if (storage == NULL || storage->active == 0){
        // send back failed dish with message saying SS is not connected currently
        dish r_data;
        r_data.sc = FAILURE;
        sprintf(r_data.data, "Storage Server for file %s is currently disconnected. Please try again later.\n", data);
        r_data.len = strlen(r_data.data);
        char serializer_buffer[SERIALIZER_BUFFER_SIZE];
        memset(serializer_buffer, 0, SERIALIZER_BUFFER_SIZE);
        serialize_dish(&r_data, serializer_buffer);
        send(client_sockfd, serializer_buffer, SERIALIZER_BUFFER_SIZE, 0);
        sem_post(&file_entry->file_lock);
        sem_post(&storage_server_list_lock);
        return 1;
    }
    sem_post(&file_entry->file_lock);
    
    if (storage->active == 1){
        struct sockaddr_in* ss_addr = (struct sockaddr_in*)(&storage->server_addr);
        char ss_ip[64];
        inet_ntop(AF_INET, &(ss_addr->sin_addr), ss_ip, sizeof(ss_ip));
        int ss_port_for_client = storage->reg_data->port_for_client;
        // send back successful dish with ss_ip and ss_port_for_client
        dish r_data;
        r_data.sc = SUCCESS;
        int output_data_offset = 0;
        // SPRINTF AUTOMATICALLY NULL TERMINATES STRINGS AFTER EACH CALL?? WTF?
        output_data_offset += sprintf(r_data.data + output_data_offset, "%s", ss_ip);
        r_data.data[output_data_offset++] = '\0';
        output_data_offset += sprintf(r_data.data + output_data_offset, "%d", ss_port_for_client);
        r_data.len = output_data_offset;
        fprintf(stderr, "[DEBUG - NS - client_func.c] - ns_write sending SS IP: %s; SS Port: %s\n", r_data.data, r_data.data + strlen(r_data.data) + 1);

        char serializer_buffer[SERIALIZER_BUFFER_SIZE];
        memset(serializer_buffer, 0, SERIALIZER_BUFFER_SIZE);
        serialize_dish(&r_data, serializer_buffer);
        send(client_sockfd, serializer_buffer, SERIALIZER_BUFFER_SIZE, 0);
    }
    sem_post(&storage_server_list_lock);


    // TO DO:
    // wait for a file stats struct from SS to update filemeta info signalling updates
    // update last access too
    char serializer_buffer[SERIALIZER_BUFFER_SIZE];
    memset(serializer_buffer, 0, SERIALIZER_BUFFER_SIZE);
    recv(storage->sockfd, serializer_buffer, SERIALIZER_BUFFER_SIZE, MSG_WAITALL);
    file_stats ss_file_stats;
    deserialize_file_stats(serializer_buffer, &ss_file_stats);
    // if not empty filename then update my filemeta entry structs approproately:
    if (strlen(ss_file_stats.filename) > 0){
        fprintf(stderr, "[DEBUG - NS - client_func.c - ns_write] updating file stats for file %s: filesize=%d, word_count=%d, char_count=%d\n", ss_file_stats.filename, ss_file_stats.filesize, ss_file_stats.word_count, ss_file_stats.char_count);
        sem_wait(&file_entry->file_lock);
        file_entry->filesize = ss_file_stats.filesize;
        file_entry->word_count = ss_file_stats.word_count;
        file_entry->char_count = ss_file_stats.char_count;
        file_entry->last_access = time(NULL);
        strncpy(file_entry->last_access_user, username, USERNAME_SIZE);
        sem_post(&file_entry->file_lock);
    }
    else{
        fprintf(stderr, "[ERROR - NS - client_func.c - ns_write]  no need to udpate file stats for file %s.\n", data);
    }

    return 0;
}

int ns_undo(char* data, char* username, int client_sockfd){
    // data is just the filename to undo last write on
    // check if file exists
    fprintf(stderr, "[DEBUG - NS - client_func.c] - ns_undo called with data: %s, username: %s\n", data, username);
    int hash_index = hash_string(data, MAX_FILES);
    sem_wait(&filemeta_list_lock);
    filemeta_entry* file_entry = filemeta_hash_table[hash_index];
    while(file_entry!=NULL){
        if (strcmp(file_entry->filename, data) != 0){
            file_entry = file_entry->next;
        }
        else{
            break;
        }
    }
    sem_post(&filemeta_list_lock);
    
    if (file_entry == NULL){
        // send back a failed dish with message saying file not found
        dish r_data;
        r_data.sc = FAILURE;
        sprintf(r_data.data, "File %s does not exist!\n", data);
        r_data.len = strlen(r_data.data);
        char serializer_buffer[SERIALIZER_BUFFER_SIZE];
        memset(serializer_buffer, 0, SERIALIZER_BUFFER_SIZE);
        serialize_dish(&r_data, serializer_buffer);
        send(client_sockfd, serializer_buffer, SERIALIZER_BUFFER_SIZE, 0);
        return 1;
    }

    // all users are allowed to undo on a file
    // if file exists, CHECK if SS is currently connected
    int ssid = file_entry->store_id;

    sem_wait(&storage_server_list_lock);
    storage_entry* storage = storage_server_list[ssid];
    if (storage == NULL){
        sem_post(&storage_server_list_lock);
        dish r_data;
        r_data.sc = FAILURE;
        sprintf(r_data.data, "Storage Server for file %s is currently disconnected. Please try again later.\n", data);
        r_data.len = strlen(r_data.data);
        char serializer_buffer[SERIALIZER_BUFFER_SIZE];
        memset(serializer_buffer, 0, SERIALIZER_BUFFER_SIZE);
        serialize_dish(&r_data, serializer_buffer);
        send(client_sockfd, serializer_buffer, SERIALIZER_BUFFER_SIZE, 0);
        return 1;
    }

    sem_wait(&storage->storage_entry_lock);
    if (storage->active == 0){
        sem_post(&storage->storage_entry_lock);
        sem_post(&storage_server_list_lock);
        dish r_data;
        r_data.sc = FAILURE;
        sprintf(r_data.data, "Storage Server for file %s is currently disconnected. Please try again later.\n", data);
        r_data.len = strlen(r_data.data);
        char serializer_buffer[SERIALIZER_BUFFER_SIZE];
        memset(serializer_buffer, 0, SERIALIZER_BUFFER_SIZE);
        serialize_dish(&r_data, serializer_buffer);
        send(client_sockfd, serializer_buffer, SERIALIZER_BUFFER_SIZE, 0);
        return 1;
    }

    int storage_sockfd = storage->sockfd;
    sem_post(&storage->storage_entry_lock);
    sem_post(&storage_server_list_lock);

    // else if it is indeed active: ask it to undo by forwarding a gen_arg request:
    char serializer_buffer[SERIALIZER_BUFFER_SIZE];
    memset(serializer_buffer, 0, SERIALIZER_BUFFER_SIZE);
    gen_args args;
    args.op = SS_UNDO;
    strncpy(args.fname, data, MAX_FILE_NAME);
    serialize_gen_args(&args, serializer_buffer);
    // send to storage server
    if (send(storage_sockfd, serializer_buffer, SERIALIZER_BUFFER_SIZE, 0) < 0){
        fprintf(stderr, "[ERROR - NS - client_func.c - ns_undo] Failed sending undo request to storage server for file %s.\n", data);
        return 1;
    }
    // receive response
    memset(serializer_buffer, 0, SERIALIZER_BUFFER_SIZE);
    ssize_t bytes_recved = recv(storage_sockfd, serializer_buffer, SERIALIZER_BUFFER_SIZE, MSG_WAITALL);
    if (bytes_recved <= 0){
        fprintf(stderr, "[ERROR - NS - client_func.c - ns_undo] Failed receiving undo response from storage server for file %s.\n", data);
        return 1;
    }
    // forward this response to client as is
    send(client_sockfd, serializer_buffer, SERIALIZER_BUFFER_SIZE, 0);
    dish r_data;
    deserialize_dish(serializer_buffer, &r_data);
    
    if (r_data.sc == SUCCESS){
        // update filemeta_entry last_access and last_access_user
        sem_wait(&file_entry->file_lock);
        file_entry->last_access = time(NULL);
        strncpy(file_entry->last_access_user, username, USERNAME_SIZE);
        sem_post(&file_entry->file_lock);
        return 0;
    }

    return 1;
}

int ns_info(char* filename, char* client_username, int clientsocket_fd){
    // find the file with filename and send owner, created time, filesize, size, last access user + time
    fprintf(stderr, "[DEBUG - NS - client_func.c] - ns_info called with filename: %s, client_username: %s\n", filename, client_username);
    filemeta_entry* tartget_file;
    sem_wait(&filemeta_list_lock);
    tartget_file = find_filemeta_in_hash_table(filename);
    sem_post(&filemeta_list_lock);
    char serializer_buffer[SERIALIZER_BUFFER_SIZE];
    memset(serializer_buffer, 0, SERIALIZER_BUFFER_SIZE);
    dish r_data;
    int output_data_offset = 0;
    if (!tartget_file){
        r_data.sc = FAILURE;
        output_data_offset += sprintf(r_data.data + output_data_offset, "File %s not found!\n", filename);
        r_data.len = output_data_offset;
        serialize_dish(&r_data, serializer_buffer);
        send(clientsocket_fd, serializer_buffer, SERIALIZER_BUFFER_SIZE, 0);
        return 1;
    }
    // file found, print details on new lines:
    r_data.sc = SUCCESS;
    output_data_offset += sprintf(r_data.data + output_data_offset, "Filename: %s\n", tartget_file->filename);
    output_data_offset += sprintf(r_data.data + output_data_offset, "Owner: %s\n", tartget_file->owner);
    output_data_offset += sprintf(r_data.data + output_data_offset, "Filesize: %d bytes\n", tartget_file->filesize);
    output_data_offset += sprintf(r_data.data + output_data_offset, "Created on: %s", ctime(&tartget_file->create_time));
    output_data_offset += sprintf(r_data.data + output_data_offset, "Last accessed on: %s", ctime(&tartget_file->last_access));
    output_data_offset += sprintf(r_data.data + output_data_offset, "Last accessed by: %s\n", tartget_file->last_access_user);
    output_data_offset += sprintf(r_data.data + output_data_offset, "Your Access Rights: ");
    // determine access rights of client_username
    bool has_read = false | (strcmp(tartget_file->owner, client_username) == 0);
    bool has_write = false;
    for (int i=0; i<tartget_file->r_users_count; i++){
        if (strcmp(tartget_file->read_users[i], client_username) == 0){
            has_read = true;
            break;
        }
    }
    for (int i=0; i<tartget_file->w_users_count; i++){
        if (strcmp(tartget_file->write_users[i], client_username) == 0){
            has_write = true;
            break;
        }
    }
    if (has_read){
        output_data_offset += sprintf(r_data.data + output_data_offset, "Read ");;
    }
    if (has_write){
        output_data_offset += sprintf(r_data.data + output_data_offset, "Write ");;
    }
    output_data_offset += sprintf(r_data.data + output_data_offset, "\n");
    r_data.len = output_data_offset;
    serialize_dish(&r_data, serializer_buffer);
    return send(clientsocket_fd, serializer_buffer, SERIALIZER_BUFFER_SIZE, 0);
}

int ns_delete(char* data, char* username, int client_sockfd){
    // data is just the filename to delete
    // check if file exists
    int hash_index = hash_string(data, MAX_FILES);
    sem_wait(&filemeta_list_lock);
    filemeta_entry* file_entry = filemeta_hash_table[hash_index];
    filemeta_entry* prev_entry = NULL;
    while(file_entry!=NULL){
        if (strcmp(file_entry->filename, data) != 0){
            prev_entry = file_entry;
            file_entry = file_entry->next;
        }
        else{
            break;
        }
    }
    if (file_entry == NULL){
        // file does not exist
        sem_post(&filemeta_list_lock);
        // send back failed dish with message saying file not found
        dish r_data;
        r_data.sc = FAILURE;
        sprintf(r_data.data, "File %s does not exist!\n", data);
        r_data.len = strlen(r_data.data);
        char serializer_buffer[SERIALIZER_BUFFER_SIZE];
        memset(serializer_buffer, 0, SERIALIZER_BUFFER_SIZE);
        serialize_dish(&r_data, serializer_buffer);
        send(client_sockfd, serializer_buffer, SERIALIZER_BUFFER_SIZE, 0);
        return 1;
    }

    // check if username is owner
    if (strcmp(file_entry->owner, username) != 0){
        // not owner
        sem_post(&filemeta_list_lock);
        // send back failed dish with message saying only owner can delete
        dish r_data;
        r_data.sc = FAILURE;
        sprintf(r_data.data, "Only owner %s can delete file %s!\n", file_entry->owner, data);
        r_data.len = strlen(r_data.data);
        char serializer_buffer[SERIALIZER_BUFFER_SIZE];
        memset(serializer_buffer, 0, SERIALIZER_BUFFER_SIZE);
        serialize_dish(&r_data, serializer_buffer);
        send(client_sockfd, serializer_buffer, SERIALIZER_BUFFER_SIZE, 0);
        return 1;
    }
    sem_post(&filemeta_list_lock);

    // check if ss where file is stored is connected
    int ssid = file_entry->store_id;
    sem_wait(&storage_server_list_lock);
    storage_entry* storage = storage_server_list[ssid];
    sem_wait(&storage->storage_entry_lock);
    if (storage->active == 0){
        // send back failed dish with message saying SS is not connected currently
        dish r_data;
        r_data.sc = FAILURE;
        sprintf(r_data.data, "Storage Server for file %s is currently disconnected. Please try again later.\n", data);
        r_data.len = strlen(r_data.data);
        char serializer_buffer[SERIALIZER_BUFFER_SIZE];
        memset(serializer_buffer, 0, SERIALIZER_BUFFER_SIZE);
        serialize_dish(&r_data, serializer_buffer);
        send(client_sockfd, serializer_buffer, SERIALIZER_BUFFER_SIZE, 0);
        sem_post(&storage->storage_entry_lock);
        sem_post(&storage_server_list_lock);
        return 1;
    }
    sem_post(&storage->storage_entry_lock);
    sem_post(&storage_server_list_lock);
    // else if it is indeed active: ask it to delete by forwarding a gen_arg request:
    char serializer_buffer[SERIALIZER_BUFFER_SIZE];
    memset(serializer_buffer, 0, SERIALIZER_BUFFER_SIZE);
    gen_args args;
    args.op = SS_DELETE;
    strncpy(args.fname, data, MAX_FILE_NAME);
    serialize_gen_args(&args, serializer_buffer);
    // send to storage server
    if (send(storage->sockfd, serializer_buffer, SERIALIZER_BUFFER_SIZE, 0) < 0){
        fprintf(stderr, "[ERROR - NS - client_func.c - ns_delete] Failed sending delete request to storage server for file %s.\n", data);
        return 1;
    }
    // receive response
    memset(serializer_buffer, 0, SERIALIZER_BUFFER_SIZE);
    ssize_t bytes_recved = recv(storage->sockfd, serializer_buffer, SERIALIZER_BUFFER_SIZE, MSG_WAITALL);
    if (bytes_recved <= 0){
        fprintf(stderr, "[ERROR - NS - client_func.c - ns_delete] Failed receiving delete response from storage server for file %s.\n", data);
        return 1;
    }
    dish r_data;
    deserialize_dish(serializer_buffer, &r_data);
    // send this response dish to client as is:
    send(client_sockfd, serializer_buffer, SERIALIZER_BUFFER_SIZE, 0);

    if (r_data.sc == SUCCESS){
        // if delete was successful on SS, remove filemeta entry from hash table too
        sem_wait(&filemeta_list_lock);
        // if prev_entry is NULL, means file_entry is head of chain
        if (prev_entry == NULL){
            filemeta_hash_table[hash_index] = file_entry->next;
        }
        else{
            prev_entry->next = file_entry->next;
        }
        sem_post(&filemeta_list_lock);
        // free file_entry
        free(file_entry);
        return 0;
    }
    // else, delete failed on SS side, do nothing on NS side
    return 1;
}

int ns_stream(char* data, char* username, int client_sockfd){
  // same stuff as NS READ!!! just need to check same stuff, send back same stuff too?
    return ns_read(data, username, client_sockfd);
}

int ns_list(int client_socketfd){
    // list all usernames in the system and send back
    char serialized_buffer[SERIALIZER_BUFFER_SIZE];
    memset(serialized_buffer, 0, SERIALIZER_BUFFER_SIZE);

    int output_offset=0;
    dish r_data;
    r_data.sc = SUCCESS;
    sem_wait(&user_list_lock);
    // iterate through userlist and add to buffer
    for (int i=0; i< MAX_USERS; i++){
        user_entry* user = user_entry_hash_table[i];
        while(user!=NULL){
            output_offset += sprintf(r_data.data + output_offset, "%s\n", user->username);
            user = user->next;
        }
    }
    sem_post(&user_list_lock);

    // serialize and send
    r_data.len = output_offset;
    serialize_dish(&r_data, serialized_buffer);
    return send(client_socketfd, serialized_buffer, SERIALIZER_BUFFER_SIZE, 0);
}

int ns_addaccess(char* input_args, char* username, int client_socketfd){
    // parse the input args.
    // flags\0filename\0username\0 is format of input args string
    int input_offset = 0;
    char flags[4]; // -RW max
    char filename[MAX_FILENAME]; // project standard
    char access_reciever_name[USERNAME_SIZE];

    if (sscanf(input_args + input_offset, "%3s", flags) != 1) {
        return 1;
    }
    input_offset += (int)strlen(flags) + 1;

    if (sscanf(input_args + input_offset, "%255s", filename) != 1) {
        return 1;
    }
    input_offset += (int)strlen(filename) + 1;
    
    if (sscanf(input_args + input_offset, "%63s", access_reciever_name) != 1) {
        return 1;
    }

    fprintf(stderr, "[DEBUG - NS - client_func.c - ns_addaccess] : addaccess with username flags %s; filename %s; access_reciever_name %s\n", flags, filename, access_reciever_name);
    
    char serializer_buffer[SERIALIZER_BUFFER_SIZE];
    memset(serializer_buffer, 0, SERIALIZER_BUFFER_SIZE);

    /*
        important cases to consider:
        - COMMAND IS COMING FROM NON-OWNER OF FILE -> reject with message instantly
        - user does not exist
        - file does not exist
        
        - before updating access lists, parse once if they alr have W, then R -> set flags and handle
        - use the flags we set above, and flags coming from inputs, and write logic
    */

    // find file meta entry:
    sem_wait(&filemeta_list_lock);
    fprintf(stderr, "[DEBUG - NS - client_func.c - ns_addaccess] Got filemeta list lock and for file %s in filemeta hash table\n", filename);
    filemeta_entry* target_file = find_filemeta_in_hash_table(filename);
    if (target_file == NULL){
        // file not found
        sem_post(&filemeta_list_lock);
        dish r_data;
        r_data.sc = FAILURE;
        
        int output_data_offset = 0;
        output_data_offset += sprintf(r_data.data, "File %s does not exist!\n", filename);
        r_data.len = output_data_offset;
        fprintf(stderr, "[DEBUG - NS - client_func.c - ns_addaccess] File %s not found in filemeta hash table, gave up filemeta list lock\n", filename);

        serialize_dish(&r_data, serializer_buffer);
        send(client_socketfd, serializer_buffer, SERIALIZER_BUFFER_SIZE, 0);
        
        return 1;
    }
    // sem_post(&filemeta_list_lock);

    // // check if command is coming from owner
    // sem_wait(&filemeta_list_lock);
    if (strcmp(target_file->owner, username) != 0){
        // not owner
        sem_post(&filemeta_list_lock);
        fprintf(stderr, "[DEBUG - NS - client_func.c - ns_addaccess] User %s is not owner of file %s, gave up filemeta list lock\n", username, filename);
        dish r_data;
        r_data.sc = FAILURE;
        int output_data_offset = 0;
        output_data_offset += sprintf(r_data.data, "Only owner %s can modify access lists of file %s\n", target_file->owner, filename);
        r_data.len = output_data_offset;
        serialize_dish(&r_data, serializer_buffer);
        send(client_socketfd, serializer_buffer, SERIALIZER_BUFFER_SIZE, 0);
        
        return 1;
    }
    sem_post(&filemeta_list_lock);

    // check if user exists:
    sem_wait(&user_list_lock);
    fprintf(stderr, "[DEBUG - NS - client_func.c - ns_addaccess] Got user list lock to find user %s\n", access_reciever_name);
    user_entry* target_user = find_user_in_hash_table(access_reciever_name);
    if (!target_user){
        sem_post(&user_list_lock);
        fprintf(stderr, "[DEBUG - NS - client_func.c - ns_addaccess] User %s not found in user hash table, gave up user list lock\n", access_reciever_name);
        // user does not exist
        dish r_data;
        r_data.sc = FAILURE;
        
        int output_data_offset = 0;
        output_data_offset += sprintf(r_data.data, "User %s does not exist!\n", access_reciever_name);
        r_data.len = output_data_offset;

        serialize_dish(&r_data, serializer_buffer);
        send(client_socketfd, serializer_buffer, SERIALIZER_BUFFER_SIZE, 0);
        
        return 1;
    }
    sem_post(&user_list_lock);
    fprintf(stderr, "[DEBUG - NS - client_func.c - ns_addaccess] User %s found in user hash table, giving up user list lock\n", access_reciever_name);

    // user exists, file exists, command from owner -> proceed to modify access lists
    bool add_read = false;
    bool add_write = false;
    if (strstr(flags, "R") != NULL){
        add_read = true;
    }
    if (strstr(flags, "W") != NULL){
        add_write = true;
    }
    // if add_write, then add read too, if add read add only read

    sem_wait(&filemeta_list_lock);
    sem_wait(&target_file->file_lock);
    if (add_write){
        // first check if user alr has write access
        bool already_has_w_access = false;
        for (int i=0; i<target_file->w_users_count; i++){
            if (strcmp(target_file->write_users[i], access_reciever_name) == 0){
                already_has_w_access = true;
                break;
            }
        }
        if (!already_has_w_access){
            // add to write users
            strncpy(target_file->write_users[target_file->w_users_count++], access_reciever_name, strlen(access_reciever_name));
        }
        // also ensure read access
        bool already_has_r_access = false;
        for (int i=0; i<target_file->r_users_count; i++){
            if (strcmp(target_file->read_users[i], access_reciever_name) == 0){
                already_has_r_access = true;
                break;
            }
        }
        if (!already_has_r_access){
            // add to read users
            strncpy(target_file->read_users[target_file->r_users_count++], access_reciever_name, USERNAME_SIZE);
        }
        
        sem_post(&filemeta_list_lock);
        sem_post(&target_file->file_lock);
        dish r_data;
        r_data.sc = SUCCESS;
        int output_data_offset = 0;
        output_data_offset += sprintf(r_data.data, "Added read and write access for user %s to file %s\n", access_reciever_name, filename);
        r_data.len = output_data_offset;
        serialize_dish(&r_data, serializer_buffer);
        send(client_socketfd, serializer_buffer, SERIALIZER_BUFFER_SIZE, 0);
        
        return 0;
    }
    else if (add_read && !add_write){
        // only add read access
        bool already_has_r_access = false;
        for (int i=0; i<target_file->r_users_count; i++){
            if (strcmp(target_file->read_users[i], access_reciever_name) == 0){
                already_has_r_access = true;
                break;
            }
        }
        if (!already_has_r_access){
            // add to read users
            strncpy(target_file->read_users[target_file->r_users_count++], access_reciever_name, USERNAME_SIZE);
        }
        sem_post(&filemeta_list_lock);
        sem_post(&target_file->file_lock);
        dish r_data;
        r_data.sc = SUCCESS;
        int output_data_offset=0;
        output_data_offset+= sprintf(r_data.data, "Added read only access for user %s to file %s\n", access_reciever_name, filename);
        r_data.len = output_data_offset;
        serialize_dish(&r_data, serializer_buffer);
        send(client_socketfd, serializer_buffer, SERIALIZER_BUFFER_SIZE, 0);
        
        return 0;
    }
    sem_post(&filemeta_list_lock);
    sem_post(&target_file->file_lock);
    return 1;
}

int ns_remaccess(char* input_args, char* username, int client_socketfd){
    if (input_args == NULL || username == NULL) {
        // should never happen since there are parsing checks for these situations on client side
        return 1;
    }

    int input_offset = 0;
    char filename[MAX_FILENAME];
    char access_reciever_name[USERNAME_SIZE];

    if (sscanf(input_args + input_offset, "%255s", filename) != 1) {
        return 1;
    }
    input_offset += (int)strlen(filename) + 1;

    if (sscanf(input_args + input_offset, "%63s", access_reciever_name) != 1) {
        return 1;
    }

    fprintf(stderr, "[DEBUG - NS - client_func.c - ns_remaccess] : remaccess filename %s; target user %s\n", filename, access_reciever_name);

    char serializer_buffer[SERIALIZER_BUFFER_SIZE];
    memset(serializer_buffer, 0, SERIALIZER_BUFFER_SIZE);

    sem_wait(&filemeta_list_lock);
    filemeta_entry* target_file = find_filemeta_in_hash_table(filename);
    if (target_file == NULL){
        dish r_data;
        r_data.sc = FAILURE;
        int output_offset = 0;
        output_offset += sprintf(r_data.data, "File %s does not exist!\n", filename);
        r_data.len = output_offset;
        serialize_dish(&r_data, serializer_buffer);
        send(client_socketfd, serializer_buffer, SERIALIZER_BUFFER_SIZE, 0);
        sem_post(&filemeta_list_lock);
        return 1;
    }
    // sem_post(&filemeta_list_lock);

    // sem_wait(&filemeta_list_lock);
    if (strcmp(target_file->owner, username) != 0){
        dish r_data;
        r_data.sc = FAILURE;
        int output_offset = 0;
        output_offset += sprintf(r_data.data, "Only owner %s can modify access lists of file %s\n", target_file->owner, filename);
        r_data.len = output_offset;
        serialize_dish(&r_data, serializer_buffer);
        send(client_socketfd, serializer_buffer, SERIALIZER_BUFFER_SIZE, 0);
        sem_post(&filemeta_list_lock);
        return 1;
    }
    if (strcmp(target_file->owner, access_reciever_name) == 0){
        dish r_data;
        r_data.sc = FAILURE;
        int output_offset = 0;
        output_offset += sprintf(r_data.data, "Cannot remove owner %s from access lists of file %s\n", access_reciever_name, filename);
        r_data.len = output_offset;
        serialize_dish(&r_data, serializer_buffer);
        send(client_socketfd, serializer_buffer, SERIALIZER_BUFFER_SIZE, 0);
        sem_post(&filemeta_list_lock);
        return 1;
    }
    sem_post(&filemeta_list_lock);

    sem_wait(&user_list_lock);
    user_entry* target_user = find_user_in_hash_table(access_reciever_name);
    if (target_user == NULL){
        dish r_data;
        r_data.sc = FAILURE;
        int output_offset = 0;
        output_offset += sprintf(r_data.data, "User %s does not exist!\n", access_reciever_name);
        r_data.len = output_offset;
        serialize_dish(&r_data, serializer_buffer);
        send(client_socketfd, serializer_buffer, SERIALIZER_BUFFER_SIZE, 0);
        sem_post(&user_list_lock);
        return 1;
    }
    sem_post(&user_list_lock);


    
    bool removed_read = false;
    bool removed_write = false;

    // read access and write access are array - little fucked 
    sem_wait(&target_file->file_lock);
    for (int i = 0; i < target_file->r_users_count; i++){
        if (strcmp(target_file->read_users[i], access_reciever_name) == 0){
            removed_read = true;
            for (int j = i; j < target_file->r_users_count - 1; j++){
                memcpy(target_file->read_users[j], target_file->read_users[j + 1], USERNAME_SIZE);
            }
            if (target_file->r_users_count > 0){
                memset(target_file->read_users[target_file->r_users_count - 1], 0, USERNAME_SIZE);
                target_file->r_users_count--;
            }
            break;
        }
    }

    for (int i = 0; i < target_file->w_users_count; i++){
        if (strcmp(target_file->write_users[i], access_reciever_name) == 0){
            removed_write = true;
            for (int j = i; j < target_file->w_users_count - 1; j++){
                memcpy(target_file->write_users[j], target_file->write_users[j + 1], USERNAME_SIZE);
            }
            if (target_file->w_users_count > 0){
                memset(target_file->write_users[target_file->w_users_count - 1], 0, USERNAME_SIZE);
                target_file->w_users_count--;
            }
            break;
        }
    }
    sem_post(&target_file->file_lock);

    dish r_data;
    int output_offset = 0;
    if (!removed_read && !removed_write){
        r_data.sc = FAILURE;
        output_offset += sprintf(r_data.data, "User %s does not have explicit access to file %s\n", access_reciever_name, filename);
        r_data.len = output_offset;
        serialize_dish(&r_data, serializer_buffer);
        send(client_socketfd, serializer_buffer, SERIALIZER_BUFFER_SIZE, 0);
        return 1;
    }

    r_data.sc = SUCCESS;
    if (removed_read && removed_write){
        output_offset += sprintf(r_data.data, "Removed read and write access for user %s on file %s\n", access_reciever_name, filename);
    }
    else if (removed_write){
        output_offset += sprintf(r_data.data, "Removed write access for user %s on file %s\n", access_reciever_name, filename);
    }
    else{
        output_offset += sprintf(r_data.data, "Removed read access for user %s on file %s\n", access_reciever_name, filename);
    }
    r_data.len = output_offset;
    serialize_dish(&r_data, serializer_buffer);
    send(client_socketfd, serializer_buffer, SERIALIZER_BUFFER_SIZE, 0);
    return 0;
}

int ns_exec(char* data, char* username, int client_socketfd){
    fprintf(stderr, "[DEBUG - NS - client_func.c - ns_exec] : exec called with filename %s by user %s\n", data, username);
    // need to find file on SS, check read access for req user, send exec request to SS, get response
    // exec this file ? pipe output to client socket fd

    // check if file exists
    sem_wait(&filemeta_list_lock);
    filemeta_entry* file_entry = find_filemeta_in_hash_table(data);
    if(file_entry){
        sem_wait(&file_entry->file_lock);
    }
    sem_post(&filemeta_list_lock);
    if (file_entry == NULL){
        // send back a failed dish with message saying file not found
        dish r_data;
        r_data.sc = FAILURE;
        sprintf(r_data.data, "File %s does not exist!\n", data);
        r_data.len = strlen(r_data.data);
        char serializer_buffer[SERIALIZER_BUFFER_SIZE];
        memset(serializer_buffer, 0, SERIALIZER_BUFFER_SIZE);
        serialize_dish(&r_data, serializer_buffer);
        send(client_socketfd, serializer_buffer, SERIALIZER_BUFFER_SIZE, 0);
        return 1;
    }

    // check if user has at least read access or if file is everyone access or if user is owner
    bool has_access = false;
    if (strcmp(file_entry->owner, username) == 0){
        has_access = true;
    }
    else if (file_entry->everyone_has_access){
        has_access = true;
    }
    else {
        for (int i=0; i<file_entry->r_users_count; i++){
            if (strcmp(file_entry->read_users[i], username) == 0){
                has_access = true;
                break;
            }
        }
        if (!has_access){
            for (int i=0; i<file_entry->w_users_count; i++){
                if (strcmp(file_entry->write_users[i], username) == 0){
                    has_access = true;
                    break;
                }
            }
        }
    }
    sem_post(&file_entry->file_lock);

    
    if (!has_access){
        // send back failed dish with message saying no access
        dish r_data;
        r_data.sc = FAILURE;
        sprintf(r_data.data, "User %s does not have access to file %s\n", username, data);
        r_data.len = strlen(r_data.data);
        char serializer_buffer[SERIALIZER_BUFFER_SIZE];
        memset(serializer_buffer, 0, SERIALIZER_BUFFER_SIZE);
        serialize_dish(&r_data, serializer_buffer);
        send(client_socketfd, serializer_buffer, SERIALIZER_BUFFER_SIZE, 0);
        return 1;
    }

    // if user can access this, then check if SS is connected
    int ssid = file_entry->store_id;
    sem_wait(&storage_server_list_lock);
    storage_entry* storage = storage_server_list[ssid];
    sem_wait(&storage->storage_entry_lock);
    if (storage->active == 0){
        // send back failed dish with message saying SS is not connected currently
        dish r_data;
        r_data.sc = FAILURE;
        sprintf(r_data.data, "Storage Server for file %s is currently disconnected. Please try again later.\n", data);
        r_data.len = strlen(r_data.data);
        char serializer_buffer[SERIALIZER_BUFFER_SIZE];
        memset(serializer_buffer, 0, SERIALIZER_BUFFER_SIZE);
        serialize_dish(&r_data, serializer_buffer);
        send(client_socketfd, serializer_buffer, SERIALIZER_BUFFER_SIZE, 0);
        sem_post(&storage->storage_entry_lock);
        sem_post(&storage_server_list_lock);
        return 1;
    }
    int ss_socket_fd = storage->sockfd;
    sem_post(&storage->storage_entry_lock);
    sem_post(&storage_server_list_lock);

    // if SS of this file is connected then, send a SS_EXEC request to the SS to collect file contents
    fprintf(stderr, "[DEBUG - NS - client_func.c - ns_exec] Sending EXEC request to SS %d for file %s\n", ssid, data);
    char serializer_buffer[SERIALIZER_BUFFER_SIZE];
    memset(serializer_buffer, 0, SERIALIZER_BUFFER_SIZE);
    gen_args ss_exec_req;
    ss_exec_req.op = SS_EXECUTE;
    strncpy(ss_exec_req.fname, data, MAX_FILE_NAME);
    serialize_gen_args(&ss_exec_req, serializer_buffer);
    if (send(ss_socket_fd, serializer_buffer, SERIALIZER_BUFFER_SIZE, 0) < 0){
        dish err_resp = {0};
        err_resp.sc = FAILURE;
        snprintf(err_resp.data, MAX_RETURN_DATA, "Failed to request EXEC from storage server for %s\n", data);
        err_resp.len = strlen(err_resp.data);
        memset(serializer_buffer, 0, SERIALIZER_BUFFER_SIZE);
        serialize_dish(&err_resp, serializer_buffer);
        send(client_socketfd, serializer_buffer, SERIALIZER_BUFFER_SIZE, 0);
        return 1;
    }

    char temp_template[] = "/tmp/ns_execXXXXXX";
    int temp_fd = mkstemp(temp_template);
    if (temp_fd == -1){
        dish err_resp = {0};
        err_resp.sc = FAILURE;
        snprintf(err_resp.data, MAX_RETURN_DATA, "Failed to create temp file for EXEC operation\n");
        err_resp.len = strlen(err_resp.data);
        memset(serializer_buffer, 0, SERIALIZER_BUFFER_SIZE);
        serialize_dish(&err_resp, serializer_buffer);
        send(client_socketfd, serializer_buffer, SERIALIZER_BUFFER_SIZE, 0);
        return 1;
    }

    bool recv_failed = false;
    bool failure_sent = false;
    while (1) {
        dish ss_response;
        char ss_buffer[SERIALIZER_BUFFER_SIZE];
        memset(&ss_response, 0, sizeof(dish));
        memset(ss_buffer, 0, SERIALIZER_BUFFER_SIZE);
        int bytes_recved = recv(ss_socket_fd, ss_buffer, SERIALIZER_BUFFER_SIZE, MSG_WAITALL);
        if (bytes_recved <= 0) {
            fprintf(stderr, "\n[ERROR - NS - client_func.c - ns_exec] storage server disconnected unexpectedly.\n");
            dish err_resp = (dish){0};
            err_resp.sc = FAILURE;
            snprintf(err_resp.data, MAX_RETURN_DATA, "Storage server disconnected while streaming EXEC file\n");
            err_resp.len = strlen(err_resp.data);
            memset(serializer_buffer, 0, SERIALIZER_BUFFER_SIZE);
            serialize_dish(&err_resp, serializer_buffer);
            send(client_socketfd, serializer_buffer, SERIALIZER_BUFFER_SIZE, 0);
            failure_sent = true;
            recv_failed = true;
            break;
        }

        deserialize_dish(ss_buffer, &ss_response);
        if (ss_response.sc == FAILURE) {
            recv_failed = true;
            failure_sent = true;
            memset(serializer_buffer, 0, SERIALIZER_BUFFER_SIZE);
            serialize_dish(&ss_response, serializer_buffer);
            send(client_socketfd, serializer_buffer, SERIALIZER_BUFFER_SIZE, 0);
            break;
        }

        if (ss_response.len == 0) {
            break;
        }

        size_t remaining = ss_response.len;
        const char* chunk_ptr = ss_response.data;
        while (remaining > 0) {
            ssize_t written = write(temp_fd, chunk_ptr, remaining);
            if (written <= 0) {
                dish err_resp = (dish){0};
                err_resp.sc = FAILURE;
                snprintf(err_resp.data, MAX_RETURN_DATA, "Failed writing EXEC payload to temp file\n");
                err_resp.len = strlen(err_resp.data);
                memset(serializer_buffer, 0, SERIALIZER_BUFFER_SIZE);
                serialize_dish(&err_resp, serializer_buffer);
                send(client_socketfd, serializer_buffer, SERIALIZER_BUFFER_SIZE, 0);
                failure_sent = true;
                recv_failed = true;
                break;
            }
            remaining -= (size_t)written;
            chunk_ptr += written;
        }

        if (recv_failed) {
            break;
        }
    }

    if (recv_failed) {
        close(temp_fd);
        unlink(temp_template);
        if (!failure_sent){
            dish err_resp = {0};
            err_resp.sc = FAILURE;
            snprintf(err_resp.data, MAX_RETURN_DATA, "EXEC operation failed while receiving file contents\n");
            err_resp.len = strlen(err_resp.data);
            memset(serializer_buffer, 0, SERIALIZER_BUFFER_SIZE);
            serialize_dish(&err_resp, serializer_buffer);
            send(client_socketfd, serializer_buffer, SERIALIZER_BUFFER_SIZE, 0);
        }
        return 1;
    }

    fsync(temp_fd);
    close(temp_fd);
    if (chmod(temp_template, 0700) != 0){
        unlink(temp_template);
        dish err_resp = {0};
        err_resp.sc = FAILURE;
        snprintf(err_resp.data, MAX_RETURN_DATA, "Failed to mark temp EXEC file executable\n");
        err_resp.len = strlen(err_resp.data);
        memset(serializer_buffer, 0, SERIALIZER_BUFFER_SIZE);
        serialize_dish(&err_resp, serializer_buffer);
        send(client_socketfd, serializer_buffer, SERIALIZER_BUFFER_SIZE, 0);
        return 1;
    }

    FILE* exec_pipe = popen(temp_template, "r");
    if (exec_pipe == NULL){
        unlink(temp_template);
        dish err_resp = {0};
        err_resp.sc = FAILURE;
        snprintf(err_resp.data, MAX_RETURN_DATA, "Failed to execute file %s on Name Server\n", data);
        err_resp.len = strlen(err_resp.data);
        memset(serializer_buffer, 0, SERIALIZER_BUFFER_SIZE);
        serialize_dish(&err_resp, serializer_buffer);
        send(client_socketfd, serializer_buffer, SERIALIZER_BUFFER_SIZE, 0);
        return 1;
    }

    bool stream_error = false;
    char exec_buffer[MAX_RETURN_DATA];
    dish stream_chunk;
    memset(&stream_chunk, 0, sizeof(stream_chunk));
    while (!stream_error) {
        size_t bytes_read = fread(exec_buffer, 1, sizeof(exec_buffer), exec_pipe);
        if (bytes_read == 0) {
            if (feof(exec_pipe)) {
                break;
            }
            if (ferror(exec_pipe)) {
                stream_error = true;
            }
            continue;
        }

        memset(&stream_chunk, 0, sizeof(stream_chunk));
        stream_chunk.sc = SUCCESS;
        stream_chunk.len = (uint32_t)bytes_read;
        memcpy(stream_chunk.data, exec_buffer, bytes_read);
        char exec_serializer[SERIALIZER_BUFFER_SIZE];
        memset(exec_serializer, 0, SERIALIZER_BUFFER_SIZE);
        serialize_dish(&stream_chunk, exec_serializer);
        if (send(client_socketfd, exec_serializer, SERIALIZER_BUFFER_SIZE, 0) < 0){
            stream_error = true;
            break;
        }
    }

    int exec_status = pclose(exec_pipe);
    unlink(temp_template);

    if (stream_error || exec_status == -1 || !WIFEXITED(exec_status) || WEXITSTATUS(exec_status) != 0){
        dish err_resp = {0};
        err_resp.sc = FAILURE;
        if (stream_error){
            snprintf(err_resp.data, MAX_RETURN_DATA, "Failed to stream EXEC output to client\n");
        }
        else {
            snprintf(err_resp.data, MAX_RETURN_DATA, "Execution exited with status %d\n", WIFEXITED(exec_status) ? WEXITSTATUS(exec_status) : -1);
        }
        err_resp.len = strlen(err_resp.data);
        memset(serializer_buffer, 0, SERIALIZER_BUFFER_SIZE);
        serialize_dish(&err_resp, serializer_buffer);
        send(client_socketfd, serializer_buffer, SERIALIZER_BUFFER_SIZE, 0);
        return 1;
    }

    dish stop_resp = {0};
    stop_resp.sc = SUCCESS;
    stop_resp.len = 0;
    memset(serializer_buffer, 0, SERIALIZER_BUFFER_SIZE);
    serialize_dish(&stop_resp, serializer_buffer);
    send(client_socketfd, serializer_buffer, SERIALIZER_BUFFER_SIZE, 0);

    // exec completed successfully
    return 0;

}