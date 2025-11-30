#include "serializing.h"

void serialize_client_ns_registration_data( client_ns_registration_data_t* reg_data, char* serializer_buffer){
    // username and then port
    int network_ss_port = htonl(reg_data->ss_port); // convert to network byte order before placing in buffer
    int input_offset = 0;
    memcpy(serializer_buffer + input_offset, reg_data->username, USERNAME_SIZE);
    input_offset += USERNAME_SIZE;
    memcpy(serializer_buffer + input_offset, &network_ss_port, sizeof(int));
}

void deserialize_dish(char* serializer_buffer, dish* response){
    memset(response, 0, sizeof(dish));
    // status code, data, len
    int output_offset = 0;
    memcpy(&response->sc, serializer_buffer + output_offset, sizeof(Status));
    response->sc = ntohl(response->sc);
    output_offset += sizeof(Status);
    memcpy(response->data, serializer_buffer + output_offset, MAX_RETURN_DATA);
    output_offset += MAX_RETURN_DATA;
    int network_len;
    memcpy(&network_len, serializer_buffer + output_offset, sizeof(int));
    response->len = ntohl(network_len);
}

void serialize_dish(dish* r_data, char* serializer_buffer){
    memset(serializer_buffer, 0, SERIALIZER_BUFFER_SIZE);
    // sc, data, len
    int output_offset = 0;
    int network_sc = htonl((int)r_data->sc);
    memcpy(serializer_buffer + output_offset, &network_sc, sizeof(int));
    output_offset += sizeof(int);
        memcpy(serializer_buffer + output_offset, r_data->data, MAX_RETURN_DATA);
    output_offset += MAX_RETURN_DATA;
    int network_len = htonl(r_data->len);
    memcpy(serializer_buffer + output_offset, &network_len, sizeof(int));
}

void serialize_client_input(client_op* input, char* serializer_buffer){
    // op code, data
    memset(serializer_buffer, 0, SERIALIZER_BUFFER_SIZE);
    int input_offset = 0;
    int network_op = htonl((int)input->op);
    memcpy(serializer_buffer + input_offset, &network_op, sizeof(int));
    input_offset += sizeof(int);
        memcpy(serializer_buffer + input_offset, input->data, MAX_CLIENT_DATA);
}

void deserialize_client_ns_registration_data(char* serializer_buffer, client_ns_registration_data_t* reg_data){
    int output_offset = 0;
    memcpy(reg_data->username, serializer_buffer + output_offset, USERNAME_SIZE);
    output_offset += USERNAME_SIZE;
    int network_ss_port;
    memcpy(&network_ss_port, serializer_buffer + output_offset, sizeof(int));
    reg_data->ss_port = ntohl(network_ss_port);
}

void deserialize_client_op(char* serializer_buffer, client_op* input){
    int output_offset = 0;
    int network_op;
    memcpy(&network_op, serializer_buffer + output_offset, sizeof(int));
    input->op = ntohl(network_op);
    output_offset += sizeof(int);
    memcpy(input->data, serializer_buffer + output_offset, MAX_CLIENT_DATA);
}

void serialize_ss_registration_data(ss_registration_data* reg_data, char* serializer_buffer){
    memset(serializer_buffer, 0, SERIALIZER_BUFFER_SIZE);
    int output_offset = 0;
    // ss_id, port_for_client, file_count, filenames
    int32_t net_ss_id = htonl(reg_data->ss_id);
    memcpy(serializer_buffer + output_offset, &net_ss_id, sizeof(int32_t));
    output_offset += sizeof(int32_t);

    int32_t net_port_for_client = htonl(reg_data->port_for_client);
    memcpy(serializer_buffer + output_offset, &net_port_for_client, sizeof(int32_t));
    output_offset += sizeof(int32_t);

    int32_t net_file_count = htonl(reg_data->file_count);
    memcpy(serializer_buffer + output_offset, &net_file_count, sizeof(int32_t));
    output_offset += sizeof(int32_t);

    for (int i = 0; i < reg_data->file_count; i++) {
        memcpy(serializer_buffer + output_offset, reg_data->filenames[i], MAX_FILENAME);
        output_offset += MAX_FILENAME;
    }
}

void deserialize_ss_registration_data(char* serializer_buffer, ss_registration_data* reg_data){
    memset(reg_data, 0, sizeof(ss_registration_data));
    int output_offset = 0;
    int32_t net_ss_id;
    memcpy(&net_ss_id, serializer_buffer + output_offset, sizeof(int32_t));
    reg_data->ss_id = ntohl(net_ss_id);
    output_offset += sizeof(int32_t);

    int32_t net_port_for_client;
    memcpy(&net_port_for_client, serializer_buffer + output_offset, sizeof(int32_t));
    reg_data->port_for_client = ntohl(net_port_for_client);
    output_offset += sizeof(int32_t);

    int32_t net_file_count;
    memcpy(&net_file_count, serializer_buffer + output_offset, sizeof(int32_t));
    reg_data->file_count = ntohl(net_file_count);
    output_offset += sizeof(int32_t);

    for (int i = 0; i < reg_data->file_count; i++) {
        memcpy(reg_data->filenames[i], serializer_buffer + output_offset, MAX_FILENAME);
        output_offset += MAX_FILENAME;
    }
}


void deserialize_gen_args(char* serializer_buffer, gen_args* args){
    memset(args, 0, sizeof(gen_args));
    int output_offset = 0;
    int32_t net_op;
    memcpy(&net_op, serializer_buffer + output_offset, sizeof(int32_t));
    args->op = (Storage_op)ntohl(net_op);
    output_offset += sizeof(int32_t);
    memcpy(args->fname, serializer_buffer + output_offset, MAX_FILE_NAME);
}

void serialize_gen_args(gen_args* args, char* serializer_buffer){
    memset(serializer_buffer, 0, SERIALIZER_BUFFER_SIZE);
    int input_offset = 0;
    int32_t net_op = htonl((int32_t)args->op);
    memcpy(serializer_buffer + input_offset, &net_op, sizeof(int32_t));
    input_offset += sizeof(int32_t);
    memcpy(serializer_buffer + input_offset, args->fname, MAX_FILE_NAME);
}

void serialize_file_stats(file_stats* stats, char* serializer_buffer){
    // fname, fsize, word count, char count
    memset(serializer_buffer, 0, SERIALIZER_BUFFER_SIZE);
    int input_offset = 0;
        memcpy(serializer_buffer + input_offset, stats->filename, MAX_FILENAME);
    input_offset += MAX_FILENAME;
    int32_t net_filesize = htonl(stats->filesize);
    memcpy(serializer_buffer + input_offset, &net_filesize, sizeof(int32_t));
    input_offset += sizeof(int32_t);
    int32_t net_word_count = htonl(stats->word_count);
    memcpy(serializer_buffer + input_offset, &net_word_count, sizeof(int32_t));
    input_offset += sizeof(int32_t);
    int32_t net_char_count = htonl(stats->char_count);
    memcpy(serializer_buffer + input_offset, &net_char_count, sizeof(int32_t));
}

void deserialize_file_stats(char* serializer_buffer, file_stats* stats){
    memset(stats, 0, sizeof(file_stats));
    int output_offset = 0;
        memcpy(stats->filename, serializer_buffer + output_offset, MAX_FILENAME);
    output_offset += MAX_FILENAME;
    int32_t net_filesize;
    memcpy(&net_filesize, serializer_buffer + output_offset, sizeof(int32_t));
    stats->filesize = ntohl(net_filesize);
    output_offset += sizeof(int32_t);
    int32_t net_word_count;
    memcpy(&net_word_count, serializer_buffer + output_offset, sizeof(int32_t));
    stats->word_count = ntohl(net_word_count);
    output_offset += sizeof(int32_t);
    int32_t net_char_count;
    memcpy(&net_char_count, serializer_buffer + output_offset, sizeof(int32_t));
    stats->char_count = ntohl(net_char_count);
}


