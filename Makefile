.SUFFIXES: .hex .code .bin
.PHONY: all clean

CFLAGS	+= -std=c99 -Wall -Wpedantic -Werror

all: tz coal.bin

tz: tz.c tz.h
	$(CC) $(CFLAGS) tz.c -o $@

.code.bin:
	./asm.pl $< $@

.hex.bin:
	cut -d'#' -f1 <$< | xxd -p -r >$@

clean:
	rm -f tz *.bin
