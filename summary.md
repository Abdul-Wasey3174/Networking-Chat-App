# Programming Assignment 4: Unix Talk Application
## Summary Document

**Course:** Operating Systems  
**Author:** [Your Name]  
**Date:** 2026-03-25  
**Source:** *Operating Systems*, Third Edition, Gary Nutt, 2004

---

## 1. Overview

`mytalk` is a real-time bidirectional chat application implemented in C.
It connects two processes on two different machines using **TCP/IP BSD sockets**
and allows users to exchange messages in a single shared console window.

- Outgoing messages are preceded by `>`  
- Incoming messages are preceded by `<`  

One process is the **initiator** (connects) and the other is the **receiver** (listens).

---

## 2. Data Structures

### 2.1 Socket Address — `struct sockaddr_in`

Used to represent an IPv4 endpoint (IP address + port number).

| Field            | Type              | Purpose                               |
|------------------|-------------------|---------------------------------------|
| `sin_family`     | `sa_family_t`     | Address family (`AF_INET`)            |
| `sin_port`       | `in_port_t`       | Port in network byte order            |
| `sin_addr`       | `struct in_addr`  | 32-bit IPv4 address                   |

Two instances are used:
- `server_addr` — the address the receiver binds to / the initiator connects to
- `client_addr` — filled by `accept()` with the accepted peer's address

### 2.2 Host Entry — `struct hostent`

Returned by `gethostbyname()` in the initiator to resolve a hostname or
dotted-decimal IP string into binary form for `connect()`.

| Field          | Type       | Purpose                               |
|----------------|------------|---------------------------------------|
| `h_addr_list`  | `char **`  | List of binary IPv4 addresses         |
| `h_length`     | `int`      | Length of each address (4 for IPv4)   |

### 2.3 Thread Handles — `pthread_t`

Two POSIX thread identifiers are created per session:

| Variable    | Role                                          |
|-------------|-----------------------------------------------|
| `tid_recv`  | Receive thread (socket → stdout with `<`)     |
| `tid_send`  | Send thread (stdin → socket with `>` prompt)  |

### 2.4 Output Mutex — `pthread_mutex_t g_output_mu`

A single, statically initialised mutex protects all writes to `stdout`.
Without it, the send and receive threads would interleave partial lines.

```
pthread_mutex_t g_output_mu = PTHREAD_MUTEX_INITIALIZER;
```

### 2.5 Shared Global State

| Variable      | Type               | Purpose                                      |
|---------------|--------------------|----------------------------------------------|
| `g_sock`      | `int`              | Connected session socket fd                  |
| `g_listen`    | `int`              | Listening socket fd (receiver only)          |
| `g_running`   | `volatile int`     | 1 = running; 0 = shutdown both threads       |

---

## 3. Pseudo-Code

### 3.1 Main Entry Point

```
main(argc, argv):
    install SIGPIPE → SIG_IGN        // prevent crash on broken pipe
    install SIGINT  → signal_handler // graceful Ctrl-C shutdown
    install SIGTERM → signal_handler

    if argc == 2:
        port = parse(argv[1])
        receiver_mode(port)
    else if argc == 3:
        host = argv[1]
        port = parse(argv[2])
        initiator_mode(host, port)
    else:
        print usage and exit
```

### 3.2 Initiator Mode

```
initiator_mode(host, port):
    he = gethostbyname(host)          // resolve host → binary IP
    fd = socket(AF_INET, SOCK_STREAM) // create TCP socket
    server_addr = { AF_INET, port, he->h_addr }

    print "Waiting for Response"
    connect(fd, server_addr)          // blocks until receiver accepts
    g_sock = fd
    print "Connected"

    run_talk()                        // spawn threads, wait for finish
    close(fd)
```

### 3.3 Receiver Mode

```
receiver_mode(port):
    lfd = socket(AF_INET, SOCK_STREAM)
    setsockopt(lfd, SO_REUSEADDR)     // allow quick re-bind
    bind(lfd, INADDR_ANY:port)        // listen on all interfaces
    listen(lfd, backlog=1)
    g_listen = lfd

    print "Waiting for connection on port <port>"
    cfd = accept(lfd, &client_addr)   // blocks until initiator connects
    close(lfd)
    g_listen = -1

    g_sock = cfd
    print "Connected to <client_ip>"

    run_talk()
    close(cfd)
```

### 3.4 run_talk — Thread Orchestration

```
run_talk():
    create thread tid_recv → recv_thread_fn
    create thread tid_send → send_thread_fn
    join(tid_recv)   // wait for recv thread to finish
    join(tid_send)   // wait for send thread to finish
```

### 3.5 recv_thread_fn — Receive Loop

```
recv_thread_fn():
    loop while g_running:
        n = recv(g_sock, buf)         // blocks until data or close
        if n <= 0:
            print "Connection Closed."
            g_running = 0
            shutdown(g_sock)          // wake send thread
            return
        strip trailing newline from buf
        LOCK output_mutex
            print "\r< " + buf + "\n> "  // \r overwrites partial input
        UNLOCK output_mutex
```

### 3.6 send_thread_fn — Send Loop

```
send_thread_fn():
    loop while g_running:
        LOCK output_mutex
            print "> "               // outgoing prompt
        UNLOCK output_mutex

        line = fgets(stdin)          // blocks — mutex NOT held here
        if EOF:
            print "Connection Closed."
            g_running = 0
            shutdown(g_sock)
            return
        strip newline from line
        if line is blank: continue

        send(g_sock, line + "\n")    // newline is the message delimiter
        if send fails:
            print "Connection Closed."
            g_running = 0
            shutdown(g_sock)
            return
```

### 3.7 Signal Handler

```
signal_handler(sig):
    g_running = 0
    shutdown(g_sock)    // unblocks recv()
    shutdown(g_listen)  // unblocks accept()
```

---

## 4. Design Decisions

| Decision | Rationale |
|---|---|
| Single executable, 2-arg vs 1-arg | Simplifies submission; role determined by `argc` |
| `shutdown()` instead of `close()` | Unblocks sibling thread without closing fd prematurely |
| `SIGPIPE → SIG_IGN` | Prevents silent crash if peer closes mid-`send()` |
| `SO_REUSEADDR` | Allows immediate restart without waiting for TIME_WAIT |
| `\r` before incoming message | Overwrites partial typed line (cosmetic; allowed by assignment) |
| `volatile int g_running` | Prevents compiler from caching the value across threads |

---

## 5. Compilation & Testing

```bash
# Build
make

# Terminal 1 — receiver
./mytalk 3567

# Terminal 2 — initiator (same machine test)
./mytalk 127.0.0.1 3567
```

Expected output matches the assignment examples:
```
> Hello.
< Hi. What's up?
> Are you going to eat dinner?
...
Connection Closed.
```
