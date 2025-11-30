#ifndef CLIENT_FUNC_H
#define CLIENT_FUNC_H

int ns_view(char* data, char* username, int client_sockfd);
int ns_read(char* data, char* username, int client_sockfd);
int ns_create(char* data, char* username, int client_sockfd);
int ns_write(char* data, char* username, int client_sockfd);
int ns_undo(char* data, char* username, int client_sockfd);
int ns_info(char* filename, char* client_username, int clientsocket_fd);
int ns_delete(char* data, char* username, int client_sockfd);
int ns_stream(char* data, char* username, int client_sockfd);
int ns_list(int client_socketfd);
int ns_addaccess(char* input_args, char* username, int client_socketfd);
int ns_remaccess(char* input_args, char* username, int client_socketfd);
int ns_exec(char* data, char* username, int client_sockfd);
#endif