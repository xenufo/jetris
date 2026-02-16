CFLAGS=-Wall -Wextra -pedantic -Wno-gnu-binary-literal
jetris: jetris.c
	cc $(CFLAGS) -o jetris jetris.c -lncurses
run: jetris jetris.c
	./jetris

