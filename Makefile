CC = gcc
CFLAGS = -Wall -Wextra

all: myps

myps: myps.c
	$(CC) $(CFLAGS) myps.c -o myps

clean:
	rm -f myps

