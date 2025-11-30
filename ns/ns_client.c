#include "all_com.h"
#include "client_ns_com.h"
#include "ns_client.h"
#include "client_func.h"
#include "macros.h"
#include "../client/serializing.h"
#include <string.h>
#include "hashing.h"
#include "./include/storage_func.h"

filemeta_entry* filemeta_hash_table[MAX_FILES] = {0}; // list for all files - contains all data about a file
user_entry* user_entry_hash_table[MAX_USERS] = {0}; // list of usernames of currently registered users
storage_entry* storage_server_list[MAX_STORAGE] = {0}; // array of pointers to ss_registration_data structs
int current_store_id = 0;
int current_user_no = 0;
int current_file_no = 0; // temp required, while storing as linear list
int current_load_balancer = 0; // to do simple round robin among storage servers

sem_t filemeta_list_lock;
sem_t user_list_lock;
sem_t storage_server_list_lock;

void* handle_clients(void* arg){
    pthread_detach(pthread_self());
    client_thread_args* args = (client_thread_args*)arg;
    
    // has fd, index in pthread array, client_addr struct
    struct sockaddr_in* temp = (struct sockaddr_in*)args->client_addr;
    fprintf(stderr, "[DEBUG - NS - ns_client.c] - handling client using socket fd %d; at port %d and address %s\n", args->fd, ntohs(temp->sin_port), inet_ntoa(temp->sin_addr));

    // CLIENT SENDS A REGSITRATION DATA STRUCT FIRST THING AFTER CONNECTING
    // recieve into a buffer, deserialize into the reg struct

    user_registration:
    char serializer_buffer[SERIALIZER_BUFFER_SIZE] = {0};
    recv(args->fd, serializer_buffer, SERIALIZER_BUFFER_SIZE, MSG_WAITALL);
    client_ns_registration_data_t registration_data;
    memset(&registration_data, 0, sizeof(client_ns_registration_data_t));
    deserialize_client_ns_registration_data(serializer_buffer, &registration_data);
    char* username = registration_data.username;
    fprintf(stderr, "[DEBUG - NS - ns_client.c] - received registration data: username - %s; cli side ss_port - %d\n", registration_data.username, registration_data.ss_port);
    
    // check if username already exists by accessing the user_list_lock arr
    bool existing_user = false;
    sem_wait(&user_list_lock);
    user_entry* curr_entry;
    // CANNOT PASS POINTER TO HASH FUNCTION AS IT MODIFIES THE STRING!!!
    int user_index = hash_string(username, MAX_USERS);
    fprintf(stderr, "[DEBUG - NS - ns_client.c] - checking for existing username at index %d\n", user_index);
    curr_entry = user_entry_hash_table[user_index];
    while (curr_entry != NULL){
        if (strcmp(curr_entry->username, username) == 0){
            existing_user = true;
            // legit user re-registering after disconnect
            if (curr_entry->active == 0){
                curr_entry->active = 1; // mark user as active again
                dish r_data;
                r_data.sc = SUCCESS;
                r_data.len = 0;
                sprintf(r_data.data, "Welcome back %s!\n", username);
                serialize_dish(&r_data, serializer_buffer);
                send(args->fd, serializer_buffer, SERIALIZER_BUFFER_SIZE, 0);
                break;
            }
            else{
                // let user know to re-register with different username
                dish r_data;
                r_data.sc = FAILURE;
                r_data.len = 0;
                sprintf(r_data.data, "Username %s already taken! Please re-register with different username.\n", username);
                serialize_dish(&r_data, serializer_buffer);
                send(args->fd, serializer_buffer, SERIALIZER_BUFFER_SIZE, 0);
                sem_post(&user_list_lock);
                goto user_registration;
            }
            
        }
        curr_entry = curr_entry->next;
    }
    sem_post(&user_list_lock);
    
        // if username is indeed unique, add to user list, ensure to lock it
    if (!existing_user){
        user_entry* new_entry = (user_entry*)malloc(sizeof(user_entry));
        strncpy(new_entry->username, username, USERNAME_SIZE);
        new_entry->next = NULL;
        new_entry->active = 1; // mark user as active
        sem_wait(&user_list_lock);
        fprintf(stderr, "[DEBUG - NS - ns_client.c] - registering new user: %s\n", username);
        if (insert_user_into_hash_table(new_entry) != 0){
            fprintf(stderr, "[ERROR - NS - ns_client.c] Error inserting new user entry\n");
        }
        current_user_no++;
        sem_post(&user_list_lock);
        
        // let user know they are registered successfully
        dish r_data;
        r_data.sc = SUCCESS;
        r_data.len = 0;
        r_data.data[0] = '\0';
        serialize_dish(&r_data, serializer_buffer);
        fprintf(stderr, "[DEBUG - NS - ns_client.c] - sending registration success response to client...\n");
        send(args->fd, serializer_buffer, SERIALIZER_BUFFER_SIZE, 0);
    }

    client_op op;

    // once user is registered, they enter a loop of sending client_op structs
    // client_op structs have an OP code and a char data buffer
    // op code tells us kind of op, data buffer tells us args/..? null string sep args based on op type!!!
    memset(serializer_buffer, 0, SERIALIZER_BUFFER_SIZE);
    int bytes_rcvd = recv(args->fd, serializer_buffer, SERIALIZER_BUFFER_SIZE, MSG_WAITALL);
    if (bytes_rcvd <= 0){
        fprintf(stderr, "[ERROR - NS - ns_client.c] Error receiving client_op from client %s. Closing connection.\n", username);
        sem_wait(&user_list_lock);
        // mark user as inactive
        user_entry* curr_entry;
        int user_index = hash_string(username, MAX_USERS);
        curr_entry = user_entry_hash_table[user_index];
        while (curr_entry != NULL){
            if (strcmp(curr_entry->username, username) == 0){
                curr_entry->active = 0;
                break;
            }
            curr_entry = curr_entry->next;
        }
        sem_post(&user_list_lock);
        
        // make this thread available
        close(args->fd);
        free(args->client_addr);
        free(args);
        return NULL;
    }

    do{
        deserialize_client_op(serializer_buffer, &op);
        switch(op.op){
            case VIEW:{
                ns_view(op.data, username, args->fd);
                break;
            }
            case READ:{
                // filename, request user, socket to reply to
                ns_read(op.data, username, args->fd);
                break;
            }
            case CREATE:{
                ns_create(op.data, username, args->fd);
                break;
            }
            case WRITE:{
                ns_write(op.data, username, args->fd);
                break;
            }
            case UNDO:{
                ns_undo(op.data, username, args->fd);
                break;
            }
            case INFO:{
                ns_info(op.data, username, args->fd);
                break;
            }
            case DELETE:{
                ns_delete(op.data, username, args->fd);
                break;
            }
            case STREAM:{
                ns_stream(op.data, username, args->fd);
                break;
            }
            case LIST:{
                ns_list(args->fd);
                break;
            }
            case ADDACCESS:{
                ns_addaccess(op.data, username, args->fd);
                break;
            }
            case REMACCESS:{
                ns_remaccess(op.data, username, args->fd);
                break;
            }
            case EXEC:{
                ns_exec(op.data, username, args->fd);
                break;
            }
            case EXIT:{
                close(args->fd);
                free(args->client_addr);
                sem_wait(&user_list_lock);
                // mark user as inactive
                user_entry* curr_entry;
                int user_index = hash_string(username, MAX_USERS);
                curr_entry = user_entry_hash_table[user_index];
                while (curr_entry != NULL){
                    if (strcmp(curr_entry->username, username) == 0){
                        curr_entry->active = 0;
                        break;
                    }
                    curr_entry = curr_entry->next;
                }
                sem_post(&user_list_lock);
                free(args);
                return NULL;
            }
        }
        memset(serializer_buffer, 0, SERIALIZER_BUFFER_SIZE);
    }while(recv(args->fd, serializer_buffer, SERIALIZER_BUFFER_SIZE, MSG_WAITALL));
    
    close(args->fd);
    free(args->client_addr);
    free(args);
    return NULL;
}


void* handle_ss(void* arg){
    pthread_detach(pthread_self());
    client_thread_args* args = (client_thread_args*)arg;
    // has fd, index in pthread array, client_addr struct
    struct sockaddr_in* temp = (struct sockaddr_in*)args->client_addr;
    fprintf(stderr, "[DEBUG - NS - ns_client.c] - handling storage server using socket fd %d; at port %d and address %s\n", args->fd, ntohs(temp->sin_port), inet_ntoa(temp->sin_addr));
    // temp has IP info to send to client when needed

    // SS SENDS A REGSITRATION DATA STRUCT SECOND THING AFTER CONNECTING (first thing is "SS_INIT" string)
    // recieve into a buffer, deserialize into the reg struct
    char serializer_buffer[SERIALIZER_BUFFER_SIZE] = {0};
    recv(args->fd, serializer_buffer, SERIALIZER_BUFFER_SIZE, MSG_WAITALL);
    ss_registration_data* registration_data = (ss_registration_data*)malloc(sizeof(ss_registration_data));
    deserialize_ss_registration_data(serializer_buffer, registration_data);
    int ss_id = registration_data->ss_id;
    fprintf(stderr, "[DEBUG - NS - ns_client.c] - received registration data: ss_id - %d; port_for_client - %d; file_count - %d\n", registration_data->ss_id, registration_data->port_for_client, registration_data->file_count);
    fprintf(stderr, "[DEBUG - NS - ns_client.c] - files stored on SS:\n");
    for (int i = 0; i < registration_data->file_count; i++) {
        fprintf(stderr, "   %s\n", registration_data->filenames[i]);
    }

    // if the ss_id is -1 it means it is a NEW ss. we need to give it an ID
    if (ss_id == -1){
        // create and populate new server entry struct to add to list of registered servers
        storage_entry* new_entry = (storage_entry*)malloc(sizeof(storage_entry));
        new_entry->active = 1;
        new_entry->reg_data = registration_data;
        new_entry->server_addr = *temp;
        new_entry->sockfd = args->fd;
        sem_init(&new_entry->storage_entry_lock, 0, 1);

        fprintf(stderr, "[DEBUG - NS - ns_client.c] - registering new storage server with assigned ss_id %d\n", current_store_id);
        sem_wait(&storage_server_list_lock);
        sem_wait(&new_entry->storage_entry_lock);
        new_entry->reg_data->ss_id = current_store_id;
        storage_server_list[current_store_id++] = new_entry;
        sem_post(&new_entry->storage_entry_lock);
        sem_post(&storage_server_list_lock);

        // send_meta function immeadiately expects us to send this back:
        int32_t net_ss_id = htonl(registration_data->ss_id);
        send(args->fd, &net_ss_id, sizeof(net_ss_id), 0);

        // update filemeta entries to reflect new storage server - FROM WHERE WILL I GET ALL THIS INFO >?!!?!?!?
        // only META files exist now since NEW SS is connecting:
        create_new_file_entries_on_registration(new_entry, args->fd);
        // above function will query SS API for each file and get its FILE STATS and create filemeta entries and add to list accordingly
    }

    // if ss_id >= 0, it means it is a RE-REGISTERING ss. we need to update its info
    if (ss_id >= 0){
        sem_wait(&storage_server_list_lock);
        storage_entry* existing_entry = storage_server_list[ss_id];
        existing_entry->reg_data->port_for_client = registration_data->port_for_client;
        existing_entry->reg_data->file_count = registration_data->file_count;
        existing_entry->sockfd = args->fd;
        for (int i = 0; i < registration_data->file_count; i++) {
            strncpy(existing_entry->reg_data->filenames[i], registration_data->filenames[i], MAX_FILENAME);
        }
        existing_entry->active = 1; // mark as active
        sem_post(&storage_server_list_lock);
        
        // send back ss id to ss as it expects it
        int32_t net_ss_id = htonl(registration_data->ss_id);
        send(args->fd, &net_ss_id, sizeof(net_ss_id), 0);
        update_file_entries_on_reregistration(existing_entry, args->fd);
    }
    // everything is now SETUP and ss is registered/ re-registered

    // do while loop to listen to ss and handle it till it exists?
    // TO DO // DO WE NEED THIS? NS ->< SS talk to each other during the specified operations???
    
    // free bitmap and thread avail
    free(args->client_addr);   
    free(args); 
    return NULL;
}

void init_sems(){
    //locks
    sem_init(&filemeta_list_lock, 0, 1);
    sem_init(&user_list_lock, 0, 1);
    sem_init(&storage_server_list_lock, 0, 1);
    return;
}

int main(int argc, char** argv){
    if(argc < 2){
        fprintf(stderr, "usage ./ns_client <port>\n");
        exit(1);
    }

    current_file_no = 2;

    // // pseudo files created for testing
    // filemeta_entry* testfile0_entry = (filemeta_entry*)malloc(sizeof(filemeta_entry));
    // strcpy(testfile0_entry->filename, "testfile0");
    // strcpy(testfile0_entry->read_users[0], "sai");
    // strcpy(testfile0_entry->owner, "sai");
    // testfile0_entry->r_users_count = 1;
    // int index0 = hash_string("testfile0", MAX_FILES);
    // filemeta_hash_table[index0] = testfile0_entry;

    // filemeta_entry* testfile1_entry = (filemeta_entry*)malloc(sizeof(filemeta_entry));
    // strcpy(testfile1_entry->filename, "testfile1");
    // strcpy(testfile1_entry->read_users[0], "sai");
    // strcpy(testfile1_entry->read_users[1], "kapil");
    // strcpy(testfile1_entry->owner, "kapil");
    // testfile1_entry->r_users_count = 2;
    // int index1 = hash_string("testfile1", MAX_FILES);
    // filemeta_hash_table[index1] = testfile1_entry;
    
    // sems for: filemeta list, user list, thread bitmap, pthread array of threads
    init_sems();
    int serverSocket, newSocket;
    struct sockaddr_in serverAddr;
    pthread_t client_thread;
    socklen_t addr_size;

    serverSocket = socket(AF_INET, SOCK_STREAM, 0);
    serverAddr.sin_addr.s_addr = INADDR_ANY;
    serverAddr.sin_family = AF_INET;
    serverAddr.sin_port = htons(atoi(argv[1]));

    if(bind(serverSocket, (struct sockaddr *)&serverAddr, sizeof(serverAddr)) != 0){
        fprintf(stderr, "bind failed\n");
        exit(1);
    }

    if(listen(serverSocket, MAX_BACKLOG) != 0){
        fprintf(stderr, "listen failed\n");
        exit(1);
    }

    while(1){
        // create a struct to store incoming client info
        struct sockaddr_storage* serverStorage = (struct sockaddr_storage*)malloc(sizeof(struct sockaddr_storage));
        addr_size = sizeof(struct sockaddr_storage);
        // accept fills in the serverStorage struct with client info
        newSocket = accept(serverSocket, (struct sockaddr *)serverStorage, &addr_size);
        
        struct sockaddr_in* temp = (struct sockaddr_in*)serverStorage;
        fprintf(stderr, "[DEBUG - NS - ns_client.c] - new connection info: port - %d; address - %s;\n", ntohs(temp->sin_port), inet_ntoa(temp->sin_addr));
        if(newSocket < 0){
            fprintf(stderr, "accept failed\n");
            exit(1);
        }
        client_thread_args* client_args = (client_thread_args*)malloc(sizeof(client_thread_args));
        client_args->fd = newSocket;
        client_args->client_addr = serverStorage; // remember to free this
        // create this selected thread, send it the client args and let it handle the client
        
        // need to id if the connection is from a ss or a cli. make them send an INIT packet id-ing themselves and branch into threads based on this:
        const size_t INIT_ID_LEN = sizeof("CL_INIT"); // includes null terminator
        char id[INIT_ID_LEN];
        memset(id, 0, INIT_ID_LEN);
        ssize_t id_bytes = recv(newSocket, id, INIT_ID_LEN, MSG_WAITALL); // read exact init id length
        if (id_bytes <= 0) {
            fprintf(stderr, "[ERROR - NS - ns_client.c] failed to read init string from client on socket %d; bytes=%zd\n", newSocket, id_bytes);
            close(newSocket);
            free(serverStorage);
            // Return this thread slot to the bitmap and signal availability
            continue; // go accept next connection
        }
        if (strcmp(id, "SS_INIT") == 0){
            pthread_create(&client_thread, NULL, &handle_ss, client_args);
        } 
        else if (strcmp(id, "CL_INIT") == 0) {
            pthread_create(&client_thread, NULL, &handle_clients, client_args);
        }
    }

    return 0;
}