// contains the high level handlers for both client and ns requests

#ifndef HANDLERS_H
#define HANDLERS_H

// handles ns requests
void* handle_ns_request(void* arg);

// handles client requests
void* handle_client_request(void* arg);

#endif