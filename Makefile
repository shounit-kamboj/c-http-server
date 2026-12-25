CFLAGS= -Wall -Wextra -pedantic -std=gnu99 -ggdb -Werror=return-type -pthread
server: server.c string_op.h fs.h
	gcc ${CFLAGS} $< -o $@

.PHONY: clean

clean:
	rm -f server