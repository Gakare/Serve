/*
 * server.c  -  Receiver
 *
 * Accepts TCP connection(s) from sender(s). For every message it receives
 * ten integers, displays them, sorts them in non-decreasing order with a
 * bubble sort, displays the sorted list and sends it back to the sender.
 *
 * Each sender is handled in its own child process (fork), so two senders
 * can be served at the same time (bonus).
 *
 * Usage:  ./server <port> [number_of_senders]
 *         number_of_senders defaults to 1. Use 2 for the two-sender bonus.
 *
 * Build:  gcc -Wall -o server server.c
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <unistd.h>
#include <errno.h>
#include <signal.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <netinet/in.h>
#include <arpa/inet.h>

#define COUNT       10      /* numbers per message           */
#define ROUNDS      100     /* messages expected per sender  */

void Error(const char *Msg)
{
    perror(Msg);
    exit(1);
}

/* Read exactly Len bytes (TCP may deliver data in pieces).
 * Returns Len on success, 0 if the peer closed, -1 on error. */
ssize_t RecvAll(int FD, void *Buf, size_t Len)
{
    size_t Got = 0;
    while (Got < Len)
    {
        ssize_t n = recv(FD, (char *)Buf + Got, Len - Got, 0);
        if (n < 0)
        {
            if (errno == EINTR) continue;
            return -1;
        }
        if (n == 0) return 0;
        Got += n;
    }
    return (ssize_t)Got;
}

/* Send exactly Len bytes. Returns 0 on success, -1 on error. */
int SendAll(int FD, const void *Buf, size_t Len)
{
    size_t Sent = 0;
    while (Sent < Len)
    {
        ssize_t n = send(FD, (const char *)Buf + Sent, Len - Sent, 0);
        if (n < 0)
        {
            if (errno == EINTR) continue;
            return -1;
        }
        Sent += n;
    }
    return 0;
}

/* !!! Bubble sort, non-decreasing order !!! */
void BubbleSort(int *A, int N)
{
    for (int i = 0; i < N - 1; ++i)
    {
        int Swapped = 0;
        for (int j = 0; j < N - 1 - i; ++j)
        {
            if (A[j] > A[j + 1])
            {
                int Tmp = A[j];
                A[j] = A[j + 1];
                A[j + 1] = Tmp;
                Swapped = 1;
            }
        }
        if (!Swapped) break;
    }
}

void PrintNumbers(const char *Label, const int *A, int N)
{
    printf("%s", Label);
    for (int i = 0; i < N; ++i)
        printf("%4d", A[i]);
    printf("\n");
}

/* Serve one sender until it closes the connection */
void HandleSender(int ClientFD, int SenderID, const char *ClientIP, int ClientPort)
{
    /* Message layout: [message number][10 numbers], all 32-bit network order */
    uint32_t Packet[COUNT + 1];
    int Numbers[COUNT];
    int Messages = 0;

    for (;;)
    {
        ssize_t n = RecvAll(ClientFD, Packet, sizeof(Packet));
        if (n < 0)  Error("ERROR: Failed to read from socket");
        if (n == 0) break;                      /* sender closed */

        uint32_t MsgNum = ntohl(Packet[0]);
        for (int i = 0; i < COUNT; ++i)
            Numbers[i] = (int)ntohl(Packet[i + 1]);

        char Label[128];
        snprintf(Label, sizeof(Label),
                 "[Sender %d %s:%d] Message %3u received:", SenderID,
                 ClientIP, ClientPort, MsgNum);
        PrintNumbers(Label, Numbers, COUNT);

        BubbleSort(Numbers, COUNT);

        snprintf(Label, sizeof(Label),
                 "[Sender %d %s:%d] Message %3u sorted:  ", SenderID,
                 ClientIP, ClientPort, MsgNum);
        PrintNumbers(Label, Numbers, COUNT);
        fflush(stdout);

        Packet[0] = htonl(MsgNum);
        for (int i = 0; i < COUNT; ++i)
            Packet[i + 1] = htonl((uint32_t)Numbers[i]);

        if (SendAll(ClientFD, Packet, sizeof(Packet)) < 0)
            Error("ERROR: Failed to write to socket");
        ++Messages;
    }

    printf("[Sender %d %s:%d] Connection closed after %d messages.\n",
           SenderID, ClientIP, ClientPort, Messages);
}

int main(int argc, char **argv)
{
    int SocketFD, PortNum, NumSenders = 1;
    struct sockaddr_in ServerAddress, ClientAddress;
    socklen_t ClientLength;

    if (argc < 2)
    {
        fprintf(stderr, "USAGE: %s <port> [number_of_senders]\n", argv[0]);
        exit(1);
    }
    PortNum = atoi(argv[1]);
    if (argc >= 3) NumSenders = atoi(argv[2]);
    if (PortNum <= 5000)
        fprintf(stderr, "Warning: port %d; a port above 5000 is recommended.\n", PortNum);
    if (NumSenders < 1) NumSenders = 1;

    SocketFD = socket(AF_INET, SOCK_STREAM, 0);
    if (SocketFD < 0)
        Error("ERROR: Failed to open socket");

    int Opt = 1;
    setsockopt(SocketFD, SOL_SOCKET, SO_REUSEADDR, &Opt, sizeof(Opt));

    memset(&ServerAddress, 0, sizeof(ServerAddress));
    ServerAddress.sin_family = AF_INET;
    ServerAddress.sin_port = htons(PortNum);
    ServerAddress.sin_addr.s_addr = htonl(INADDR_ANY);

    if (bind(SocketFD, (struct sockaddr *)&ServerAddress, sizeof(ServerAddress)) < 0)
        Error("ERROR: Failed to bind");

    if (listen(SocketFD, 5) < 0)
        Error("ERROR: Failed to listen");

    printf("Receiver started on port %d, waiting for %d sender(s)...\n",
           PortNum, NumSenders);
    fflush(stdout);

    for (int s = 1; s <= NumSenders; ++s)
    {
        ClientLength = sizeof(ClientAddress);
        int NewSocketFD = accept(SocketFD, (struct sockaddr *)&ClientAddress, &ClientLength);
        if (NewSocketFD < 0)
            Error("ERROR: Failed to accept");

        /* Find which local IP the sender reached us on */
        struct sockaddr_in Local;
        socklen_t LocalLen = sizeof(Local);
        getsockname(NewSocketFD, (struct sockaddr *)&Local, &LocalLen);

        char ClientIP[INET_ADDRSTRLEN], ServerIP[INET_ADDRSTRLEN];
        inet_ntop(AF_INET, &ClientAddress.sin_addr, ClientIP, sizeof(ClientIP));
        inet_ntop(AF_INET, &Local.sin_addr, ServerIP, sizeof(ServerIP));
        int ClientPort = ntohs(ClientAddress.sin_port);

        printf("Sender %d connected: %s:%d -> receiver %s:%d\n",
               s, ClientIP, ClientPort, ServerIP, PortNum);
        fflush(stdout);

        pid_t Pid = fork();
        if (Pid < 0)
            Error("ERROR: fork failed");

        if (Pid == 0)
        {
            /* Child: serve this sender only */
            close(SocketFD);
            HandleSender(NewSocketFD, s, ClientIP, ClientPort);
            close(NewSocketFD);
            exit(0);
        }

        /* Parent: child owns the connection now */
        close(NewSocketFD);
    }

    /* Wait for every sender's child to finish */
    while (wait(NULL) > 0)
        ;

    printf("Closing sockets...\n");
    close(SocketFD);
    return 0;
}
