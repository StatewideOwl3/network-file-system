// #define _XOPEN_SOURCE 700
// #define _GNU_SOURCE

#include "../lib/shared.h"
#include "../lib/macros.h"
#include "input.h"
#include "utils.h"
#include "serializing.h"

// We need these to communicate with the Storage Server
#include "../storage/include/storage_api.h" // For gen_args and Storage_op
#include <netinet/in.h> // For htons


int main(int argc, char* argv[]){
    if (argc != 5){
        fprintf(stderr, "Usage: %s <ns ip> <ns port> <cli_ss_port> <username>\n", argv[0]);
        return EXIT_FAILURE;
    }

    const char* ns_ip_arg = argv[1];
    char* endptr = NULL;

    long ns_port_long = strtol(argv[2], &endptr, 10);
    if (*argv[2] == '\0' || *endptr != '\0' || ns_port_long <= 0 || ns_port_long > UINT16_MAX){
        fprintf(stderr, "[ERROR - Client - main.c] Invalid NS port '%s'\n", argv[2]);
        return EXIT_FAILURE;
    }

    long ss_port_long = strtol(argv[3], &endptr, 10);
    if (*argv[3] == '\0' || *endptr != '\0' || ss_port_long <= 0 || ss_port_long > UINT16_MAX){
        fprintf(stderr, "[ERROR - Client - main.c] Invalid client SS port '%s'\n", argv[3]);
        return EXIT_FAILURE;
    }

    if (strlen(argv[4]) >= USERNAME_SIZE){
        fprintf(stderr, "[ERROR - Client - main.c] Username must be shorter than %d characters\n", USERNAME_SIZE);
        return EXIT_FAILURE;
    }

    client_ns_registration_data_t registration_data;
    memset(&registration_data, 0, sizeof(registration_data));
    strncpy(registration_data.username, argv[4], USERNAME_SIZE - 1);
    registration_data.username[USERNAME_SIZE - 1] = '\0';
    registration_data.ss_port = (int)ss_port_long;

    char* username = registration_data.username;
    
    // set up structs for sockets
    // bypass hints and getaddrinfo since we KNOW where we want to connect to
    struct sockaddr_in serv_addr;
    memset(&serv_addr, 0, sizeof(serv_addr));
    if (inet_pton(AF_INET, ns_ip_arg, &serv_addr.sin_addr) != 1){
        fprintf(stderr, "[Error - Client - main.c] - Failed to convert internet address from p to n\n");
        exit(1);
    }
    serv_addr.sin_family = AF_INET; // address family ipv4?
    serv_addr.sin_port = htons((uint16_t)ns_port_long); // name server port SHOULD BE IN NETWORK byte order

    // create a socket
    // PF_INET (protocol family for ipv4?), SOCK_STREAM->TCP, PROTOCOL
    int socket_fd = socket(PF_INET, SOCK_STREAM, getprotobyname("tcp")->p_proto);
    // dont need to bind, i will take an ephimeral port from OS since im a client
    fprintf(stderr, "[DEBUG - Client - main.c] - connecting socket...\n");
    if (connect(socket_fd, (const struct sockaddr*)(&serv_addr), sizeof(serv_addr)) != 0){
        perror("[Error - Client - main.c] - Failed to connect socket: ");
        exit(1);
    }

    // LET THE NS know IT IS A CLIENT that connected to it:
    char init_id[] = "CL_INIT";
    send(socket_fd, init_id, sizeof(init_id), 0);

    // connection is initialised. send username:
    //char* test = "hello world\n";
    
    // if we recieve a packet from server saying username rejected, exit:
    char serializer_buffer[SERIALIZER_BUFFER_SIZE];
    dish response;
    do{
        // send username registration request
        // serialize
        memset(serializer_buffer, 0, SERIALIZER_BUFFER_SIZE);
        serialize_client_ns_registration_data(&registration_data, serializer_buffer); // converts everything to network byte order also

        fprintf(stderr, "[DEBUG - Client - main.c] - sending data...\n");
        int bytes_sent = send(socket_fd, serializer_buffer, SERIALIZER_BUFFER_SIZE, 0);
        fprintf(stderr, "[DEBUG - Client - main.c] - sent %d of %d bytes\n", bytes_sent, SERIALIZER_BUFFER_SIZE);

        // recieve response
        memset(serializer_buffer, 0, SERIALIZER_BUFFER_SIZE);
        fprintf(stderr, "[DEBUG - Client - main.c] - waiting to recieve response from server...\n");
        int bytes_recved = recv(socket_fd, serializer_buffer, SERIALIZER_BUFFER_SIZE, MSG_WAITALL);
        if (bytes_recved <= 0){
            fprintf(stderr, "[Error - Client - main.c - reg_process] - Failed to recieve response from server\n");
            exit(1);
        }
        fprintf(stderr, "[DEBUG - Client - main.c] - recieved %d bytes from server\n", bytes_recved);

        // deserialize
        deserialize_dish(serializer_buffer, &response); // converts everything from network to host byte order also
        fprintf(stderr, "[DEBUG - Client - main.c] - deserialized response: (status: %d, len: %d)\ndata:\n%s\n", response.sc, response.len, response.data);

        if (response.sc == FAILURE){
            printf("Username %s is already taken. Please restart the client with a different username.\n", username);
            close(socket_fd);
            return EXIT_FAILURE;
        }

    }while(response.sc == FAILURE);

    // else 
    printf("You are now logged in as %s\n", username);
    printf("Enter commands to interact with the storage server.\n");

    // print_all_commands();

    while(1){
        client_op* input = take_input();

        if (strcmp(input->data, "HELP") == 0) {
            print_all_commands();
            free(input);
            continue;
        }

        // Serialize the input *once* to send to NS
        memset(serializer_buffer, 0, SERIALIZER_BUFFER_SIZE);
        serialize_client_input(input, serializer_buffer);
        
        // --- 1. Send request to NS ---
        fprintf(stderr, "[DEBUG - client - main.c] Sending op %d to NS\n", input->op);
        send(socket_fd, serializer_buffer, SERIALIZER_BUFFER_SIZE, 0);

        if (input->op == EXIT){
            printf("Exiting client...\n");
            close(socket_fd);
            free(input);
            break;
        }
        // --- 2. Receive response from NS ---
        memset(&response, 0, sizeof(dish));
        memset(serializer_buffer, 0, SERIALIZER_BUFFER_SIZE);
        
        if (recv(socket_fd, serializer_buffer, SERIALIZER_BUFFER_SIZE, MSG_WAITALL) <= 0) {
            fprintf(stderr, "[ERROR - client - main.c] Name Server disconnected.\n");
            break; // Exit loop
        }
        deserialize_dish(serializer_buffer, &response);

        if (response.sc == FAILURE){
            printf("[FAILURE] %s\n", response.data);
            free(input);
            continue; // Go to next command
        }

        // Special Case: EXEC streams data from NS (unlike READ which streams from SS)
        if (input->op == EXEC) {
            // We already have the first packet in 'response'
            while(1) {
                if (response.sc == FAILURE) {
                    printf("[FAILURE] %s\n", response.data);
                    break;
                }
                
                // Check for STOP packet
                if (response.len == 0) {
                    break;
                }

                // Write data (use fwrite because it might not be null-terminated)
                fwrite(response.data, 1, response.len, stdout);
                fflush(stdout);

                // Fetch the next packet from NS
                memset(serializer_buffer, 0, SERIALIZER_BUFFER_SIZE);
                if (recv(socket_fd, serializer_buffer, SERIALIZER_BUFFER_SIZE, MSG_WAITALL) <= 0) {
                    break; // Error or Disconnect
                }
                deserialize_dish(serializer_buffer, &response);
            }
            printf("\n"); // Newline at the end of execution output
        }
        // ONLY IF SUCCESSFUL REPLY IS SENT BACK:

        // --- 3. Check if this op requires SS connection ---
        if (input->op == READ || input->op == STREAM || input->op == WRITE) {
            // This is an SS operation. response.data contains IP/port
            char ss_ip[64];
            int ss_port;

            if (parse_ss_connection_details(response.data, ss_ip, &ss_port) != 0) {
                fprintf(stderr, "[ERROR - client - main.c] Could not parse SS connection data from NS.\n");
                free(input);
                continue;
            }
            
            // 3a. Connect to the Storage Server
            int ss_socket_fd = connect_to_storage_server(ss_ip, ss_port);
            if (ss_socket_fd == -1) {
                fprintf(stderr, "[ERROR - client - main.c] Could not connect to Storage Server.\n");
                free(input);
                continue;
            }

            // 3b. Send the command to the SS to tell it what we want
            // The SS handler expects `gen_args`
            gen_args ss_args;
            memset(&ss_args, 0, sizeof(gen_args));
            
            // --- CRITICAL: Map client OP to storage Storage_op ---
            // The enums in client_ns_com.h and storage_api.h are different!
            Storage_op ss_op;
            if (input->op == READ) {
                ss_op = SS_READ; // 1 -> 1
            } else if (input->op == STREAM) {
                ss_op = SS_STREAM; // 7 -> 2
            } else if (input->op == WRITE) {
                ss_op = SS_WRITE; // 3 -> 0
            } else {
                fprintf(stderr, "[ERROR - client - main.c]: Unmappable op %d\n", input->op);
                close(ss_socket_fd);
                free(input);
                continue;
            }
            // --- End of mapping ---
            
            ss_args.op = ss_op; // Send the *storage op*; serialize_gen_args will handle htonl
            // input->data == "filename\0sentence_num\0"
            memcpy(ss_args.fname, input->data, MAX_FILE_NAME); 
            // ss_args.fname[MAX_FILE_NAME - 1] = '\0'; // Ensure null termination
            memset(serializer_buffer, 0, SERIALIZER_BUFFER_SIZE);
            serialize_gen_args(&ss_args, serializer_buffer);
            send(ss_socket_fd, serializer_buffer, SERIALIZER_BUFFER_SIZE, 0);

            // 3c. Handle the SS response
            if (input->op == READ || input->op == STREAM) {
                printf("--- Start of file content ---\n");
                while (1) {
                    dish ss_response;
                    char ss_buffer[SERIALIZER_BUFFER_SIZE];
                    memset(&ss_response, 0, sizeof(dish));
                    memset(ss_buffer, 0, SERIALIZER_BUFFER_SIZE);
                    
                    int bytes_recved = recv(ss_socket_fd, ss_buffer, SERIALIZER_BUFFER_SIZE, MSG_WAITALL);
                    if (bytes_recved <= 0) {
                        fprintf(stderr, "\n[ERROR - client - main.c] SS disconnected unexpectedly.\n");
                        break;
                    }

                    deserialize_dish(ss_buffer, &ss_response);

                    if (ss_response.sc == FAILURE) {
                        fprintf(stderr, "\n[ERROR - client - main.c] %s\n", ss_response.data);
                        break;
                    }

                    if (ss_response.len == 0) {
                        // STOP packet, we are done - success dish but 0 length! (what if file is empty and read???) - handle in FAILURE CASE?
                        break;
                    }

                    // Write data chunk to stdout
                    write(STDOUT_FILENO, ss_response.data, ss_response.len);
                }
                printf("\n--- End of file content ---\n");
            
            } else if (input->op == WRITE) {
                // ALREADY SENT WRITE SETUP REQUEST!!!!
                // // 1. Send Initial Request (WRITE filename sent_idx)
                // memset(serializer_buffer, 0, SERIALIZER_BUFFER_SIZE);
                // serialize_client_input(input, serializer_buffer);
                // send(ss_socket_fd, serializer_buffer, SERIALIZER_BUFFER_SIZE, 0);
                // // SENT A CLIENT OP????

                // recieve main write command sentence index ack
                dish ss_write_ack;
                memset(serializer_buffer, 0, SERIALIZER_BUFFER_SIZE);
                recv(ss_socket_fd, serializer_buffer, SERIALIZER_BUFFER_SIZE, MSG_WAITALL);
                deserialize_dish(serializer_buffer, &ss_write_ack);
                if (ss_write_ack.sc == FAILURE) {
                    fprintf(stderr, "[ERROR - client - main.c] SS WRITE setup NACK: %s\n", ss_write_ack.data);
                    close(ss_socket_fd);
                    free(input);
                    continue;
                } else {
                    fprintf(stderr, "[DEBUG - client - main.c] SS WRITE setup ACK received.\n");
                }

                printf("Enter updates (format: <word_idx> <content>). Type 'ETIRW' to finish.\n");

                // 2. Loop for updates
                char line_buf[1024];
                while(1) {
                    int word_index;
                    memset(line_buf, 0, 1024);
                    printf("> ");
                    scanf("%d", &word_index); // Read until space/newline
                    scanf("%[^\n]", line_buf);
                    // SANITIZE INPUT BUFFER HERE IF NEEDED
                    int c; while ((c = getchar()) != '\n' && c != EOF); // Clear stdin buffer
                    
                    fprintf(stderr, "[DEBUG - client - main.c] Sending idx: %d content: %s\n", word_index, line_buf);
                    // Send raw buffer directly (simple protocol)
                    char send_buf[1024];
                    memset(send_buf, 0, 1024);
                    int offset = 0;
                    offset += sprintf(send_buf + offset, "%d", word_index);
                    send_buf[offset++] = '\0'; // Null terminator
                    strcpy(send_buf + offset, line_buf);

                    int sent_bytes = send(ss_socket_fd, send_buf, 1024, 0); // +1 for null terminator
                    if (sent_bytes <= 0) {
                        fprintf(stderr, "[ERROR - client - main.c] Failed to send update to SS.\n");
                        continue;
                    }
                    memset(serializer_buffer, 0, SERIALIZER_BUFFER_SIZE);
                    recv(ss_socket_fd, serializer_buffer, SERIALIZER_BUFFER_SIZE, MSG_WAITALL);
                    dish ss_ack;
                    deserialize_dish(serializer_buffer, &ss_ack);
                    if (ss_ack.sc == FAILURE) {
                        fprintf(stderr, "[ERROR - client - main.c] SS NACK: %s\n", ss_ack.data);
                        continue; // Try sending next update - should not check local line buf and break because SS didnt receive the ETIRW to do updates on its end
                    } else {
                        fprintf(stderr, "[DEBUG - client - main.c] SS ACK: %s\n", ss_ack.data);
                    }
                    fprintf(stderr, "[DEBUG - client - main.c] Sent %d bytes to SS\n", sent_bytes);
                    if (strcmp(line_buf, "ETIRW") == 0) {       
                        // receive final ACK
                        memset(serializer_buffer, 0, SERIALIZER_BUFFER_SIZE);
                        recv(ss_socket_fd, serializer_buffer, SERIALIZER_BUFFER_SIZE, MSG_WAITALL);
                        dish ss_final_ack;
                        deserialize_dish(serializer_buffer, &ss_final_ack);
                        if (ss_final_ack.sc == FAILURE) {
                            fprintf(stderr, "[ERROR - client - main.c] SS final ACK NACK: %s\n", ss_final_ack.data);
                        } else {
                            fprintf(stderr, "[DEBUG - client - main.c] SS final ACK received: %s\n", ss_final_ack.data);
                        }
                        break; // Break loop, wait for final server ACK
                    }
                }
            }
            
            close(ss_socket_fd); // Done with SS
        
        } else {
            // This was a simple NS-only command (like VIEW, LIST)
            printf("[SUCCESS]\n%s\n", response.data);
        }
        
        free(input); // Free the input struct
    }
    
    close(socket_fd); // Close connection to NS

    return 0;
}