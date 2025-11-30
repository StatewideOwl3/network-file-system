#ifndef HASHING_H
#define HASHING_H

#include  "ns_client.h"
#include  "client_func.h"
#include "../shared/all_com.h"
#include "../shared/client_ns_com.h"
#include "../lib/macros.h"
#include "../lib/shared.h"
#include "./include/ns_client.h"

int hash_string(char* string, int table_size);

int insert_user_into_hash_table(user_entry* new_entry); // heap alloc memory for user_entry and do?

int insert_filemeta_into_hash_table(filemeta_entry* new_entry); // heap alloc memory for filemeta and do?

int remove_filemeta_from_hash_table(char* filename); // heap de-alloc memory for filemeta and do?

user_entry* find_user_in_hash_table(char* username);

filemeta_entry* find_filemeta_in_hash_table(char* filename);


#endif