/**
 * @file card.c
 * @brief Files on the N64's SD card, through the menu's USB commands (see card.h).
 */

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "card.h"

/* One request's data. The cart drops what the menu doesn't take within a
   second, and the menu does nothing else while it writes a piece. */
#define PIECE       (64 * 1024)
#define PACKET_MOST (1024 * 1024)
#define TRIES       (4)

static card_link_t link;
static unsigned int request_number;
static uint8_t packet[PACKET_MOST];

/* The data of the answer being collected. */
static uint8_t *answer;
static uint32_t answer_length, answer_room;

void card_use (const card_link_t *use) {
    link = *use;
}

const char *card_error (int result) {
    static char text[64];
    switch (result) {
        case CARD_OK: return "done";
        case CARD_SILENT: return "the menu did not answer (is the N64 on, with the menu showing?)";
        case CARD_LINK: return "the USB link failed";
        case CARD_TOO_OLD: return "the menu on the N64 is too old for this";
        case CARD_DIFFERENT: return "what the card holds is not what was sent";
        case CARD_NO_MEMORY: return "the PC ran out of memory";
        case 1: return "the card had a read or write error";
        case CARD_NO_FILE: return "there is no such file on the card";
        case CARD_NO_PATH: return "there is no such folder on the card";
        case 7: return "the card is full, or the file can't be changed";
        case 8: return "a file of that name is there already";
        case 16: return "the menu has a zip open: go back out of it first";
        default:
            snprintf(text, sizeof(text), "the card answered with error %d", result);
            return text;
    }
}

static bool answer_add (const uint8_t *data, uint32_t length) {
    if (answer_length + length + 1 > answer_room) {
        uint32_t room = (answer_length + length + 1) * 2;
        uint8_t *bigger = realloc(answer, room);
        if (!bigger) {
            return false;
        }
        answer = bigger;
        answer_room = room;
    }
    memcpy(answer + answer_length, data, length);
    answer_length += length;
    answer[answer_length] = '\0';
    return true;
}

/* Is this text the answer to any numbered request? Ours: *ours and *result. */
static bool is_answer (const char *text, const char *id, bool *ours, int *result) {
    size_t length = strlen(id);
    *ours = (strncmp(text, id, length) == 0) && (text[length] == ':');
    if (*ours) {
        const char *rest = text + length + 1;
        if (strncmp(rest, "error:", 6) == 0) {
            *result = atoi(rest + 6);
            if (*result <= 0) {
                *result = CARD_LINK;
            }
        } else {
            *result = CARD_OK;
        }
        return true;
    }
    static const char *names[] = { "list-dir:", "stat:", "get-file:", "put-file:", "make-dir:", "delete:", "rename:", "free-space:" };
    for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
        size_t n = strlen(names[i]);
        if (strncmp(text, names[i], n) == 0 && text[n] >= '0' && text[n] <= '9') {
            return true;
        }
    }
    return false;
}

/* Send a command once and wait for its answer. */
static int request_once (const char *name, const void *arguments, uint32_t arguments_length, const void *data, uint32_t data_length) {
    char id[32];
    snprintf(id, sizeof(id), "%s:%u", name, ++request_number);
    uint32_t id_length = (uint32_t) strlen(id);
    uint32_t total = id_length + 1 + arguments_length + data_length;
    uint8_t *message = malloc(total);
    if (!message) {
        return CARD_NO_MEMORY;
    }
    memcpy(message, id, id_length);
    message[id_length] = ' ';
    memcpy(message + id_length + 1, arguments, arguments_length);
    if (data_length) {
        memcpy(message + id_length + 1 + arguments_length, data, data_length);
    }
    bool sent = link.send(PACKET_TEXT, message, total);
    free(message);
    if (!sent) {
        return CARD_LINK;
    }

    answer_length = 0;
    for (;;) {
        int type = 0;
        uint32_t length = 0;
        int got = link.receive(&type, packet, sizeof(packet) - 1, &length, link.timeout_ms);
        if (got < 0) {
            return CARD_LINK;
        }
        if (got == 0) {
            return CARD_SILENT;
        }
        if (type == PACKET_BINARY) {
            if (!answer_add(packet, length)) {
                return CARD_NO_MEMORY;
            }
        } else if (type == PACKET_TEXT) {
            packet[length] = '\0';
            bool ours = false;
            int result = CARD_OK;
            if (is_answer((const char *) packet, id, &ours, &result)) {
                if (ours) {
                    return result;
                }
                answer_length = 0;      /* an earlier request's late answer: so was the data before it */
            } else if (strncmp((const char *) packet, "Unknown command", 15) == 0) {
                return CARD_TOO_OLD;
            } else if (link.log) {
                link.log((const char *) packet, length);
            }
        }
    }
}

/* Only for commands that may safely run twice. */
static int request (const char *name, const void *arguments, uint32_t arguments_length, const void *data, uint32_t data_length) {
    int result = CARD_SILENT;
    for (int i = 0; i < TRIES && result == CARD_SILENT; i++) {
        result = request_once(name, arguments, arguments_length, data, data_length);
    }
    return result;
}

/* "<attributes> <size> <date> <time> <name>": the line's end, or NULL. */
static char *read_entry (char *line, card_entry_t *entry) {
    char *end = strchr(line, '\n');
    unsigned int attributes, date, time;
    int name_at = 0;
    if (!end) {
        return NULL;
    }
    *end = '\0';
    if (sscanf(line, "%u %" SCNu64 " %u %u %n", &attributes, &entry->size, &date, &time, &name_at) != 4 || name_at == 0) {
        return NULL;
    }
    entry->folder = (attributes & 0x10) != 0;
    snprintf(entry->name, sizeof(entry->name), "%s", line + name_at);
    return end + 1;
}

int card_stat (const char *path, card_entry_t *entry) {
    int result = request("stat", path, (uint32_t) strlen(path) + 1, NULL, 0);
    if (result == CARD_OK && (answer_length == 0 || !read_entry((char *) answer, entry))) {
        return CARD_DIFFERENT;
    }
    return result;
}

int card_list (const char *path, card_entry_t **entries, int *count) {
    *entries = NULL;
    *count = 0;
    int result = request("list-dir", path, (uint32_t) strlen(path) + 1, NULL, 0);
    if (result != CARD_OK || answer_length == 0) {
        return result;
    }
    int lines = 0;
    for (uint32_t i = 0; i < answer_length; i++) {
        lines += (answer[i] == '\n');
    }
    card_entry_t *list = calloc(lines + 1, sizeof(card_entry_t));
    if (!list) {
        return CARD_NO_MEMORY;
    }
    char *at = (char *) answer;
    while (*count < lines && (at = read_entry(at, &list[*count])) != NULL) {
        (*count)++;
    }
    if (*count != lines) {
        free(list);
        *count = 0;
        return CARD_DIFFERENT;
    }
    *entries = list;
    return CARD_OK;
}

/* One piece of a file; it is `length` bytes long or the answer counts as lost. */
static int read_piece (const char *path, uint64_t offset, uint32_t length) {
    char arguments[640];
    int n = snprintf(arguments, sizeof(arguments), "%" PRIu64 " %u %s", offset, (unsigned int) length, path);
    if (n < 0 || n >= (int) sizeof(arguments)) {
        return CARD_NO_PATH;
    }
    int result = CARD_DIFFERENT;
    for (int i = 0; i < TRIES && result == CARD_DIFFERENT; i++) {
        result = request("get-file", arguments, (uint32_t) n + 1, NULL, 0);
        if (result == CARD_OK && answer_length != length) {
            result = CARD_DIFFERENT;
        }
    }
    return result;
}

int card_read (const char *path, uint8_t **data, uint64_t *size, card_progress_t *progress) {
    card_entry_t entry;
    *data = NULL;
    int result = card_stat(path, &entry);
    if (result != CARD_OK) {
        return result;
    }
    if (entry.folder) {
        return CARD_NO_FILE;
    }
    uint8_t *file = malloc(entry.size + 1);
    if (!file) {
        return CARD_NO_MEMORY;
    }
    for (uint64_t at = 0; at < entry.size; ) {
        uint32_t length = (entry.size - at > PIECE) ? PIECE : (uint32_t) (entry.size - at);
        result = read_piece(path, at, length);
        if (result != CARD_OK) {
            free(file);
            return result;
        }
        memcpy(file + at, answer, length);
        at += length;
        if (progress) {
            progress(at, entry.size);
        }
    }
    *data = file;
    *size = entry.size;
    return CARD_OK;
}

int card_write (const char *path, const uint8_t *data, uint64_t size, card_progress_t *writing, card_progress_t *checking) {
    uint64_t at = 0;
    do {        /* once for an empty file too */
        char arguments[640];
        uint32_t length = (size - at > PIECE) ? PIECE : (uint32_t) (size - at);
        int n = snprintf(arguments, sizeof(arguments), "%" PRIu64 " %s", at, path);
        if (n < 0 || n >= (int) sizeof(arguments)) {
            return CARD_NO_PATH;
        }
        int result = request("put-file", arguments, (uint32_t) n + 1, data + at, length);
        if (result != CARD_OK) {
            return result;
        }
        at += length;
        if (writing) {
            writing(at, size);
        }
    } while (at < size);

    card_entry_t entry;
    int result = card_stat(path, &entry);
    if (result != CARD_OK) {
        return result;
    }
    if (entry.folder || entry.size != size) {
        return CARD_DIFFERENT;
    }
    for (at = 0; at < size; ) {
        uint32_t length = (size - at > PIECE) ? PIECE : (uint32_t) (size - at);
        result = read_piece(path, at, length);
        if (result != CARD_OK) {
            return result;
        }
        if (memcmp(answer, data + at, length) != 0) {
            return CARD_DIFFERENT;
        }
        at += length;
        if (checking) {
            checking(at, size);
        }
    }
    return CARD_OK;
}

int card_delete (const char *path) {
    int result = request_once("delete", path, (uint32_t) strlen(path) + 1, NULL, 0);
    if (result == CARD_SILENT) {        /* it may have been done, and only the answer lost */
        result = request("delete", path, (uint32_t) strlen(path) + 1, NULL, 0);
        if (result == CARD_NO_FILE) {
            result = CARD_OK;
        }
    }
    return result;
}

int card_rename (const char *from, const char *to) {
    char arguments[1100];
    size_t a = strlen(from) + 1, b = strlen(to) + 1;
    if (a + b > sizeof(arguments)) {
        return CARD_NO_PATH;
    }
    memcpy(arguments, from, a);
    memcpy(arguments + a, to, b);
    int result = CARD_SILENT;
    for (int i = 0; i < TRIES && result == CARD_SILENT; i++) {
        result = request_once("rename", arguments, (uint32_t) (a + b), NULL, 0);
        if (result == CARD_SILENT) {    /* was it done, and only the answer lost? */
            card_entry_t entry;
            int source = card_stat(from, &entry);
            if (source == CARD_NO_FILE && card_stat(to, &entry) == CARD_OK) {
                return CARD_OK;
            }
            if (source != CARD_OK) {
                return source;
            }
        }
    }
    return result;
}

int card_send_build (const uint8_t *data, uint64_t size, void (*step) (const char *text), card_progress_t *progress) {
    card_entry_t entry;
    step("Copying the build to the card, beside the menu in use");
    int result = card_write(CARD_NEW_MENU, data, size, progress, NULL);
    if (result != CARD_OK) {
        if (result != CARD_LINK && result != CARD_TOO_OLD && result != CARD_SILENT) {
            card_delete(CARD_NEW_MENU);
        }
        return result;
    }

    step("Checked: the copy matches. Swapping it in");
    result = card_stat(CARD_MENU, &entry);
    bool had_menu = (result == CARD_OK);
    if (!had_menu && result != CARD_NO_FILE) {
        return result;
    }
    if (had_menu) {
        result = card_delete(CARD_OLD_MENU);
        if (result != CARD_OK && result != CARD_NO_FILE) {
            return result;
        }
        result = card_rename(CARD_MENU, CARD_OLD_MENU);
        if (result != CARD_OK) {
            return result;
        }
    }
    result = card_rename(CARD_NEW_MENU, CARD_MENU);
    if (result != CARD_OK) {
        if (had_menu) {
            card_rename(CARD_OLD_MENU, CARD_MENU);
        }
        return result;
    }
    result = card_stat(CARD_MENU, &entry);
    return (result == CARD_OK && entry.size != size) ? CARD_DIFFERENT : result;
}
