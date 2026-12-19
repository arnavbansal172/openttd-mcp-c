CC := gcc
CFLAGS := -std=c11 -Wall -Wextra -Werror -O2 -Iinclude \
          -D_FORTIFY_SOURCE=3 -fstack-protector-strong \
          -ftrivial-auto-var-init=zero -fstack-clash-protection -fPIE
LDFLAGS := -pie -Wl,-z,relro,-z,now

CORE_SRC := src/ottd_proto.c src/ottd_client.c src/json_mini.c
CORE_HDR := include/ottd_proto.h include/ottd_client.h include/json_mini.h

.PHONY: all test sanitize install clean

all: bin/openttd-mcp bin/ottd-ctl

bin:
	mkdir -p bin

bin/openttd-mcp: src/openttd_mcp.c $(CORE_SRC) $(CORE_HDR) | bin
	$(CC) $(CFLAGS) -o $@ src/openttd_mcp.c $(CORE_SRC) $(LDFLAGS)

bin/ottd-ctl: src/ottd_ctl.c $(CORE_SRC) $(CORE_HDR) | bin
	$(CC) $(CFLAGS) -o $@ src/ottd_ctl.c $(CORE_SRC) $(LDFLAGS)

bin/test_ottd: tests/test_ottd.c $(CORE_SRC) $(CORE_HDR) | bin
	$(CC) $(CFLAGS) -o $@ tests/test_ottd.c $(CORE_SRC) $(LDFLAGS)

test: bin/test_ottd
	./bin/test_ottd

sanitize: | bin
	$(CC) -std=c11 -Wall -Wextra -Werror -O1 -g -Iinclude \
	  -fsanitize=address,undefined -fno-omit-frame-pointer \
	  -o bin/test_ottd_asan tests/test_ottd.c $(CORE_SRC)
	./bin/test_ottd_asan

install: all
	install -m 0755 bin/openttd-mcp /home/randombro/.local/bin/openttd-mcp
	install -m 0755 bin/ottd-ctl /home/randombro/.local/bin/ottd-ctl

clean:
	rm -rf bin
