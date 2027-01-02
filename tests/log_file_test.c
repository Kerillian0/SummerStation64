/* The menu's log and a big game in the cart (src/menu/log_file.c): libdragon puts every USB message at 56 MB in
   the cart's memory, so once a game that reaches it is loading, lines are only kept in memory. */
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* what the rest of the file needs of libdragon */
#define debugf(...) ((void) 0)
static inline uint32_t io_read (uint32_t address) { (void) address; return 0; }
static inline void io_write (uint32_t address, uint32_t value) { (void) address; (void) value; }
static inline bool is_memory_expanded (void) { return false; }

static int sent;
int __real_write (int file, char *ptr, int len) { (void) file; (void) ptr; sent++; return len; }

#include "../src/menu/log_file.c"

void __real___inspector_assertion (const char *expression, const char *msg, va_list args) { (void) expression; (void) msg; (void) args; }

bool safe_file_replace (const char *from, const char *to) { (void) from; (void) to; return true; }

static int checks, failed;
#define CHECK(what, ok) do { checks++; if (!(ok)) { failed++; printf("FAILED: %s\n", what); } } while (0)

static bool goes_out (int file) {
    int before = sent;
    char line[] = "ra test\n";
    size_t at = head;
    CHECK("written in full", __wrap_write(file, line, 8) == 8);
    CHECK("kept in memory", file != 2 || (head == at + 8 && memcmp(ring + at, line, 8) == 0));
    return sent == before + 1;
}

int main (void) {
    CHECK("no game: sent", goes_out(2));
    log_file_game_in_cart(48 << 20);
    CHECK("48 MB: sent", goes_out(2));
    log_file_game_in_cart(56 << 20);
    CHECK("56 MB, ending where the log begins: sent", goes_out(2));
    log_file_game_in_cart((56 << 20) + 1);
    CHECK("one byte more: not sent", !goes_out(2));
    log_file_game_in_cart(64 << 20);
    CHECK("64 MB: not sent", !goes_out(2));
    CHECK("files are still written", goes_out(3));
    log_file_game_in_cart(0);
    CHECK("the game didn't load: sent again", goes_out(2));
    printf("%d checks, %d failed\n", checks, failed);
    return failed ? 1 : 0;
}
