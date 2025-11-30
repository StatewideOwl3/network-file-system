# Protocol of how the storage server works

## High level overview

1. Storage server starts.
2. Takes argument of the storage directory
3. Check if a .meta file exists, if exists, parses and sends it's ID
if not, sends -1 and waits for ID to be assigned be the name server and proceeds to store it.

Storage Server (Client) -> Nameserver (Server):
    ID (4 bytes): The ID from .meta, or -1 if it doesn't exist.
    Port (2 bytes): The client-facing port (c_port).
    File Count (4 bytes): The number of files in the directory.
    File List (variable): For each file:
        Filename Length (4 bytes).
        Filename (variable, no null terminator).

Expects the name server to send back
        