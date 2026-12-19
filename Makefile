CFLAGS= -Wall -Wextra -pedantic -std=gnu99 -ggdb -Werror=return-type
server: server.c
	gcc ${CFLAGS} $^ -o $@

.PHONY: clean

clean:
	rm -f server