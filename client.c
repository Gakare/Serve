#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <netdb.h>
#include <time.h>

void Error(char *Msg)
{
    perror(Msg);
    exit(0);
}

int main(int argc, char **argv)
{
    int SocketFD, PortNum, n;
    struct sockaddr_in ServerAddress;
    struct hostent *Server;
    int NumBuffer[10] = {};
    char Buffer[256] = {};
    clock_t TimerStart, TimerEnd;

    if (argc < 3)
    {
        fprintf(stderr, "Usage %s hostname port\n", argv[0]);
        exit(0);
    }

    PortNum = atoi(argv[2]);

    // NOTE: Define socket
    SocketFD = socket(AF_INET, SOCK_STREAM, 0);
    if (SocketFD < 0)
    {
        Error("ERROR: failed to open socket\n");
    }

    Server = gethostbyname(argv[1]);
    if (Server == NULL)
    {
        Error("ERROR: No host found\n");
    }

    printf("Host IP1 connecting to IP2...\n");
    bzero((char *)&ServerAddress, sizeof(ServerAddress));
    ServerAddress.sin_family = AF_INET;
    bcopy((char *)Server->h_addr,
            (char *)&ServerAddress.sin_addr.s_addr,
            Server->h_length);
    ServerAddress.sin_port = htons(PortNum);
    if(connect(SocketFD, (struct sockaddr *)&ServerAddress,
                sizeof(ServerAddress)) < 0)
    {
        Error("ERROR: failed to connect\n");
    }

    printf("Successfully connected...\n");
    // NOTE: Prompting the user to input numbers will just be randomly generated numbers
    TimerStart = clock();
    printf("Please enter 10 numbers: (Just press enter)\n");
    while (getc(stdin) != '\n')
    {
        printf("Press enter\n");
    }

    // NOTE: Seed rng with current time
    srand(time(NULL));

    // NOTE: Generate 10 random generated numbers
    for (int index = 0; index < 10; ++index)
    {
        NumBuffer[index] = rand();
    }

    // NOTE: Needed if need to transfer stdin to buffer to transmit
    //fgets(Buffer, 255, stdin);

    n = send(SocketFD, (void *)NumBuffer, strlen(Buffer), 0);

    if (n < 0)
    {
        Error("ERROR: failed to write to socket\n");
    }

    bzero(Buffer, 256);
    n = read(SocketFD, Buffer, 255);
    if (n < 0)
    {
        Error("ERROR: failed to read from socket");
    }
    printf("%s\n", Buffer);

    printf("Closing socket\n");
    close(SocketFD);

    return (0);
}
