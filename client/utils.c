#include "utils.h"
#include <arpa/inet.h> // For connect_to_storage_server
#include <ctype.h>     // For isspace

// ANSI color macros for nicer formatting (optional)
#define RESET   "\033[0m"
#define BOLD    "\033[1m"
#define CYAN    "\033[36m"
#define YELLOW  "\033[33m"
#define GREEN   "\033[32m"
#define MAGENTA "\033[35m"

void print_all_commands() {
    printf("\n%s========================= Docs++ Command Reference =========================%s\n\n", BOLD, RESET);

    printf("%s%-25s%s %s\n", CYAN, "VIEW", RESET, "→ Lists files accessible to the user");
    printf("    %-30s %s\n", "VIEW -a", "Lists all files on the system");
    printf("    %-30s %s\n", "VIEW -l", "Lists accessible files with details (word count, owner, etc.)");
    printf("    %-30s %s\n\n", "VIEW -al", "Lists all system files with details");

    printf("%s%-25s%s %s\n", CYAN, "READ <filename>", RESET, "→ Prints the complete content of the file\n");

    printf("%s%-25s%s %s\n", CYAN, "CREATE <filename>", RESET, "→ Creates an empty file with given name\n");

    printf("%s%-25s%s %s\n", CYAN, "WRITE <filename> <sentence_number>", RESET, "→ Begins editing a sentence");
    printf("    %-30s %s\n", "<word_index> <content>", "Updates the word at given index");
    printf("    %-30s %s\n\n", "ETIRW", "Releases sentence lock (ends write session)");

    printf("%s%-25s%s %s\n", CYAN, "UNDO <filename>", RESET, "→ Reverts the last change made to the file\n");

    printf("%s%-25s%s %s\n", CYAN, "INFO <filename>", RESET, "→ Displays file metadata (owner, size, access, timestamps)\n");

    printf("%s%-25s%s %s\n", CYAN, "DELETE <filename>", RESET, "→ Deletes the specified file\n");

    printf("%s%-25s%s %s\n", CYAN, "STREAM <filename>", RESET, "→ Streams the content word-by-word (0.1s delay)\n");

    printf("%s%-25s%s %s\n", CYAN, "LIST", RESET, "→ Lists all users in the system\n");

    printf("%s%-25s%s %s\n", CYAN, "ADDACCESS -R <filename> <username>", RESET, "→ Gives read access to a user");
    printf("%s%-25s%s %s\n", CYAN, "ADDACCESS -W <filename> <username>", RESET, "→ Gives write (and read) access");
    printf("%s%-25s%s %s\n\n", CYAN, "REMACCESS <filename> <username>", RESET, "→ Removes all access for a user");

    printf("%s%-25s%s %s\n", CYAN, "EXEC <filename>", RESET, "→ Executes file content as shell commands\n");

    printf("%s%-25s%s %s\n", YELLOW, "[Bonus] CREATEFOLDER <foldername>", RESET, "→ Creates a new folder");
    printf("%s%-25s%s %s\n", YELLOW, "[Bonus] MOVE <filename> <foldername>", RESET, "→ Moves file to a folder");
    printf("%s%-25s%s %s\n", YELLOW, "[Bonus] VIEWFOLDER <foldername>", RESET, "→ Lists all files in a folder\n");

    printf("%s%-25s%s %s\n", YELLOW, "[Bonus] CHECKPOINT <filename> <tag>", RESET, "→ Creates a checkpoint with tag");
    printf("%s%-25s%s %s\n", YELLOW, "[Bonus] VIEWCHECKPOINT <filename> <tag>", RESET, "→ Views checkpoint content");
    printf("%s%-25s%s %s\n", YELLOW, "[Bonus] REVERT <filename> <tag>", RESET, "→ Reverts file to checkpoint");
    printf("%s%-25s%s %s\n\n", YELLOW, "[Bonus] LISTCHECKPOINTS <filename>", RESET, "→ Lists all checkpoints\n");

    printf("%s==========================================================================%s\n\n", BOLD, RESET);
    printf("%sHint:%s Use VIEW -l or VIEW -al for detailed listings with word & character counts.\n\n", MAGENTA, RESET);
}

/**
 * @brief Connects to a storage server at the given IP and port.
 */
int connect_to_storage_server(const char* ip, int port) {
    struct sockaddr_in ss_addr;
    memset(&ss_addr, 0, sizeof(ss_addr));
    
    if (inet_pton(AF_INET, ip, &ss_addr.sin_addr) != 1) {
        fprintf(stderr, "[Error - client - utils.c] Failed to convert SS IP address\n");
        return -1;
    }
    ss_addr.sin_family = AF_INET;
    ss_addr.sin_port = htons(port);

    // Create a new socket
    int sock_fd = socket(PF_INET, SOCK_STREAM, 0);
    if (sock_fd < 0) {
        perror("[Error - client - utils.c] Failed to create SS socket");
        return -1;
    }

    // Connect to the SS
    if (connect(sock_fd, (const struct sockaddr*)(&ss_addr), sizeof(ss_addr)) != 0) {
        perror("[Error - client - utils.c] Failed to connect to SS");
        close(sock_fd); // Clean up
        return -1;
    }
    
    fprintf(stderr, "[DEBUG - client - utils.c] Successfully connected to SS at %s:%d\n", ip, port);
    return sock_fd;
}

/**
 * @brief Parses the IP and Port from the NS response string.
 */
int parse_ss_connection_details(char* data, char* out_ip, int* out_port) {
    // This parser handles either "IP\nPORT" or "IP\0PORT"
    char* ip_str = data;
    // First, try to find a newline separator
    char* newline = strchr(data, '\n');
    char* port_str = data + strlen(data); // Default to end of string
    if (newline != NULL) {
        *newline = '\0';
        port_str = newline + 1;
    } else {
        // If no newline, assume IP\0PORT format.
        size_t ip_len = strlen(data);
        if (ip_len + 1 >= MAX_RETURN_DATA) {
            fprintf(stderr, "[Error - Client - utils.c] Invalid NS response format for SS connection: buffer overflow\n");
            return -1;
        }
        port_str = data + ip_len + 1;
    }
    fprintf(stderr, "[DEBUG - Client - utils.c] Parsing SS connection details from NS: ip='%s' port_str='%s'\n", ip_str, (port_str ? port_str : "(null)"));

    // Trim leading whitespace from port (if any)
    while (*port_str != '\0' && isspace((unsigned char)*port_str)) {
        port_str++;
    }
    
    if (strlen(ip_str) == 0 || strlen(port_str) == 0) {
         fprintf(stderr, "[Error] Invalid SS response format (empty IP or PORT)\n");
         return -1;
    }

    // Copy to output buffer
    strncpy(out_ip, ip_str, 63);
    out_ip[63] = '\0';
    *out_port = atoi(port_str);

    if (*out_port <= 0 || *out_port > 65535) {
        fprintf(stderr, "[Error] Invalid SS port parsed: %s\n", port_str);
        return -1;
    }
    
    return 0;
}