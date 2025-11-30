#ifndef SERIALIZING_H
#define SERIALIZING_H

#include "../lib/shared.h"
#include "../lib/macros.h"
#include "../shared/all_com.h"
#include "../shared/client_ns_com.h"
#include "../storage/include/util.h"
#include "../storage/include/storage_api.h"


void serialize_client_ns_registration_data( client_ns_registration_data_t* reg_data, char* serializer_buffer);

void deserialize_dish(char* serializer_buffer, dish* response);

void serialize_dish(dish* r_data, char* serializer_buffer);

void serialize_client_input(client_op* input, char* serializer_buffer);

void deserialize_client_op(char* serializer_buffer, client_op* input);

void deserialize_client_ns_registration_data(char* serializer_buffer, client_ns_registration_data_t* reg_data);

void serialize_ss_registration_data(ss_registration_data* reg_data, char* serializer_buffer);

void deserialize_ss_registration_data(char* serializer_buffer, ss_registration_data* reg_data);

void deserialize_gen_args(char* serializer_buffer, gen_args* args);

void serialize_gen_args(gen_args* args, char* serializer_buffer);

void serialize_file_stats(file_stats* stats, char* serializer_buffer);

void deserialize_file_stats(char* serializer_buffer, file_stats* stats);

#endif