all: server client

client:
	gcc -Wall -g -o client.out client.c

server:
	gcc -Wall -g -o server.out server.c

clean:
	rm *.out
