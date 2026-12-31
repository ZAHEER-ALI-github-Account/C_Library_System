CFLAGS ?= -std=c11 -O2 -Wall -Wextra
PYTHON ?= python3

library: src/main.c src/library.c src/library.h
	$(CC) $(CFLAGS) -o $@ src/main.c src/library.c

run: library
	./library

test: src/library.c src/library.h tests/test_library.c
	$(CC) $(CFLAGS) -g -fsanitize=address,undefined -o test_library tests/test_library.c src/library.c
	./test_library

# Rebuild the web version after changing the C code. Needs: pip install ziglang
wasm:
	$(PYTHON) -m ziglang cc -target wasm32-wasi -mexec-model=reactor -std=c11 -Os -s \
		-o public/library.wasm src/wasm_api.c src/library.c

serve:
	$(PYTHON) -m http.server 3000 --directory public

clean:
	rm -f library library.exe test_library

.PHONY: run test wasm serve clean
