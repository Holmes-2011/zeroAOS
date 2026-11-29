#include "term.h"
#include "shell.h"
#include "kstring.h"

static char cells[TERM_ROWS][TERM_COLS];
static unsigned char dirty[TERM_ROWS];
static int row, col;
static char line[TERM_LINE_MAX + 1];
static int line_len;

static void mark(int r) {
    if (r >= 0 && r < TERM_ROWS) dirty[r] = 1;
}

static void mark_all(void) {
    int i;
    for (i = 0; i < TERM_ROWS; i++) dirty[i] = 1;
}

static void scroll(void) {
    memmove(cells[0], cells[1], sizeof(cells[0]) * (TERM_ROWS - 1));
    memset(cells[TERM_ROWS - 1], 0, sizeof(cells[0]));
    row = TERM_ROWS - 1;
    col = 0;
    mark_all();
}

static void newline(void) {
    row++;
    col = 0;
    if (row >= TERM_ROWS) scroll();
    else mark(row);
}

void term_init(void) {
    memset(cells, 0, sizeof(cells));
    memset(line, 0, sizeof(line));
    line_len = 0;
    row = 0;
    col = 0;
    mark_all();
}

void term_clear(void) {
    memset(cells, 0, sizeof(cells));
    row = 0;
    col = 0;
    mark_all();
}

void term_putc(char c) {
    if (c == '\n') { newline(); return; }
    if (c == '\r') { col = 0; return; }
    if (c == '\b') {
        if (col > 0) { col--; cells[row][col] = ' '; mark(row); }
        return;
    }
    if (c < 0x20 || c > 0x7E) c = '?';
    cells[row][col] = c;
    mark(row);
    col++;
    if (col >= TERM_COLS) newline();
}

void term_input_char(char c) {
    if (c == '\n') {
        term_putc('\n');
        line[line_len] = 0;
        shell_exec_line(line);
        line_len = 0;
        shell_prompt();
        return;
    }
    if (c == '\b') {
        if (line_len > 0) {
            line_len--;
            term_putc('\b');
            term_putc(' ');
            term_putc('\b');
        }
        return;
    }
    if (c >= ' ' && c <= '~' && line_len < TERM_LINE_MAX) {
        line[line_len++] = c;
        term_putc(c);
    }
}

int term_row_dirty(int r) { return (r >= 0 && r < TERM_ROWS) ? dirty[r] : 0; }
void term_row_clean(int r) { if (r >= 0 && r < TERM_ROWS) dirty[r] = 0; }
int term_cursor_row(void) { return row; }
int term_cursor_col(void) { return col; }
char term_cell(int r, int c) { return (r >= 0 && r < TERM_ROWS && c >= 0 && c < TERM_COLS) ? cells[r][c] : ' '; }
