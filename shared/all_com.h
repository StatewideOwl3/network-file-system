#ifndef ALL_COM_H
#define ALL_COM_H

#include <time.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <stdbool.h>
#include <semaphore.h>
#include <sys/types.h>

#include "../lib/macros.h"
#include "../lib/shared.h"
#include "client_ns_com.h"

typedef struct filemeta_entry{
    char filename[MAX_FILENAME];
    char owner[USERNAME_SIZE];
    sem_t file_lock; // lock for this filemeta entry for array accesses...
    char read_users[MAX_USERS][USERNAME_SIZE];
    int r_users_count;
    char write_users[MAX_USERS][USERNAME_SIZE];
    int w_users_count;
    int store_id;
    time_t create_time;
    time_t last_access;
    char last_access_user[USERNAME_SIZE];
    bool everyone_has_access;
    int filesize;
    int word_count;
    int char_count;
    struct filemeta_entry* next; // to handle collisions in hashing
} filemeta_entry;

typedef struct user_entry{
    char username[USERNAME_SIZE];
    int active; // 1 if currently connected, 0 if disconnected
    struct user_entry* next;
} user_entry;

typedef struct storage_entry{
    ss_registration_data* reg_data;
    struct sockaddr_in server_addr;
    int active; // 1 if currently connected, 0 if disconnected
    sem_t storage_entry_lock;
    int sockfd; // socket fd to communicate with this storage server // need to update everytime it connects!
} storage_entry;

extern filemeta_entry* filemeta_hash_table[MAX_FILES];
extern user_entry* user_entry_hash_table[MAX_USERS]; // each entry has  a user_entry struct. if collisions occur LL the same index ones...
extern storage_entry* storage_server_list[MAX_STORAGE];

extern int current_store_id;
extern int current_user_no; // total registered users - connected + disconnected
extern int current_file_no; // temp required, while storing as linear list
extern int current_load_balancer;

extern sem_t filemeta_list_lock;
extern sem_t user_list_lock;
extern sem_t storage_server_list_lock;

typedef enum {
    SUCCESS=0,
    FAILURE=1
} Status;

typedef struct{
    Status sc;
    char data[MAX_RETURN_DATA];
    uint32_t len;
} dish;

typedef struct file_stats{
    char filename[MAX_FILENAME];
    int filesize;
    int word_count;
    int char_count;
} file_stats;


#endif