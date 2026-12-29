CFLAGS := -std=c17 -O2 -Wall -Wextra -Wpedantic -Werror
.PHONY: test demo sanitize clean
test:
	$(CC) $(CFLAGS) pool.c test.c -o test_pool
	./test_pool
demo:
	$(CC) $(CFLAGS) pool.c demo.c -o demo_pool
	./demo_pool
sanitize:
	$(CC) $(CFLAGS) -g -O1 -fsanitize=address,undefined -fno-omit-frame-pointer pool.c test.c -o checked_pool
	./checked_pool
clean:
	rm -f demo_pool test_pool checked_pool
