# 📂 DOCS++

![Language](https://img.shields.io/badge/language-C-blue.svg)
![Platform](https://img.shields.io/badge/platform-Linux-green.svg)
![Architecture](https://img.shields.io/badge/architecture-Distributed-orange.svg)
![Build](https://img.shields.io/badge/build-passing-brightgreen.svg)

```text
██████╗  ██████╗  ██████╗███████╗    ██╗    ██╗
██╔══██╗██╔═══██╗██╔════╝██╔════╝  ██████╗██████╗
██║  ██║██║   ██║██║     ███████╗  ╚═██╔═╝╚═██╔═╝
██║  ██║██║   ██║██║     ╚════██║    ╚═╝    ╚═╝  
██████╔╝╚██████╔╝╚██████╗███████║
╚═════╝  ╚═════╝  ╚═════╝╚══════╝
````

**DOCS++** is a distributed Network File System (NFS) implementation inspired by Google File System (GFS) and NFS. It allows multiple clients to interact concurrently with files stored across distributed Storage Servers, coordinated by a central Naming Server.

It features **fine-grained concurrency control**, **fault tolerance**, and **remote command execution**, built entirely in C using POSIX socket APIs and synchronization primitives.

-----

## 🚀 Key Features

  * **Distributed Storage:** Decoupled storage (SS) and metadata management (NS).
  * **Fine-Grained Concurrency:** Implements **Sentence-Level Locking**. Multiple users can edit the same file simultaneously, provided they edit different sentences.
  * **Fault Tolerance:** Storage Servers can dynamically disconnect and reconnect; the system detects failures and handles redundancy (replication).
  * **Efficient Metadata Search:** Uses LRU Caching and Hashmaps (`O(1)` average lookup) for file paths and user sessions.
  * **Streaming:** specialized `STREAM` command to fetch data with simulated network latency (word-by-word).
  * **Remote Execution:** Clients can execute files as shell scripts on the server side via the `EXEC` command.
  * **Secure Logging:** Comprehensive logging of all requests, acknowledgments, and errors on the Naming Server.

-----

## 🏗️ Architecture

The system utilizes a star topology where the **Naming Server (NS)** acts as the central authority, directing **Clients** to the appropriate **Storage Servers (SS)**.

### System Overview

```mermaid
flowchart TD
    %% ---------------- Styles ---------------- %%
    classDef client fill:#e1f5fe,stroke:#01579b,stroke-width:2px,color:#000;
    classDef ns fill:#fff9c4,stroke:#fbc02d,stroke-width:2px,color:#000;
    classDef ss fill:#e8f5e9,stroke:#2e7d32,stroke-width:2px,stroke-dasharray: 5 5,color:#000;
    classDef storage fill:#f3e5f5,stroke:#7b1fa2,stroke-width:2px,shape:cylinder,color:#000;

    %% ---------------- Nodes ---------------- %%
    subgraph ClientLayer ["User Space"]
        direction TB
        C1(["👤 User Client A"])
        C2(["👤 User Client B"])
    end

    subgraph ControlPlane ["Control Plane"]
        NS{{"Naming Server (NS)
        [Metadata Manager]"}}
    end

    subgraph DataPlane ["Distributed Storage Cluster"]
        direction TB
        SS1[("Storage Server 1
        [Primary]")]
        SS2[("Storage Server 2
        [Primary]")]
        SS_Rep[("Storage Server 3
        [Backup/Replica]")]
    end

    %% ---------------- Connections ---------------- %%
    
    %% Initialization
    SS1 -.->|"1. Register (SS_INIT)"| NS
    SS2 -.->|"1. Register (SS_INIT)"| NS
    SS_Rep -.->|"1. Register (SS_INIT)"| NS
    
    %% Client Interactions
    C1 -->|"2. Lookup/Meta-Req (VIEW, INFO)"| NS
    C2 -->|"2. Lookup/Meta-Req"| NS
    
    NS -->|"3. Redirect (IP & Port)"| C1
    NS -->|"3. Redirect (IP & Port)"| C2
    
    %% Direct Data Transfer (Thick lines)
    C1 ==>|"4. Data Stream (READ, WRITE)"| SS1
    C2 ==>|"4. Data Stream (STREAM, EXEC)"| SS2
    
    %% Internal System Ops
    NS -->|"5. Command (CREATE, DELETE)"| SS1
    NS -->|"5. Command (CREATE, DELETE)"| SS2
    
    %% Replication
    NS -.->|"6. Async Replication (To implement)"| SS_Rep

    %% ---------------- Apply Styles ---------------- %%
    class C1,C2 client;
    class NS ns;
    class SS1,SS2,SS_Rep storage;
```

## 🛠️ Build & Installation

### Prerequisites

  * GCC Compiler
  * Make
  * Linux/Unix Environment (Ubuntu 22.04+ recommended)

### Compilation

We use a unified `Makefile` to build all components.

```bash
# Clone the repository
git clone https://github.com/CS3-OSN-Monsoon-2025/course-project-bhang-lassi.git
cd course-project-bhang-lassi

# Compile all components (NS, SS, Client)
make all
```

-----

## ⚡ Quick Start

To test the system locally, you need to run the components in specific order: `NS -> SS -> Client`.

We have provided a **Testing Script** to spawn the servers in the background automatically.

1.  Create a directory for storage:
    ```bash
    mkdir -p ./tmp_storage
    ```
2.  Run the Naming Server and a Storage Server:
    ```bash
    # Start Naming Server on port 5555
    ./bin/ns 5555 &
    NS_PID=$!

    # Start Storage Server (Connect to NS@5555, ClientPort@8080)
    ./bin/storage_server 127.0.0.1 5555 8080 ./tmp_storage &
    SS_PID=$!

    echo "Servers are running..."
    ```
3.  Connect the Client:
    ```bash
    # Usage: ./bin/client <NS_IP> <NS_PORT> <CLIENT_LISTENER_PORT> <USERNAME>
    ./client 127.0.0.1 5555 4000 my_user
    ```

*(Note: Remember to `kill $NS_PID $SS_PID` after testing)*

-----

## 💻 Command Reference

Once inside the client CLI, the following commands are supported:

| Command | Description |
| :--- | :--- |
| `CREATE <filename>` | Create a new empty file. |
| `READ <filename>` | Read the full content of a file. |
| `WRITE <filename> <sent_id>` | Edit a specific sentence (enters write mode). |
| `DELETE <filename>` | Delete a file from the system. |
| `INFO <filename>` | Get file size, owner, and permissions. |
| `STREAM <filename>` | Stream file content word-by-word. |
| `EXEC <filename>` | Execute file content as a shell command on server. |
| `ADDACCESS <flags> <file> <user>` | Grant Read (-R) or Write (-W) permissions. |

-----

## 🧠 Design Choices & Assumptions

### 1\. Sentence Delimiters

We assume text files where sentences are strictly delimited by `.`, `?`, or `!`. This allows us to implement **non-blocking concurrent writes**; User A can edit Sentence 1 while User B edits Sentence 5.

### 2\. Storage Hierarchy

  * **Linear Stacking:** New files are distributed to Storage Servers using a load-balancing algorithm (Least Files First) during creation.
  * **Path Resolution:** The NS resolves filenames to Storage Servers using a Hashing algorithm, ensuring `O(1)` lookup time for file locations.

### 3\. Protocols

  * **TCP Sockets:** All communication uses TCP to ensure data integrity.
  * **Stop-and-Wait:** Large data transfers use a custom packet protocol with `STOP` packets to signal end-of-transmission.

-----

## 🤝 Contributors
[StateWideOwl3](https://github.com/StateWideOwl3)
<a href="https://github.com/StateWideOwl3">
  <img src="https://github.com/StateWideOwl3.png" width="30px" style="border-radius: 50%;" alt="StateWideOwl3" />
</a>
[notplato](https://github.com/notplato)
<a href="https://github.com/notplato">
  <img src="https://github.com/notplato.png" width="30px" style="border-radius: 50%;" alt="notplato" />
</a>
-----

© 2025 OSN Course Project. All Rights Reserved.