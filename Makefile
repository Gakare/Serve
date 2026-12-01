all: server client

client:
	gcc client.c -o client.out -g

server:
	gcc server.c -o server.out -g

clean:
	rm *.out
