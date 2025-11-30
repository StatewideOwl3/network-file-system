#include "command_parser.h"


client_op* parse_list_command(char* input_buffer){
    /*
        input buffer should be of the form:
        "LIST" only
        parse to check this.
        skip any number of whitespaces before and after command.
        ensure proper formatting when putting into data buffer in client_op struct
        make robust checks for this
        return null if it fails any checks
    */
    if (input_buffer == NULL) return NULL;

    char* cursor = input_buffer;
    fprintf(stderr, "[DEBUG - Client - command_parser.c] - Parsing LIST input raw: '%s'\n", input_buffer);

    while (*cursor != '\0' && isspace((unsigned char)*cursor)) {
        cursor++; // skip preceding spaces
    }
    if (strncmp(cursor, "LIST", 4) != 0) {
        fprintf(stderr, "[DEBUG - Client - command_parser.c] - Command is not LIST but entered LIST parser\n");
        return NULL;
    }
    cursor += 4; // skip LIST

    while (*cursor != '\0' && isspace((unsigned char)*cursor)) {
        cursor++; // skip trailing spaces
    }
    if (*cursor != '\0') return NULL; // extra characters

    client_op* op = malloc(sizeof(client_op));
    if (op == NULL) {
        fprintf(stderr, "[ERROR - Client - command_parser.c : failed to alloc memory for op struct]\n");
        return NULL;
    }

    memset(op, 0, sizeof(*op));

    // No data for LIST
    op->data[0] = '\0';
    op->op = LIST;

    fprintf(stderr, "[DEBUG - Client - command_parser.c] - Formatted LIST data: '%s'\n", op->data);

    return op;
}

client_op* parse_group1_commands(char* input_buffer){
    /*
        input buffer should be of the form:
        "<command> <fname>" only
        parse to check this.
        skip any number of whitespaces before and after command,fname.
        ensure proper formatting ("<command> <filename>"" only)when putting into data buffer in client_op struct
        make robust checks for this
        return null if it fails any checks
    */
    
    if (input_buffer == NULL) return NULL; // Nothing to parse

    char* cursor = input_buffer;
    fprintf(stderr, "[DEBUG - Client - command_parser.c] - Parsing input buffer: '%s'\n", input_buffer);

    // Skip any leading whitespace characters
    while (*cursor != '\0' && isspace((unsigned char)*cursor)) {
        cursor++;
    }
    if (*cursor == '\0') return NULL; // Input contained only spaces

    // Copy the command (first token) into a small temporary buffer
    char command[64];
    size_t command_len = 0;
    while (*cursor != '\0' && !isspace((unsigned char)*cursor)) {
        if (command_len >= sizeof(command) - 1) return NULL; // Command too long
        command[command_len++] = *cursor++;
    }
    command[command_len] = '\0';

    // Skip whitespace between command and filename
    while (*cursor != '\0' && isspace((unsigned char)*cursor)) {
        cursor++;
    }
    if (*cursor == '\0') return NULL; // Missing filename

    // Copy the filename (second token) into another buffer
    char filename[256];
    size_t filename_len = 0;
    while (*cursor != '\0' && !isspace((unsigned char)*cursor)) {
        if (filename_len >= sizeof(filename) - 1) return NULL; // Filename too long
        filename[filename_len++] = *cursor++;
    }
    filename[filename_len] = '\0';

    fprintf(stderr, "[DEBUG - Client - command_parser.c] - Parsed command: '%s', filename: '%s'\n", command, filename);

    // Ensure no extra non-whitespace characters exist after the filename
    while (*cursor != '\0') {
        if (!isspace((unsigned char)*cursor)) return NULL; // Found an unexpected token
        cursor++;
    }

    // Allocate and populate the client_op structure
    client_op* op = malloc(sizeof(client_op));
    if (op == NULL){ // Allocation failure
        fprintf(stderr, "[ERROR - Client - command_parser.c : failed to alloc memory for op struct]\n");
        return NULL;
    } 

    memset(op, 0, sizeof(*op)); // Keep things predictable for the caller

    // Format data as "<filename>" exactly - NULL TERMINATED
    size_t data_cap = sizeof(op->data);
    int written = snprintf(op->data, data_cap, "%s", filename);
    if (written < 0 || (size_t)written >= data_cap) {
        free(op);                 // Prevent leaks on truncation/formatting errors
        return NULL;
    }

    return op;
}

client_op* parse_view_command(char* input_buffer){
    /*
        input buffer should be of the form:
        "VIEW" OR "VIEW -[a|l]*"
        ie it should be: any spaces followed by VIEW followed by optional spaces OR
        "<spaces>VIEW<1 space atleast>" followed by spaces and then "-a" or "-l" or "-al" or "-la" or "-{l|a}*"
        parse to check this.
        ensure proper formatting when putting into data buffer in client_op struct
        make robust checks for this
        return null if it fails any checks
    */
    if (input_buffer == NULL) return NULL;

    char* cursor = input_buffer;
    fprintf(stderr, "[DEBUG - Client - command_parser.c] - Parsing VIEW input: '%s'\n", input_buffer);

    while (*cursor != '\0' && isspace((unsigned char)*cursor)) {
        cursor++; // skip preceding spaces
    }
    if (strncmp(cursor, "VIEW", 4) != 0) {
        fprintf(stderr, "[DEBUG - Client - command_parser.c] - Command is not VIEW but entered VIEW parser\n");   
        return NULL;
    }
    cursor += 4; // skip command name VIEW part of the array

    // after VIEW, either end of string or spaces followed by optional flags
    // if not end of string, must be spaces, else reject
    if (*cursor != '\0' && !isspace((unsigned char)*cursor)) return NULL;

    while (*cursor != '\0' && isspace((unsigned char)*cursor)) {
        cursor++;
    } // skip spaces after VIEW

    char normalized_flags[3] = {0};
    size_t flag_index = 0;

    if (*cursor != '\0') {
        if (*cursor != '-') return NULL;
        cursor++; // check if - is seen and there are valid chars after it
        if (*cursor == '\0') return NULL;

        int seen_a = 0;
        int seen_l = 0;

        while (*cursor != '\0' && !isspace((unsigned char)*cursor)) {
            char ch = *cursor;
            if (ch == 'a') {
                seen_a = 1;
            } else if (ch == 'l') {
                seen_l = 1;
            } else {
                return NULL;
            }
            cursor++;
        }

        if (!seen_a && !seen_l) return NULL;
        if (seen_a) normalized_flags[flag_index++] = 'a';
        if (seen_l) normalized_flags[flag_index++] = 'l';

        while (*cursor != '\0') { // check if only spaces remain
            if (!isspace((unsigned char)*cursor)) return NULL;
            cursor++;
        }
    }

    client_op* op = malloc(sizeof(client_op));
    if (op == NULL) {
        fprintf(stderr, "[ERROR - Client - command_parser.c : failed to alloc memory for op struct]\n");
        return NULL;
    }

    memset(op, 0, sizeof(*op));

    size_t data_cap = sizeof(op->data);
    int written;
    written = snprintf(op->data, data_cap, "%s", normalized_flags);

    if (written < 0 || (size_t)written >= data_cap) {
        free(op);
        return NULL;
    }
    fprintf(stderr, "[DEBUG - Client - command_parser.c] - Formatted VIEW data: '%s'\n", op->data);

    return op;
}

client_op* parse_add_access(char* input_buffer){
    /*
        input buffer should be of the form:
        "ADDACCESS -[R|W] <filename> <username>"
        parse to check this.
        skip any number of whitespaces before and after command,filename username, flags.
        ensure proper formatting when putting into data buffer in client_op struct
        in the data buffer, only add the flag character R or W or both'RW' accordingly, followed by a null terminator, then filename, null terminator, username null terminator
        make robust checks for this
        return null if it fails any checks
    */
    if (input_buffer == NULL) return NULL;

    char* cursor = input_buffer;
    fprintf(stderr, "[DEBUG - Client - command_parser.c] - Parsing ADDACCESS input: '%s'\n", input_buffer);

    while (*cursor != '\0' && isspace((unsigned char)*cursor)) {
        cursor++; // skipping preceding spaces
    }
    if (strncmp(cursor, "ADDACCESS", 9) != 0){
        fprintf(stderr, "[DEBUG - Client - command_parser.c] - Command is not ADDACCESS but entered ADDACCESS parser\n");   
        return NULL;
    }
    cursor += 9; // skip the ADDACCESS word. should be pointing to a space now

    // need atleast one space after command
    if (*cursor != '\0' && !isspace((unsigned char)*cursor)) return NULL;

    while (*cursor != '\0' && isspace((unsigned char)*cursor)) {
        cursor++; // skip spaces after command
    }
    // first non space should be '-'
    if (*cursor != '-') return NULL;
    cursor++; // skip '-'
    if (*cursor == '\0') return NULL; // char after '-' is expected

    int seen_r = 0;
    int seen_w = 0;

    while (*cursor != '\0' && !isspace((unsigned char)*cursor)) {
        char ch = *cursor;
        if (ch == 'R' || ch == 'r') {
            seen_r = 1;
        } else if (ch == 'W' || ch == 'w') {
            seen_w = 1;
        } else {
            return NULL; // no other chars other than R/W
        }
        cursor++;
    }
    if (!seen_r && !seen_w) return NULL; // if no R and W seen, invalid

    while (*cursor != '\0' && isspace((unsigned char)*cursor)) {
        cursor++; // trailing spaces
    }
    if (*cursor == '\0') return NULL; // need a file name after flags and spaces

    char filename[MAX_FILENAME + 1];
    size_t fname_len = 0;
    while (*cursor != '\0' && !isspace((unsigned char)*cursor)) {
        if (fname_len >= MAX_FILENAME) return NULL;
        filename[fname_len++] = *cursor++; // copy filename chars into buffer
    }
    filename[fname_len] = '\0'; // null terminate
    if (fname_len == 0) return NULL;

    while (*cursor != '\0' && isspace((unsigned char)*cursor)) {
        cursor++; // skip spaces after filename
    }
    if (*cursor == '\0') return NULL; // need a username after filename and spaces

    char username[USERNAME_SIZE + 1];
    size_t user_len = 0;
    while (*cursor != '\0' && !isspace((unsigned char)*cursor)) {
        if (user_len >= USERNAME_SIZE) return NULL;
        username[user_len++] = *cursor++; // copy username data into buffer
    }
    username[user_len] = '\0';
    if (user_len == 0) return NULL;

    while (*cursor != '\0') {
        if (!isspace((unsigned char)*cursor)) return NULL;
        cursor++; // trailing characters can only be spaces
    }

    char flags[3] = {0};
    size_t flag_len = 0;
    if (seen_r) flags[flag_len++] = 'R';
    if (seen_w) flags[flag_len++] = 'W';
    flags[flag_len] = '\0';

    client_op* op = malloc(sizeof(client_op));
    if (op == NULL) {
        fprintf(stderr, "[ERROR - Client - command_parser.c : failed to alloc memory for op struct]\n");
        return NULL;
    }

    memset(op, 0, sizeof(*op));

    size_t data_cap = sizeof(op->data);
    size_t offset = 0;

    size_t segment_len = strlen(flags);
    if (offset + segment_len + 1 > data_cap) {
        free(op);
        return NULL;
    }

    fprintf(stderr, "[DEBUG - Client - command_parser.c] - Adding flags to data buffer: '%s'\n", flags);
    memcpy(op->data + offset, flags, segment_len);
    offset += segment_len;
    op->data[offset++] = '\0'; // flags\0

    segment_len = strlen(filename);
    if (offset + segment_len + 1 > data_cap) {
        free(op);
        return NULL;
    }

    fprintf(stderr, "[DEBUG - Client - command_parser.c] - Adding filename to data buffer: '%s'\n", filename);
    memcpy(op->data + offset, filename, segment_len);
    offset += segment_len;
    op->data[offset++] = '\0'; // flags\0filename\0

    segment_len = strlen(username);
    if (offset + segment_len + 1 > data_cap) {
        free(op);
        return NULL;
    }

    fprintf(stderr, "[DEBUG - Client - command_parser.c] - Adding username to data buffer: '%s'\n", username);
    memcpy(op->data + offset, username, segment_len);
    offset += segment_len;
    op->data[offset++] = '\0'; // flags\0filename\0username\0

    fprintf(stderr, "[DEBUG - Client - command_parser.c] - Formatted ADDACCESS data: flags='%s', filename='%s', username='%s'\n", flags, filename, username);

    return op;
}

client_op* parse_rem_access(char* input_buffer){
    /*
        input buffer should be of the form:
        "REMACCESS <filename> <username>"
        parse to check this.
        skip any number of whitespaces before and after command,fname.
        ensure proper formatting when putting into data buffer in client_op struct
        in the data buffer in client_op, i want filename followed by a null terminator, then username null terminator
        make robust checks for this, similar to above functions
        return null if it fails any checks
    */
    if (input_buffer == NULL) return NULL;

    char* cursor = input_buffer;
    fprintf(stderr, "[DEBUG - Client - command_parser.c] - Parsing REMACCESS input: '%s'\n", input_buffer);

    while (*cursor != '\0' && isspace((unsigned char)*cursor)) {
        cursor++; // skip preceding spaces
    }
    if (strncmp(cursor, "REMACCESS", 9) != 0) {
        fprintf(stderr, "[DEBUG - Client - command_parser.c] - Command is not REMACCESS but entered REMACCESS parser\n");
        return NULL;
    }
    cursor += 9; // skip REMACCESS literal

    if (*cursor != '\0' && !isspace((unsigned char)*cursor)) return NULL;

    while (*cursor != '\0' && isspace((unsigned char)*cursor)) {
        cursor++; // skip spaces after command
    }
    if (*cursor == '\0') return NULL; // filename expected

    char filename[MAX_FILENAME + 1];
    size_t fname_len = 0;
    while (*cursor != '\0' && !isspace((unsigned char)*cursor)) {
        if (fname_len >= MAX_FILENAME) return NULL;
        filename[fname_len++] = *cursor++; // copy filename into buffer
    }
    filename[fname_len] = '\0'; // null terminate
    if (fname_len == 0) return NULL; 

    while (*cursor != '\0' && isspace((unsigned char)*cursor)) {
        cursor++; // skip spaces between filename and username
    }
    if (*cursor == '\0') return NULL; // username expected

    char username[USERNAME_SIZE + 1];
    size_t user_len = 0;
    while (*cursor != '\0' && !isspace((unsigned char)*cursor)) {
        if (user_len >= USERNAME_SIZE) return NULL;
        username[user_len++] = *cursor++; // copy username into buffer
    }
    username[user_len] = '\0'; // null terminate
    if (user_len == 0) return NULL;

    while (*cursor != '\0') {
        if (!isspace((unsigned char)*cursor)) return NULL;
        cursor++; // skip trailing spaces
    }

    client_op* op = malloc(sizeof(client_op));
    if (op == NULL) {
        fprintf(stderr, "[ERROR - Client - command_parser.c : failed to alloc memory for op struct]\n");
        return NULL;
    }

    memset(op, 0, sizeof(*op));

    size_t data_cap = sizeof(op->data);
    size_t offset = 0;

    size_t segment_len = strlen(filename);
    if (offset + segment_len + 1 > data_cap) {
        free(op);
        return NULL;
    }
    memcpy(op->data + offset, filename, segment_len);
    offset += segment_len;
    op->data[offset++] = '\0'; // filename\0

    segment_len = strlen(username);
    if (offset + segment_len + 1 > data_cap) {
        free(op);
        return NULL;
    }
    memcpy(op->data + offset, username, segment_len);
    offset += segment_len;
    op->data[offset++] = '\0'; // filename\0username\0

    fprintf(stderr, "[DEBUG - Client - command_parser.c] - Formatted REMACCESS data: filename='%s', username='%s'\n", filename, username);

    return op;
}

client_op* parse_write_command(char* input_buffer){
    /*
        input buffer should be of the form:
        "WRITE <filename> <sentence_number>" followed by multiple lines of
        "<word_index> <content>" and ending with "ETIRW" on a new line.
        parse to check this.
        skip any number of whitespaces before and after command,fname.
        ensure proper formatting when putting into data buffer in client_op struct
        make robust checks for this
        return null if it fails any checks
    */

    if (input_buffer == NULL) return NULL;

    char* cursor = input_buffer;
    fprintf(stderr, "[DEBUG - Client - command_parser.c] - Parsing WRITE input: '%s'\n", input_buffer);

    while (*cursor != '\0' && isspace((unsigned char)*cursor)) {
        cursor++; // skip preceding spaces
    }
    if (strncmp(cursor, "WRITE", 5) != 0) {
        fprintf(stderr, "[DEBUG - Client - command_parser.c] - Command is not WRITE but entered WRITE parser\n");
        return NULL;
    }
    cursor += 5; // skip WRITE literal

    if (*cursor != '\0' && !isspace((unsigned char)*cursor)) return NULL;

    while (*cursor != '\0' && isspace((unsigned char)*cursor)) {
        cursor++; // skip spaces after command
    }
    if (*cursor == '\0') return NULL; // filename expected

    char filename[MAX_FILENAME + 1];
    size_t fname_len = 0;
    while (*cursor != '\0' && !isspace((unsigned char)*cursor)) {
        if (fname_len >= MAX_FILENAME) return NULL;
        filename[fname_len++] = *cursor++; // copy filename into buffer
    }
    filename[fname_len] = '\0'; // null terminate
    if (fname_len == 0) return NULL; 

    while (*cursor != '\0' && isspace((unsigned char)*cursor)) {
        cursor++; // skip spaces between filename and username
    }
    if (*cursor == '\0') return NULL; // username expected

    char sent_num[1024];
    size_t user_len = 0;
    while (*cursor != '\0' && !isspace((unsigned char)*cursor)) {
        if (user_len >= 1024) return NULL;
        sent_num[user_len++] = *cursor++; // copy username into buffer
    }
    sent_num[user_len] = '\0'; // null terminate
    if (user_len == 0) return NULL;

    while (*cursor != '\0') {
        if (!isspace((unsigned char)*cursor)) return NULL;
        cursor++; // skip trailing spaces
    }

    client_op* op = malloc(sizeof(client_op));
    if (op == NULL) {
        fprintf(stderr, "[ERROR - Client - command_parser.c : failed to alloc memory for op struct]\n");
        return NULL;
    }

    memset(op, 0, sizeof(*op));

    size_t data_cap = sizeof(op->data);
    size_t offset = 0;

    size_t segment_len = strlen(filename);
    if (offset + segment_len + 1 > data_cap) {
        free(op);
        return NULL;
    }
    memcpy(op->data + offset, filename, segment_len);
    offset += segment_len;
    op->data[offset++] = '\0'; // filename\0

    segment_len = strlen(sent_num);
    if (offset + segment_len + 1 > data_cap) {
        free(op);
        return NULL;
    }
    memcpy(op->data + offset, sent_num, segment_len);
    offset += segment_len;
    op->data[offset++] = '\0'; // filename\0sent_num\0

    fprintf(stderr, "[DEBUG - Client - command_parser.c] - Formatted WRITE data: fname='%s', sent_num='%s'\n", filename, sent_num);
    
    return op;
}


