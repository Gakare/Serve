/*
 * client.c - Sender
 *
 * Connects to the receiver over TCP. 100 times: prompts the user, generates
 * ten random numbers (0-100) when Enter is pressed, displays and sends them,
 * then receives and displays the sorted list. Finally it reports the average
 * processing time per sorting task and closes the socket.
 *
 * Usage:  ./client <receiver_host_or_IP> <port> [-a]
 *         -a  automatic mode: no Enter needed (use for the two-sender bonus)
 *
 * Build:  gcc -Wall -o client client.c
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <unistd.h>
#include <errno.h>
#include <time.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <netdb.h>

#define COUNT       10      /* numbers per message      */
#define ROUNDS      100     /* number of sorting tasks  */
#define MAX_VALUE   100     /* numbers are 0..100       */

void Error(const char *Msg)
{
    perror(Msg);
    exit(1);
}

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

/* Wall-clock time in seconds (clock() measures CPU time, not elapsed time) */
double Now(void)
{
    struct timespec Ts;
    clock_gettime(CLOCK_MONOTONIC, &Ts);
    return Ts.tv_sec + Ts.tv_nsec / 1e9;
}

void PrintNumbers(const char *Label, const int *A, int N)
{
    printf("%s", Label);
    for (int i = 0; i < N; ++i)
        printf("%4d", A[i]);
    printf("\n");
}

int main(int argc, char **argv)
{
    int SocketFD, PortNum;
    int AutoMode = 0;
    struct sockaddr_in ServerAddress;
    struct hostent *Server;
    int Numbers[COUNT];
    uint32_t Packet[COUNT + 1];
    double TimerStart = 0, TimerEnd, NetworkTotal = 0;

    if (argc < 3)
    {
        fprintf(stderr, "Usage: %s <receiver_host_or_IP> <port> [-a]\n", argv[0]);
        exit(1);
    }
    PortNum = atoi(argv[2]);
    if (argc >= 4 && strcmp(argv[3], "-a") == 0)
        AutoMode = 1;

    SocketFD = socket(AF_INET, SOCK_STREAM, 0);
    if (SocketFD < 0)
        Error("ERROR: failed to open socket");

    Server = gethostbyname(argv[1]);
    if (Server == NULL)
    {
        fprintf(stderr, "ERROR: No host found: %s\n", argv[1]);
        exit(1);
    }

    memset(&ServerAddress, 0, sizeof(ServerAddress));
    ServerAddress.sin_family = AF_INET;
    memcpy(&ServerAddress.sin_addr.s_addr, Server->h_addr_list[0], Server->h_length);
    ServerAddress.sin_port = htons(PortNum);

    if (connect(SocketFD, (struct sockaddr *)&ServerAddress, sizeof(ServerAddress)) < 0)
        Error("ERROR: failed to connect");

    /* Step 1: show "Host IP1 connecting to IP2" with the real addresses */
    struct sockaddr_in Local;
    socklen_t LocalLen = sizeof(Local);
    getsockname(SocketFD, (struct sockaddr *)&Local, &LocalLen);
    char LocalIP[INET_ADDRSTRLEN], RemoteIP[INET_ADDRSTRLEN];
    inet_ntop(AF_INET, &Local.sin_addr, LocalIP, sizeof(LocalIP));
    inet_ntop(AF_INET, &ServerAddress.sin_addr, RemoteIP, sizeof(RemoteIP));
    printf("Host %s connecting to %s (port %d)\n", LocalIP, RemoteIP, PortNum);
    printf("Successfully connected. Sender PID %d\n\n", (int)getpid());

    for (int Round = 1; Round <= ROUNDS; ++Round)
    {
        /* Step 2: prompt; start time = time of the first prompt */
        if (Round == 1)
            TimerStart = Now();

        if (AutoMode)
        {
            printf("Message %3d: generating 10 numbers automatically\n", Round);
        }
        else
        {
            printf("Message %3d: press Enter to generate 10 numbers: ", Round);
            fflush(stdout);
            int c;
            while ((c = getchar()) != '\n' && c != EOF)
                ;   /* ignore anything typed before Enter */
        }

        /* Step 5: reseed from the current time (ns) and PID so numbers
         * differ between rounds and between two simultaneous senders */
        struct timespec Ts;
        clock_gettime(CLOCK_REALTIME, &Ts);
        srand((unsigned)(Ts.tv_sec ^ Ts.tv_nsec ^ ((unsigned)getpid() << 16)));

        for (int i = 0; i < COUNT; ++i)
            Numbers[i] = rand() % (MAX_VALUE + 1);

        char Label[64];
        snprintf(Label, sizeof(Label), "Message %3d sent:     ", Round);
        PrintNumbers(Label, Numbers, COUNT);

        Packet[0] = htonl((uint32_t)Round);
        for (int i = 0; i < COUNT; ++i)
            Packet[i + 1] = htonl((uint32_t)Numbers[i]);

        double SendTime = Now();
        if (SendAll(SocketFD, Packet, sizeof(Packet)) < 0)
            Error("ERROR: failed to write to socket");

        /* Step 4: receive and display the sorted list */
        ssize_t n = RecvAll(SocketFD, Packet, sizeof(Packet));
        if (n < 0)  Error("ERROR: failed to read from socket");
        if (n == 0)
        {
            fprintf(stderr, "ERROR: receiver closed the connection\n");
            close(SocketFD);
            exit(1);
        }
        NetworkTotal += Now() - SendTime;

        for (int i = 0; i < COUNT; ++i)
            Numbers[i] = (int)ntohl(Packet[i + 1]);

        snprintf(Label, sizeof(Label), "Message %3u received: ", ntohl(Packet[0]));
        PrintNumbers(Label, Numbers, COUNT);
        printf("\n");
    }

    /* Step 6: end time = last sorted list received */
    TimerEnd = Now();
    double Total = TimerEnd - TimerStart;

    printf("==============================================\n");
    printf("Sender %s -> receiver %s\n", LocalIP, RemoteIP);
    printf("Sorting tasks completed:          %d\n", ROUNDS);
    printf("Total time (first prompt to last): %.6f s\n", Total);
    printf("Average processing time per task:  %.6f s (%.3f ms)\n",
           Total / ROUNDS, Total / ROUNDS * 1000.0);
    printf("Average send-to-receive time:      %.6f s (%.3f ms)\n",
           NetworkTotal / ROUNDS, NetworkTotal / ROUNDS * 1000.0);
    printf("==============================================\n");

    /* Step 7: close the socket */
    printf("Closing socket\n");
    close(SocketFD);
    return 0;
}
