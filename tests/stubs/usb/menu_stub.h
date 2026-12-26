/* The few bits of the menu that usb_comm.c touches (tests/usb_card_test.c). */
#ifndef MENU_STUB_H
#define MENU_STUB_H
#include <stdbool.h>
#include <stddef.h>
typedef struct { int device_type, tv_type; bool detect_cic_seed, clear_rdram; void *cheat_list; } boot_params_t;
typedef struct { const char *storage_prefix; int next_mode; boot_params_t *boot_params; struct { bool archive, reload; } browser; } menu_t;
enum { MENU_MODE_BOOT = 1, BOOT_DEVICE_TYPE_ROM = 1, BOOT_TV_TYPE_PASSTHROUGH = 1 };
typedef struct path_s path_t;
path_t *path_init (const char *prefix, char *path);
char *path_get (path_t *path);
void path_free (path_t *path);
void sound_deinit (void);
void folder_index_forget (void);
void usb_comm_poll (menu_t *menu);
#endif
