#ifndef UTILS_H
#define UTILS_H

#include "../lib/shared.h"
#include "../lib/macros.h"
#include "../shared/all_com.h"
#include "../shared/client_ns_com.h"

void print_all_commands();

/**
 * @brief Connects to a storage server at the given IP and port.
 * @return The new socket file descriptor, or -1 on failure.
 */
int connect_to_storage_server(const char* ip, int port);

/**
 * @brief Parses the IP and Port from the NS response string.
 *
 * @param data The response.data from the NS (format: "IP\nPORT\0" or "IP\0PORT\0")
 * @param out_ip Buffer to store the parsed IP string.
 * @param out_port Pointer to store the parsed port.
 * @return 0 on success, -1 on failure.
 */
int parse_ss_connection_details(char* data, char* out_ip, int* out_port);

#endif