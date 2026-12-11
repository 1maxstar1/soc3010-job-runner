# Builds the three programs in the root of the repository.
#   make            server, worker, client
#   make TEAM=12    job ids T12-1, T12-2, ...
#   make check      runs rows 1 to 13 of the specification (tests/check.sh)
#   make clean

CC      = gcc
CFLAGS  = -Wall -Wextra -O2 -pthread
TEAM   ?=
ifneq ($(TEAM),)
CFLAGS += -DTEAM='"$(TEAM)"'
endif
HEADERS = src/common.h src/net.h src/journal.h

all: server worker client

server: src/server.c $(HEADERS)
	$(CC) $(CFLAGS) -o server src/server.c

worker: src/worker.c $(HEADERS)
	$(CC) $(CFLAGS) -o worker src/worker.c

client: src/client.c $(HEADERS)
	$(CC) $(CFLAGS) -o client src/client.c

check: all
	bash tests/check.sh

clean:
	rm -f server worker client

.PHONY: all check clean
