#ifndef COMMAND_PARSER_H
#define COMMAND_PARSER_H

#include "../lib/shared.h"
#include "../lib/macros.h"
#include "../shared/all_com.h"
#include "../shared/client_ns_com.h"
#include <ctype.h>

client_op* parse_group1_commands(char* input_buffer);

client_op* parse_view_command(char* input_buffer);

client_op* parse_add_access(char* input_buffer);

client_op* parse_rem_access(char* input_buffer);

client_op* parse_write_command(char* input_buffer);

client_op* parse_list_command(char* input_buffer);

#endif

