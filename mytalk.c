/*
 * mytalk.c
 * =========
 * Programming Assignment 4: Unix Talk Application
 *
 * Implements a real-time bidirectional chat facility between two processes
 * running on different machines, modeled after the UNIX `talk` command.
 *
 * USAGE
 *   Initiator (connects to remote): ./mytalk <ip_address> <port>
 *   Receiver  (waits for remote):   ./mytalk <port>
 *
 * PROTOCOL
 *   Plain TCP stream; each message is a newline-terminated string.
 *   Outgoing messages are preceded by '>'
 *   Incoming messages are preceded by '<'
 *
 * IPC MECHANISM
 *   BSD Internet-domain (AF_INET) TCP sockets.
 *
 * CONCURRENCY
 *   Two POSIX threads per session:
 *     - send_thread : reads stdin line-by-line, transmits to peer
 *     - recv_thread : reads from socket, prints to stdout
 *   A mutex (g_output_mu) serialises all console writes.
 *
 * DATA STRUCTURES
 *   - struct sockaddr_in  : IPv4 socket address
 *   - struct hostent      : hostname resolution
 *   - pthread_t           : thread handles
 *   - pthread_mutex_t     : output serialisation mutex
 *
 * COMPILATION
 *   gcc -Wall -Wextra -pthread -o mytalk mytalk.c
 *
 * Author  : [Your Name]
 * Course  : Operating Systems
 * Date    : 2026-03-25
 */

/* ------------------------------------------------------------------ */
/* Includes                                                             */
/* ------------------------------------------------------------------ */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <signal.h>

#include <pthread.h>

#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <netdb.h>

/* ------------------------------------------------------------------ */
/* Constants                                                            */
/* ------------------------------------------------------------------ */

#define MSG_BUF_SIZE  2048   /* Maximum message length (bytes)        */
#define LISTEN_BACKLOG   1   /* Only one connection expected           */

/* ------------------------------------------------------------------ */
/* Global state shared between threads                                  */
/* ------------------------------------------------------------------ */

static int             g_sock     = -1;  /* Connected session socket  */
static int             g_listen   = -1;  /* Listening fd (recv. only) */
static volatile int    g_running  =  1;  /* 0 → both threads must exit*/
static pthread_mutex_t g_output_mu = PTHREAD_MUTEX_INITIALIZER;

/* ------------------------------------------------------------------ */
/* Signal handler                                                       */
/*   Handles SIGINT (Ctrl-C) and SIGTERM to shut down gracefully.      */
/*   shutdown() unblocks any pending recv() or accept() calls.         */
/* ------------------------------------------------------------------ */

static void signal_handler(int sig)
{
    (void)sig;
    g_running = 0;
    if (g_sock   >= 0) shutdown(g_sock,   SHUT_RDWR);
    if (g_listen >= 0) shutdown(g_listen, SHUT_RDWR);
}

/* ------------------------------------------------------------------ */
/* safe_print                                                           */
/*   Thread-safe console output. Acquires the output mutex, prints,    */
/*   flushes, then releases.                                            */
/* ------------------------------------------------------------------ */

static void safe_print(const char *line)
{
    pthread_mutex_lock(&g_output_mu);
    printf("%s\n", line);
    fflush(stdout);
    pthread_mutex_unlock(&g_output_mu);
}

/* ------------------------------------------------------------------ */
/* recv_thread_fn                                                       */
/*   Continuously receives messages from the peer socket and displays  */
/*   them prefixed with '<'. When the peer closes the connection,      */
/*   prints "Connection Closed." and signals the other thread to stop. */
/* ------------------------------------------------------------------ */

static void *recv_thread_fn(void *arg)
{
    (void)arg;

    char buf[MSG_BUF_SIZE];
    ssize_t n;

    while (g_running) {
        memset(buf, 0, sizeof(buf));

        /*
         * recv() blocks until data arrives or the socket is shut down.
         * Returns 0 on clean close, -1 on error.
         */
        n = recv(g_sock, buf, sizeof(buf) - 1, 0);

        if (n <= 0) {
            /* Peer disconnected or socket was shut down */
            if (g_running) {
                pthread_mutex_lock(&g_output_mu);
                printf("\nConnection Closed.\n");
                fflush(stdout);
                pthread_mutex_unlock(&g_output_mu);
            }
            g_running = 0;
            shutdown(g_sock, SHUT_RDWR); /* Wake up send_thread's fgets */
            return NULL;
        }

        /* Strip trailing newline / carriage-return for clean display */
        buf[strcspn(buf, "\r\n")] = '\0';

        /*
         * Use '\r' (carriage return) before the received message so that
         * it overwrites the '> ' prompt the user may currently be typing
         * on, minimising console clutter.  Then reprint the '> ' prompt.
         * (The assignment explicitly permits incoming messages to
         *  interrupt the user's current input line.)
         */
        pthread_mutex_lock(&g_output_mu);
        printf("\r< %s\n> ", buf);
        fflush(stdout);
        pthread_mutex_unlock(&g_output_mu);
    }

    return NULL;
}

/* ------------------------------------------------------------------ */
/* send_thread_fn                                                       */
/*   Displays the '>' prompt, reads a line from stdin, and transmits   */
/*   it to the peer. Exits cleanly on EOF (Ctrl-D) or send failure.   */
/* ------------------------------------------------------------------ */

static void *send_thread_fn(void *arg)
{
    (void)arg;

    char input[MSG_BUF_SIZE];
    char wire[MSG_BUF_SIZE + 2]; /* message with appended '\n' */

    while (g_running) {

        /* Display the outgoing prompt */
        pthread_mutex_lock(&g_output_mu);
        printf("> ");
        fflush(stdout);
        pthread_mutex_unlock(&g_output_mu);

        /*
         * fgets() blocks until the user presses Enter or EOF.
         * The mutex is NOT held here so the recv_thread can still
         * print incoming messages while the user is composing a reply.
         */
        if (fgets(input, sizeof(input), stdin) == NULL) {
            /* EOF (Ctrl-D) or stdin closed */
            if (g_running) {
                pthread_mutex_lock(&g_output_mu);
                printf("\nConnection Closed.\n");
                fflush(stdout);
                pthread_mutex_unlock(&g_output_mu);
            }
            g_running = 0;
            shutdown(g_sock, SHUT_RDWR); /* Wake up recv_thread */
            return NULL;
        }

        /* Trim trailing whitespace / newline */
        input[strcspn(input, "\r\n")] = '\0';

        /* Ignore empty lines */
        if (input[0] == '\0') continue;

        /*
         * Append newline for message framing on the wire so that
         * the receiver can delineate messages with recv().
         */
        snprintf(wire, sizeof(wire), "%s\n", input);

        if (send(g_sock, wire, strlen(wire), 0) < 0) {
            if (g_running) {
                pthread_mutex_lock(&g_output_mu);
                printf("Connection Closed.\n");
                fflush(stdout);
                pthread_mutex_unlock(&g_output_mu);
            }
            g_running = 0;
            shutdown(g_sock, SHUT_RDWR);
            return NULL;
        }
        /* Outgoing line already visible on screen via the '>' prompt */
    }

    return NULL;
}

/* ------------------------------------------------------------------ */
/* run_talk                                                             */
/*   Spawns the send and receive threads, then waits for both to       */
/*   finish.  Either thread closing the connection causes g_running=0  */
/*   which causes the other thread to exit as well.                    */
/* ------------------------------------------------------------------ */

static void run_talk(void)
{
    pthread_t tid_recv, tid_send;

    if (pthread_create(&tid_recv, NULL, recv_thread_fn, NULL) != 0) {
        perror("pthread_create (recv)");
        exit(EXIT_FAILURE);
    }

    if (pthread_create(&tid_send, NULL, send_thread_fn, NULL) != 0) {
        perror("pthread_create (send)");
        exit(EXIT_FAILURE);
    }

    /*
     * Wait for both threads.  Whichever ends first will set g_running=0
     * and call shutdown(), which wakes up the other.
     */
    pthread_join(tid_recv, NULL);
    pthread_join(tid_send, NULL);
}

/* ------------------------------------------------------------------ */
/* initiator_mode                                                       */
/*   Connects to the receiver at <host>:<port>.                        */
/*   Prints "Waiting for Response" before the connect attempt, then    */
/*   "Connected" on success, matching the expected assignment output.  */
/* ------------------------------------------------------------------ */

static void initiator_mode(const char *host, int port)
{
    struct sockaddr_in server_addr;
    struct hostent    *he;
    int                fd;

    /* Resolve hostname / IP */
    he = gethostbyname(host);
    if (he == NULL) {
        fprintf(stderr, "mytalk: could not resolve host '%s': %s\n",
                host, hstrerror(h_errno));
        exit(EXIT_FAILURE);
    }

    fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) {
        perror("socket");
        exit(EXIT_FAILURE);
    }

    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_port   = htons((uint16_t)port);
    memcpy(&server_addr.sin_addr, he->h_addr_list[0], (size_t)he->h_length);

    printf("Waiting for Response\n");
    fflush(stdout);

    if (connect(fd, (struct sockaddr *)&server_addr, sizeof(server_addr)) < 0) {
        perror("connect");
        close(fd);
        exit(EXIT_FAILURE);
    }

    g_sock = fd;
    printf("Connected\n");
    fflush(stdout);

    run_talk();

    close(g_sock);
    g_sock = -1;
}

/* ------------------------------------------------------------------ */
/* receiver_mode                                                        */
/*   Binds to <port> on all local interfaces, waits for one incoming   */
/*   connection, then starts the talk session.                          */
/* ------------------------------------------------------------------ */

static void receiver_mode(int port)
{
    struct sockaddr_in  server_addr;
    struct sockaddr_in  client_addr;
    socklen_t           client_len;
    int                 lfd, cfd;
    int                 opt = 1;
    char                peer_ip[INET_ADDRSTRLEN];

    lfd = socket(AF_INET, SOCK_STREAM, 0);
    if (lfd < 0) {
        perror("socket");
        exit(EXIT_FAILURE);
    }

    /*
     * SO_REUSEADDR lets us re-bind quickly after the previous session
     * ended without waiting for the OS TIME_WAIT to expire.
     */
    if (setsockopt(lfd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) < 0) {
        perror("setsockopt");
        close(lfd);
        exit(EXIT_FAILURE);
    }

    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family      = AF_INET;
    server_addr.sin_addr.s_addr = INADDR_ANY; /* all local interfaces */
    server_addr.sin_port        = htons((uint16_t)port);

    if (bind(lfd, (struct sockaddr *)&server_addr, sizeof(server_addr)) < 0) {
        perror("bind");
        close(lfd);
        exit(EXIT_FAILURE);
    }

    if (listen(lfd, LISTEN_BACKLOG) < 0) {
        perror("listen");
        close(lfd);
        exit(EXIT_FAILURE);
    }

    g_listen = lfd;
    printf("Waiting for connection on port %d...\n", port);
    fflush(stdout);

    /* Block until one peer connects */
    client_len = sizeof(client_addr);
    cfd = accept(lfd, (struct sockaddr *)&client_addr, &client_len);

    /* Listening socket is no longer needed */
    close(lfd);
    g_listen = -1;

    if (cfd < 0) {
        if (g_running) perror("accept");
        exit(EXIT_FAILURE);
    }

    /* Convert peer IP to printable form */
    inet_ntop(AF_INET, &client_addr.sin_addr, peer_ip, sizeof(peer_ip));

    g_sock = cfd;
    printf("Connected to %s\n", peer_ip);
    fflush(stdout);

    run_talk();

    close(g_sock);
    g_sock = -1;
}

/* ------------------------------------------------------------------ */
/* main                                                                 */
/* ------------------------------------------------------------------ */

int main(int argc, char *argv[])
{
    int port;

    /*
     * Ignore SIGPIPE so that send() returns EPIPE instead of
     * terminating the process when the remote side closes the socket.
     */
    signal(SIGPIPE, SIG_IGN);
    signal(SIGINT,  signal_handler);
    signal(SIGTERM, signal_handler);

    if (argc == 2) {
        /* ---- RECEIVER MODE: ./mytalk <port> ---- */
        port = atoi(argv[1]);
        if (port <= 0 || port > 65535) {
            fprintf(stderr, "mytalk: invalid port number '%s'\n", argv[1]);
            return EXIT_FAILURE;
        }
        receiver_mode(port);

    } else if (argc == 3) {
        /* ---- INITIATOR MODE: ./mytalk <ip> <port> ---- */
        port = atoi(argv[2]);
        if (port <= 0 || port > 65535) {
            fprintf(stderr, "mytalk: invalid port number '%s'\n", argv[2]);
            return EXIT_FAILURE;
        }
        initiator_mode(argv[1], port);

    } else {
        fprintf(stderr,
            "Unix Talk Application (mytalk)\n"
            "\n"
            "Usage:\n"
            "  Initiator (connect to remote): %s <ip_address> <port>\n"
            "  Receiver  (wait for remote):   %s <port>\n"
            "\n"
            "Example:\n"
            "  Machine A (receiver):   %s 3567\n"
            "  Machine B (initiator):  %s 132.177.4.7 3567\n",
            argv[0], argv[0], argv[0], argv[0]);
        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}
