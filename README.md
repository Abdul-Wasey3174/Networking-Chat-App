# mytalk — Unix Talk Application (PA4)

A real-time, bidirectional chat application written in **C** using **BSD TCP/IP sockets** and **POSIX threads**. Modeled after the classic UNIX `talk` command, this program lets two users on different machines have a live terminal conversation.

---

## Features

- Full-duplex messaging over TCP — send and receive simultaneously
- Single console window for both sending and receiving (threaded)
- Outgoing messages prefixed with `>`, incoming with `<`
- Graceful shutdown on `Ctrl-C` or `Ctrl-D`
- Works across any two machines on the same network

---

## Build

Requires **gcc** and **make** on Linux/Ubuntu:

```bash
make
```

Other targets:
```bash
make debug    # build with AddressSanitizer + debug symbols
make clean    # remove compiled binary
```

---

## Usage

### Receiver (listens for a connection)
```bash
./mytalk <port>
```

### Initiator (connects to receiver)
```bash
./mytalk <ip_address> <port>
```

### Example

**Machine A (receiver):**
```
$ ./mytalk 3567
Waiting for connection on port 3567...
Connected to 132.177.4.9
> Hi. What's up?
< Are you going to eat dinner?
> Sure. I'll logout.
< Bye.
Connection Closed.
```

**Machine B (initiator):**
```
$ ./mytalk 132.177.4.7 3567
Waiting for Response
Connected
< Hi. What's up?
> Are you going to eat dinner?
< Sure. I'll logout.
> Bye.
Connection Closed.
```

---

## Files

| File | Description |
|---|---|
| `mytalk.c` | Main source — sockets, threads, send/recv logic |
| `Makefile` | Build system |
| `summary.md` | Assignment summary: data structures + pseudo-code |

---

## How It Works

1. **Receiver** binds a TCP socket to the given port and calls `accept()`, blocking until the initiator connects.
2. **Initiator** resolves the hostname and calls `connect()`, printing `"Waiting for Response"` then `"Connected"` on success.
3. Both sides spawn two POSIX threads:
   - **send_thread** — reads from `stdin`, sends to the peer
   - **recv_thread** — reads from the socket, prints to `stdout`
4. A mutex (`pthread_mutex_t`) serialises all console output.
5. When either side closes the connection, both threads exit and `"Connection Closed."` is printed.

---

## IPC Mechanism

BSD Internet-domain **TCP sockets** (`AF_INET`, `SOCK_STREAM`) — as specified by the assignment.

---

## Course Info

**Course:** Operating Systems  
**Assignment:** Programming Assignment 4  
**Source:** *Operating Systems*, Third Edition, Gary Nutt, 2004
