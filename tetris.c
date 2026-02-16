#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <stdbool.h>
#include <assert.h>
#include <ncurses.h>
#include <locale.h>
#include <string.h>
#include <ctype.h>
#include <time.h>


int HPAD = 0;
int VPAD = 0;

#define B_HEIGHT 22
#define B_WIDTH 10

static uint64_t now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000ull + (uint64_t)ts.tv_nsec / 1000000ull;
}

// 4x4 bitmasks for tetronimos and their rotations
const uint16_t shapes[7][4] = {
    {0b0000000011110000, 0b0100010001000100, 0b0000000011110000, 0b0100010001000100}, // I
    {0b0000011100010000, 0b0010001001100000, 0b0100011100000000, 0b0011001000100000}, // J
    {0b0000011101000000, 0b0110001000100000, 0b0001011100000000, 0b0010001000110000}, // L
    {0b0000011001100000, 0b0000011001100000, 0b0000011001100000, 0b0000011001100000}, // O
    {0b0000001101100000, 0b0000010001100010, 0b0000001101100000, 0b0000010001100010}, // S
    {0b0000011100100000, 0b0010011000100000, 0b0010011100000000, 0b0010001100100000}, // T
    {0b0000011000110000, 0b0000001001100100, 0b0000011000110000, 0b0000001001100100}, // Z
};

typedef struct {
    int x,y;
    uint8_t piece_type;
    uint8_t rot;
} Piece;

typedef struct {
    int h; 
    int w; 
    bool game_over;
    Piece curr_piece;
    Piece next_piece;
    bool show_placement_preview;
    bool show_score;
    uint32_t fall_interval_ms;
    int lines_cleared;
    uint8_t board[B_HEIGHT][B_WIDTH];
} Tetris;

void display_frame(Tetris *t);

Piece random_piece(void) {
    return (Piece) {
        .y = 0,
        .x = 3,
        .piece_type = rand()%7,
        .rot = 0,
    };
}

bool check_collision(Tetris *t, Piece piece) {
    uint16_t mask = shapes[piece.piece_type][piece.rot];
    for (int i = 0; i < 16; i++) {
        if ((mask >> i) & 1u) {
            int dy = i / 4;
            int dx = i % 4;
            int x = piece.x + dx;
            int y = piece.y + dy;
            if (x<0 || x>B_WIDTH-1)
                return true;
            if (y>B_HEIGHT-1)
                return true;
            if (t->board[y][x])
                return true;
        }
    }
    return false;
}

void clear_lines(Tetris *t) {
    int row = B_HEIGHT-1;
    while (row) {
        bool filled = true;
        for (int col=0; col<B_WIDTH; col++) {
            if (!t->board[row][col])
                filled = false;
        }
        if (filled) {
            t->lines_cleared++;
            t->fall_interval_ms -= (float)t->fall_interval_ms/(float)100;
            // animate line clear
            for (int x=0; x<B_WIDTH/2; x++) {
                t->board[row][B_WIDTH/2+x] = 0;
                t->board[row][B_WIDTH/2-x] = 0;
                display_frame(t);
                usleep(30*1000);
            }
            // shift everything down
            for (int y=row; y>0; y--) {
                for (int x=0; x<B_WIDTH; x++) {
                    t->board[y][x] = t->board[y-1][x];
                }
            }
            display_frame(t);
        } else
            row--;
    }
}

void place_piece(Tetris *t) {
    uint16_t mask = shapes[t->curr_piece.piece_type][t->curr_piece.rot];
    for (int i = 0; i < 16; i++) {
        if ((mask >> i) & 1u) {
            int dy = i / 4;
            int dx = i % 4;
            int x = t->curr_piece.x + dx;
            int y = t->curr_piece.y + dy;
            t->board[y][x] = t->curr_piece.piece_type+1;
        }
    }
    t->curr_piece = t->next_piece;
    t->next_piece = random_piece();
    clear_lines(t);
    t->game_over = check_collision(t, t->curr_piece);
}

bool try_move(Tetris *t, int dy, int dx) {
    t->curr_piece.x += dx;
    t->curr_piece.y += dy;
    if (check_collision(t, t->curr_piece)) {
        t->curr_piece.x -= dx;
        t->curr_piece.y -= dy;
        if (dy>0) {
            place_piece(t);
        }
        return false;
    }
    return true;
}

void hard_drop(Tetris *t) {
    while (try_move(t, 1, 0)) {}
}

void try_rotate(Tetris *t, int direction) {
    t->curr_piece.rot = (4+t->curr_piece.rot+direction)%4;
    if (check_collision(t, t->curr_piece)) {
        t->curr_piece.rot = (4+t->curr_piece.rot-direction)%4;
    }
}

void render_tile(uint8_t piece_type, int row, int col) {
    char *tile = "\u2588\u2588";
    if (piece_type==0)
        tile = "  ";
    attron(COLOR_PAIR(piece_type));
    mvprintw(VPAD+row, HPAD+2*col, tile);
    attron(COLOR_PAIR(8));
}

void render_board(Tetris *t) {
    for (int row=2; row<B_HEIGHT; row++)
        for (int col=0; col<B_WIDTH; col++)
            render_tile(t->board[row][col], row, col);
    attron(COLOR_PAIR(9));
    for (int y=1; y<B_HEIGHT+1; y++) {
        mvprintw(VPAD+y, HPAD-1, "\u2588");
        mvprintw(VPAD+y, HPAD+B_WIDTH*2, "\u2588");
    }
    for (int x=-1; x<B_WIDTH*2+1; x++) {
        mvprintw(VPAD-1+2, HPAD+x, "\u2588");
        mvprintw(VPAD+B_HEIGHT, HPAD+x, "\u2588");
    }
    attron(COLOR_PAIR(8));
}

void render_curr_piece(Tetris *t) {
    uint16_t mask = shapes[t->curr_piece.piece_type][t->curr_piece.rot];
    for (int i = 0; i < 16; i++) {
        if ((mask >> i) & 1u) {
            int dy = i / 4;
            int dx = i % 4;
            int x = t->curr_piece.x + dx;
            int y = t->curr_piece.y + dy;
            render_tile(t->curr_piece.piece_type+1, y, x);
        }
    }
}

void render_next_piece(Tetris *t) {
    uint16_t mask = shapes[t->next_piece.piece_type][t->next_piece.rot];
    for (int i = 0; i < 16; i++) {
        if ((mask >> i) & 1u) {
            int dy = i / 4;
            int dx = i % 4;
            int x = B_WIDTH + 3 + dx;
            int y = B_HEIGHT/2 - 3 + dy;
            render_tile(t->next_piece.piece_type+1, y, x);
        }
    }
}

void render_score(Tetris *t) {
    mvprintw(VPAD, HPAD, "score: %d", t->lines_cleared);
    // mvprintw(VPAD-1, HPAD, "fall time: %d", t->fall_interval_ms);
}

void render_placement_preview(Tetris *t) {
    Piece p = t->curr_piece;
    for (;;) {
        p.y++;
        if (check_collision(t, p)) {
            p.y--;
            break;
        }
    }
    uint16_t mask = shapes[p.piece_type][p.rot];
    for (int i = 0; i < 16; i++) {
        if ((mask >> i) & 1u) {
            int dy = i / 4;
            int dx = i % 4;
            int x = p.x + dx;
            int y = p.y + dy;
            render_tile(9, y, x);
        }
    }
}

void display_frame(Tetris *t) {
    clear();
    render_board(t);
    if (t->show_placement_preview)
        render_placement_preview(t);
    if (t->show_score)
        render_score(t);
    render_curr_piece(t);
    render_next_piece(t);
    refresh();
}

void set_padding(Tetris *t) {
    int rows, cols;
    getmaxyx(stdscr, rows, cols);
    HPAD = (cols - t->w)/2-2;
    VPAD = (rows - t->h)/2;
}

int main (void) {
    srand(now_ms());
    setlocale(LC_ALL, "");
    initscr();              // start curses mode
    cbreak();               // disable line buffering
    noecho();               // don't echo typed chars
    keypad(stdscr, TRUE);   // enable function keys, arrows, etc.
    // nodelay(stdscr, TRUE);  // non-blocking getch()
    timeout(16);
    curs_set(0);            // 0 hide, 1 normal, 2 very visible
    set_escdelay(0);
    start_color();
    use_default_colors();
    init_pair(1, -1, -1);
    init_pair(2, 1, -1);
    init_pair(3, 2, -1);
    init_pair(4, 3, -1);
    init_pair(5, 4, -1);
    init_pair(6, 5, -1);
    init_pair(7, 6, -1);
    init_pair(8, 7, -1);
    init_pair(9, 0, -1);

    Tetris tetris;
    memset(&tetris.board, 0, B_HEIGHT*B_WIDTH);
    tetris.h = 24;
    tetris.w = 12;
    tetris.game_over = false;
    tetris.curr_piece = random_piece();
    tetris.next_piece = random_piece();
    tetris.show_placement_preview = true;
    tetris.show_score = true;
    set_padding(&tetris);
    display_frame(&tetris);
    uint64_t last_ms = now_ms();
    uint32_t gravity_accum_ms = 0;
    tetris.fall_interval_ms = 500;
    tetris.lines_cleared = 0;

    for (;;) {
        int ch = getch();
        if (ch=='q') break;
        if (ch==27) break;
        if (ch == KEY_RESIZE) set_padding(&tetris);
        if (!tetris.game_over) {
            if (ch=='j') try_rotate(&tetris, -1); 
            if (ch=='k'||ch==KEY_UP||ch=='w') try_rotate(&tetris, 1); 
            if (ch=='a'||ch==KEY_LEFT) try_move(&tetris, 0, -1);
            if (ch=='d'||ch==KEY_RIGHT) try_move(&tetris, 0, 1);
            if (ch=='s'||ch==KEY_DOWN) try_move(&tetris, 1, 0);
            if (ch==' '||ch=='\n') hard_drop(&tetris);
            if (ch=='p') tetris.show_placement_preview = !tetris.show_placement_preview;
            if (ch=='l') tetris.show_score = !tetris.show_score;

            display_frame(&tetris);

            uint64_t t = now_ms();
            uint64_t dt = t - last_ms;
            last_ms = t;

            if (dt > 100) dt = 100;

            gravity_accum_ms += (uint32_t)dt;

            while (gravity_accum_ms >= tetris.fall_interval_ms) {
                gravity_accum_ms -= tetris.fall_interval_ms;

                if (!try_move(&tetris, 1, 0)) {
                    gravity_accum_ms = 0;
                    break;
                }
            }
        }
        display_frame(&tetris);
    }

    endwin();
    return 0;
}
