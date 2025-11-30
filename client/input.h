#ifndef INPUT_H
#define INPUT_H

#include "../lib/shared.h"
#include "../lib/macros.h"
#include "../shared/all_com.h"
#include "../shared/client_ns_com.h"

/*
    function to scanf the entire input from the user
    will parse the first token to determine command type
    and then parse the rest of the input accordingly.
    
    ALL ops except WRITE can be stored in a single char buffer of 1024 size

    returns the filled in client_op struct pointer to stream over socket to NS
*/
client_op* take_input();



#endif