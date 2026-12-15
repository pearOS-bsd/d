# cameracaptured and its tests.  `make check` runs on any unix (the tests use fake parts and fake peers).
CC ?= cc
CFLAGS ?= -O2 -g
CFLAGS += -Wall -Wextra -std=gnu99

cameracaptured: main.c backends.c camcore.c backends.h camcore.h
	$(CC) $(CFLAGS) -o $@ main.c backends.c camcore.c

test_core: camcore.c test/test_core.c camcore.h
	$(CC) $(CFLAGS) -o $@ camcore.c test/test_core.c

fakews: test/fakews.c
	$(CC) $(CFLAGS) -o $@ test/fakews.c

camclient: test/camclient.c
	$(CC) $(CFLAGS) -o $@ test/camclient.c

check: test_core fakews camclient
	./test_core
	sh test/run_backends.sh

clean:
	rm -f cameracaptured test_core fakews camclient
