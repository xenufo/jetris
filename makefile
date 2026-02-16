CFLAGS=-Wall -Wextra -pedantic -Wno-gnu-binary-literal
tetris: tetris.c
	cc $(CFLAGS) -o tetris tetris.c -lncurses
run: tetris tetris.c
	./tetris

