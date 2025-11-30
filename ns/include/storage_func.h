#ifndef STORAGE_FUNC_H
#define STORAGE_FUNC_H

#include  "ns_client.h"
#include  "client_func.h"
#include "../shared/all_com.h"
#include "../shared/client_ns_com.h"
#include "../lib/macros.h"
#include "../lib/shared.h"
#include "./include/ns_client.h"
#include "../hashing.h"
#include "../client/serializing.h"
#include "../storage/include/storage_api.h"


void create_new_file_entries_on_registration(storage_entry* new_entry, int storage_sockfd);

void update_file_entries_on_reregistration(storage_entry* existing_entry, int storage_sockfd);

file_stats* request_for_file_stats(int storage_sockfd, char* filename, file_stats* stats);

storage_entry* load_balancer(); // finds currently active server with least number of files



#endif