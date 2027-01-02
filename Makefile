PROJECT_NAME = N64FlashcartMenu

.DEFAULT_GOAL := all

SOURCE_DIR = src
ASSETS_DIR = assets
FILESYSTEM_DIR = filesystem
BUILD_DIR = build
OUTPUT_DIR = output

# uncomment the following line to support preview API's in libDragon.
# LIBDRAGON_PREVIEW = 2

MENU_VERSION ?= "Preview release"
BUILD_TIMESTAMP = "$(shell TZ='UTC' date "+%Y-%m-%d %H:%M:%S %:z")"

include $(N64_INST)/include/n64.mk

N64_ROM_SAVETYPE = none
N64_ROM_RTC = 1
N64_ROM_REGIONFREE = 1
N64_ROM_REGION = E
N64_ROM_EXPANSIONPAK = recommended

# SummerStation64: code is built for size (-Os), which on a 4MB console leaves
# about 150 KB more memory free than libdragon's usual -O2. Files that crunch
# data (SPEED_OBJS below) stay on -O2.
N64_CFLAGS += -Os
N64_CFLAGS += -iquote $(SOURCE_DIR) -iquote $(ASSETS_DIR) -I $(SOURCE_DIR)/libs -isystem $(SOURCE_DIR)/libs/miniz -flto=auto $(FLAGS)

SRCS = \
	main.c \
	boot/boot.c \
	boot/cheats.c \
	boot/cic.c \
	boot/reboot.S \
	flashcart/64drive/64drive_ll.c \
	flashcart/64drive/64drive.c \
	flashcart/flashcart_utils.c \
	flashcart/ed64/ed64_proseries.c \
	flashcart/ed64/ed64_vseries.c \
	flashcart/ed64/ed64_vseries_ll.c \
	flashcart/ed64/ed64_xseries.c \
	flashcart/ed64/ed64_xseries_ll.c \
	flashcart/ed64/ed64_pseudo_state.c \
	flashcart/flashcart.c \
	flashcart/sc64/sc64_ll.c \
	flashcart/sc64/sc64.c \
	libs/libspng/spng/spng.c \
	libs/miniz/miniz_tdef.c \
	libs/miniz/miniz_tinfl.c \
	libs/miniz/miniz_zip.c \
	libs/miniz/miniz.c \
	libs/tjpgd/tjpgd.c \
	menu/ini_parser.c \
	menu/actions.c \
	menu/controls.c \
	menu/play_stats.c \
	menu/play_years.c \
	menu/game_status.c \
	menu/game_status_list.c \
	menu/save_backup.c \
	menu/frame_rate.c \
	menu/title_font.c \
	menu/games_ui.c \
	menu/game_info_ui.c \
	menu/game_info_tabs.c \
	menu/manual_pak.c \
	menu/manual_file.c \
	menu/manual_reader.c \
	menu/manual_crop.c \
	menu/game_notes.c \
	menu/game_notes_parse.c \
	menu/save_peek.c \
	menu/save_peek_oot.c \
	menu/game_info_box.c \
	menu/game_facts.c \
	menu/font_choice.c \
	menu/display_name.c \
	menu/safe_file.c \
	menu/menu_options.c \
	menu/sort_order.c \
	menu/folder_memory.c \
	menu/debug_stats.c \
	menu/crash_screen.c \
	menu/safe_mode.c \
	menu/carousel_art.c \
	menu/audio_player.c \
	menu/bookkeeping.c \
	menu/cart_load.c \
	menu/datel_codes.c \
	menu/disk_info.c \
	menu/fonts.c \
	menu/hdmi.c \
	menu/id3_parser.c \
	menu/jpeg_decoder.c \
	menu/menu.c \
	menu/path.c \
	menu/png_decoder.c \
	menu/rom_info.c \
	menu/settings.c \
	menu/simple_mode.c \
	menu/showcase.c \
	menu/simple_pick.c \
	menu/sound.c \
	menu/cover_shelf.c \
	menu/shrink_wrap.c \
	menu/title_logo.c \
	menu/folder_peek.c \
	menu/retro_compat.c \
	menu/retro_compat_parse.c \
	menu/folder_index.c \
	menu/folder_hint.c \
	menu/theme_browse.c \
	menu/wallpaper.c \
	menu/day_night.c \
	menu/overlay.c \
	menu/accent_follow.c \
	menu/collection_theme.c \
	menu/avatar_crop.c \
	menu/mix_match.c \
	menu/menu_name.c \
	menu/theme_shuffle.c \
	menu/settings_backup.c \
	menu/bg_effect.c \
	menu/memory_log.c \
	menu/log_file.c \
	menu/tab_names.c \
	menu/metadata_clear.c \
	menu/cover_pick.c \
	menu/achievements.c \
	menu/achievements_ui.c \
	menu/attract.c \
	menu/screen_dim.c \
	menu/settings_help.c \
	menu/settings_search.c \
	menu/library_stats.c \
	menu/setup_wizard.c \
	menu/whats_new.c \
	menu/animations.c \
	menu/assistant.c \
	menu/assistant_ask.c \
	menu/assistant_list.c \
	menu/assistant_saved.c \
	menu/cover_clip.c \
	menu/cover_deal.c \
	menu/cart_model.c \
	menu/game_start.c \
	menu/avatars.c \
	menu/avatar_pick.c \
	menu/art_trim.c \
	menu/card_themes.c \
	menu/theme_pack.c \
	menu/card_music.c \
	menu/volume.c \
	menu/profiles.c \
	menu/profile_pick.c \
	menu/theme_editor.c \
	menu/tv_patterns.c \
	menu/pad_test.c \
	menu/versions_screen.c \
	menu/name_keyboard.c \
	menu/game_marks.c \
	menu/favorite_toggle.c \
	menu/cheat_ready.c \
	menu/cheat_menu.c \
	menu/cheat_text.c \
	menu/cheat_lists.c \
	menu/cheat_add.c \
	menu/file_rename.c \
	menu/shot_png.c \
	menu/party.c \
	menu/dd_pair.c \
	menu/retro.c \
	menu/game_info_more.c \
	menu/clip.c \
	menu/region_pick.c \
	menu/art_report.c \
	menu/hidden_games.c \
	menu/letter_wheel.c \
	menu/collections.c \
	menu/collections_ui.c \
	menu/my_collections.c \
	menu/collection_edit.c \
	menu/box3d.c \
	menu/box_motion.c \
	menu/hack_games.c \
	menu/dump_check.c \
	menu/game_data.c \
	menu/review_scores.c \
	menu/memory_note.c \
	menu/logo_shots.c \
	menu/screenshot.c \
	menu/art_tint.c \
	menu/theme_parse.c \
	menu/games_folders.c \
	menu/games_filter.c \
	menu/rom_hacks.c \
	menu/game_learn.c \
	menu/intro.c \
	menu/baked_art.c \
	menu/baked_meta.c \
	menu/game_index.c \
	menu/builtin_themes.c \
	menu/intro_logo.c \
	menu/cover_list.c \
	menu/cover_row.c \
	menu/cover_grid.c \
	menu/cover_grid_move.c \
	menu/tabs.c \
	menu/folders_ui.c \
	menu/start_menu.c \
	menu/theme.c \
	menu/menu_features.c \
	menu/zip_entry_count.c \
	menu/video_clip_check.c \
	menu/video_preview.c \
	menu/ui_components/background.c \
	menu/ui_components/boxart.c \
	menu/ui_components/common.c \
	menu/ui_components/context_menu.c \
	menu/ui_components/file_info.c \
	menu/ui_components/file_list.c \
	menu/ui_components/tabs.c \
	menu/usb_comm.c \
	menu/views/browser.c \
	menu/views/credits.c \
	menu/views/datel_code_editor.c \
	menu/views/error.c \
	menu/views/extract_file.c \
	menu/views/fault.c \
	menu/views/file_info.c \
	menu/views/history_favorites.c \
	menu/views/image_viewer.c \
	menu/views/text_viewer.c \
	menu/views/load_disk.c \
	menu/views/load_emulator.c \
	menu/views/load_rom.c \
	menu/views/music_player.c \
	menu/views/startup.c \
	menu/views/system_info.c \
	menu/views/settings_editor.c \
	menu/views/features_menu.c \
	menu/views/settings_menu.c \
	menu/views/rtc.c \
	menu/views/flashcart_info.c \
	menu/views/cpakfs_manager.c \
	menu/views/cpak_dump_info.c \
	menu/views/cpak_note_dump_info.c \
	utils/cpakfs_utils.c \
	utils/fs.c \
	utils/utf_converter.c \

FONTS = \
	Firple-Bold.ttf

SOUNDS_WAV = \
	cursorsound.wav \
	back.wav \
	bgm.wav \
	enter.wav \
	error.wav \
	intro.wav \
	settings.wav \
	thunk.wav

SOUNDS_XM ?=

IMAGES = \
	expansion_pak.png \
	jumper_pak.png \
	button.png \
	button_icons.png \
	button_icons_240p.png \
	heart.png \
	port.png \
	mark_check.png \
	mark_cross.png \
	mark_question.png \
	corner.png \
	edge_corner.png \
	avatar_disc.png \
	logo_holo.png \
	logo_stripes.png \
	cart_back.png \
	cart_front.png \
	cart_bottom.png \
	fairy.png \
	fairy_butterfly.png \
	fairy_wisp.png \
	fairy_dragonfly.png \
	sparkle.png \
	glow.png \
	settings_icons.png \
	accessory_icons.png \
	overlay_snow.png \
	overlay_leaf.png \
	overlay_petal.png \
	overlay_rain.png \
	overlay_bubble.png \
	overlay_confetti.png \
	palm.png

# The smallest formats that hold them: 16 colors for the paks, 16 shades for the button disc.
MKSPRITE_FLAGS ?= --format CI4
$(FILESYSTEM_DIR)/menu/sprites/button.sprite: MKSPRITE_FLAGS=--format I4
# The hint buttons after the controller (make_button_icons.py): full color, soft edges.
$(FILESYSTEM_DIR)/menu/sprites/button_icons.sprite: MKSPRITE_FLAGS=--format RGBA32
$(FILESYSTEM_DIR)/menu/sprites/button_icons_240p.sprite: MKSPRITE_FLAGS=--format RGBA32
$(FILESYSTEM_DIR)/menu/sprites/heart.sprite: MKSPRITE_FLAGS=--format I4
$(FILESYSTEM_DIR)/menu/sprites/port.sprite: MKSPRITE_FLAGS=--format I4
$(FILESYSTEM_DIR)/menu/sprites/mark_check.sprite: MKSPRITE_FLAGS=--format I4
$(FILESYSTEM_DIR)/menu/sprites/mark_cross.sprite: MKSPRITE_FLAGS=--format I4
$(FILESYSTEM_DIR)/menu/sprites/mark_question.sprite: MKSPRITE_FLAGS=--format I4
$(FILESYSTEM_DIR)/menu/sprites/corner.sprite: MKSPRITE_FLAGS=--format I4
$(FILESYSTEM_DIR)/menu/sprites/edge_corner.sprite: MKSPRITE_FLAGS=--format I4
$(FILESYSTEM_DIR)/menu/sprites/settings_icons.sprite: MKSPRITE_FLAGS=--format I4
$(FILESYSTEM_DIR)/menu/sprites/accessory_icons.sprite: MKSPRITE_FLAGS=--format I4
$(FILESYSTEM_DIR)/menu/sprites/avatar_disc.sprite: MKSPRITE_FLAGS=--format I4
$(FILESYSTEM_DIR)/menu/sprites/logo_holo.sprite: MKSPRITE_FLAGS=--format RGBA16
$(FILESYSTEM_DIR)/menu/sprites/logo_stripes.sprite: MKSPRITE_FLAGS=--format RGBA16
$(FILESYSTEM_DIR)/menu/sprites/cart_back.sprite: MKSPRITE_FLAGS=--format RGBA16
$(FILESYSTEM_DIR)/menu/sprites/cart_front.sprite: MKSPRITE_FLAGS=--format RGBA16
$(FILESYSTEM_DIR)/menu/sprites/cart_bottom.sprite: MKSPRITE_FLAGS=--format RGBA16
# The assistant's fairies: shades of white with soft edges, painted in its colour by the menu; its glow in 256 shades.
$(FILESYSTEM_DIR)/menu/sprites/fairy.sprite: MKSPRITE_FLAGS=--format IA16
$(FILESYSTEM_DIR)/menu/sprites/fairy_butterfly.sprite: MKSPRITE_FLAGS=--format IA16
$(FILESYSTEM_DIR)/menu/sprites/fairy_wisp.sprite: MKSPRITE_FLAGS=--format IA16
$(FILESYSTEM_DIR)/menu/sprites/fairy_dragonfly.sprite: MKSPRITE_FLAGS=--format IA16
$(FILESYSTEM_DIR)/menu/sprites/glow.sprite: MKSPRITE_FLAGS=--format I8
$(FILESYSTEM_DIR)/menu/sprites/sparkle.sprite: MKSPRITE_FLAGS=--format I4
# The seasonal overlays' snowflake, leaf and petal: 16 shades, tinted by the menu (make_overlay.py).
$(FILESYSTEM_DIR)/menu/sprites/overlay_snow.sprite: MKSPRITE_FLAGS=--format I4
$(FILESYSTEM_DIR)/menu/sprites/overlay_leaf.sprite: MKSPRITE_FLAGS=--format I4
$(FILESYSTEM_DIR)/menu/sprites/overlay_petal.sprite: MKSPRITE_FLAGS=--format I4
$(FILESYSTEM_DIR)/menu/sprites/overlay_rain.sprite: MKSPRITE_FLAGS=--format I4
$(FILESYSTEM_DIR)/menu/sprites/overlay_bubble.sprite: MKSPRITE_FLAGS=--format I4
$(FILESYSTEM_DIR)/menu/sprites/overlay_confetti.sprite: MKSPRITE_FLAGS=--format I4
$(FILESYSTEM_DIR)/menu/sprites/palm.sprite: MKSPRITE_FLAGS=--format I4

# The RetroAchievements experiment (boot/ra_hook.h) is in no ordinary build: make sc64 RA_TEST=1
# (going from one to the other: touch src/boot/ra_hook.h src/menu/menu_options.h first).
ifdef RA_TEST
SRCS += boot/ra_hook.c
N64_CFLAGS += -DRA_TEST
endif

OBJS = $(addprefix $(BUILD_DIR)/, $(addsuffix .o,$(basename $(SRCS))))
MINIZ_OBJS = $(filter $(BUILD_DIR)/libs/miniz/%.o,$(OBJS))
SPNG_OBJS = $(filter $(BUILD_DIR)/libs/libspng/%.o,$(OBJS))

# Built for speed (-O2) where loops crunch data: picture, PNG, zip and sound
# decoding (card covers, music played while the menu draws), the per-pixel
# work on covers and backgrounds, the 3D box sums, the SD card and the boot
# code. Everything else is mostly calls into libdragon, which keeps its own -O2.
SPEED_SRCS = libs/% flashcart/% boot/% \
	menu/audio_player.c menu/png_decoder.c menu/jpeg_decoder.c menu/shot_png.c \
	menu/art_tint.c menu/art_trim.c menu/theme.c menu/box3d.c \
	menu/card_music.c menu/theme_pack.c
SPEED_OBJS = $(addprefix $(BUILD_DIR)/, $(addsuffix .o,$(basename $(filter $(SPEED_SRCS),$(SRCS)))))
$(SPEED_OBJS): N64_CFLAGS += -O2
DEPS = $(OBJS:.o=.d)

FILESYSTEM = \
	$(addprefix $(FILESYSTEM_DIR)/menu/fonts/, $(notdir $(FONTS:%.ttf=%.font64))) \
	$(addprefix $(FILESYSTEM_DIR)/menu/sounds/, $(notdir $(SOUNDS_WAV:%.wav=%.wav64))) \
	$(addprefix $(FILESYSTEM_DIR)/menu/sounds/, $(notdir $(SOUNDS_XM:%.xm=%.xm64))) \
	$(addprefix $(FILESYSTEM_DIR)/menu/sprites/, $(notdir $(IMAGES:%.png=%.sprite)))

$(MINIZ_OBJS): N64_CFLAGS+=-Wno-unused-function -fcompare-debug-second
$(SPNG_OBJS): N64_CFLAGS+=-DSPNG_USE_MINIZ -fcompare-debug-second
$(FILESYSTEM_DIR)/menu/fonts/Firple-Bold.font64: MKFONT_FLAGS+=--compress 1 --outline 1 --size 15 --charset $(ASSETS_DIR)/fonts/charset.txt --ellipsis 2026,1
$(FILESYSTEM_DIR)/menu/sounds/%.wav64: AUDIOCONV_FLAGS=--wav-compress 1

$(@info $(shell mkdir -p ./$(FILESYSTEM_DIR) &> /dev/null))

$(FILESYSTEM_DIR)/menu/fonts/%.font64: $(ASSETS_DIR)/fonts/%.ttf
	@echo " [FONT] $@"
	@mkdir -p $(dir $@)
	@$(N64_MKFONT) $(MKFONT_FLAGS) -o $(dir $@) "$<"

$(FILESYSTEM_DIR)/menu/sounds/%.wav64: $(ASSETS_DIR)/sounds/%.wav
	@echo " [AUDIO WAV] $@"
	@mkdir -p $(dir $@)
	@$(N64_AUDIOCONV) $(AUDIOCONV_FLAGS) -o $(dir $@) "$<"

$(FILESYSTEM_DIR)/menu/sounds/%.xm64: $(ASSETS_DIR)/sounds/%.xm
	@echo " [AUDIO XM] $@"
	@mkdir -p $(dir $@)
	@$(N64_AUDIOCONV) $(AUDIOCONV_FLAGS) -o $(dir $@) "$<"

$(FILESYSTEM_DIR)/menu/sprites/%.sprite: $(ASSETS_DIR)/images/%.png
	@echo " [SPRITE] $@"
	@mkdir -p $(dir $@)
	@$(N64_MKSPRITE) $(MKSPRITE_FLAGS) -o $(dir $@) "$<"

$(BUILD_DIR)/$(PROJECT_NAME).dfs: $(FILESYSTEM)

# Box art is no longer baked into the menu file: it goes in an art pack on
# the SD card (assets/boxart/make_art_pack.py, read by baked_art.c).
# Profile pictures baked in the same way (assets/profiles/make_avatars.py).
$(BUILD_DIR)/$(PROJECT_NAME).dfs: $(wildcard $(FILESYSTEM_DIR)/avatars)
# Game details baked in the same way (make_baked_meta.py).
$(BUILD_DIR)/$(PROJECT_NAME).dfs: $(wildcard $(FILESYSTEM_DIR)/meta)

# Genre, players and play modes per game code (assets/data/make_game_data.py).
$(BUILD_DIR)/$(PROJECT_NAME).dfs: $(FILESYSTEM_DIR)/gamedata.txt
$(FILESYSTEM_DIR)/gamedata.txt: $(ASSETS_DIR)/data/gamedata.txt
	@echo "    [DATA] $@"
	@cp "$<" $@

# Cheats for each version of a game (assets/data/make_cheats.py, read by cheat_lists.c).
$(BUILD_DIR)/$(PROJECT_NAME).dfs: $(FILESYSTEM_DIR)/cheats.bin
$(FILESYSTEM_DIR)/cheats.bin: $(ASSETS_DIR)/data/cheats.bin
	@echo "    [DATA] $@"
	@cp "$<" $@

# How well retro games play, one list per system (retro_compat.h); an SD card copy replaces each.
COMPAT_LISTS = $(addprefix $(FILESYSTEM_DIR)/compat/,nes.txt snes.txt gb.txt gbc.txt)
$(BUILD_DIR)/$(PROJECT_NAME).dfs: $(COMPAT_LISTS)
$(FILESYSTEM_DIR)/compat/%.txt: $(ASSETS_DIR)/data/compat/%.txt
	@mkdir -p $(dir $@)
	@echo "    [DATA] $@"
	@cp "$<" $@

# The assistant's questions and answers (Settings > Look > Assistant > Ask a Question).
$(BUILD_DIR)/$(PROJECT_NAME).dfs: $(FILESYSTEM_DIR)/ask.txt
$(FILESYSTEM_DIR)/ask.txt: $(ASSETS_DIR)/data/ask.txt
	@echo "    [DATA] $@"
	@cp "$<" $@

# Settings' help texts, taken out of the program (settings_help.h; checked by tests/settings_help_test.c).
$(BUILD_DIR)/$(PROJECT_NAME).dfs: $(FILESYSTEM_DIR)/settings_help.bin
$(FILESYSTEM_DIR)/settings_help.bin: $(SOURCE_DIR)/menu/views/settings_menu.c $(ASSETS_DIR)/data/make_settings_help.py
	@echo "    [DATA] $@"
	@python3 $(ASSETS_DIR)/data/make_settings_help.py "$<" $@

# What the assistant says about well-known games (assistant.c).
$(BUILD_DIR)/$(PROJECT_NAME).dfs: $(FILESYSTEM_DIR)/gamelines.txt
$(FILESYSTEM_DIR)/gamelines.txt: $(ASSETS_DIR)/data/gamelines.txt
	@echo "    [DATA] $@"
	@cp "$<" $@

# What came with each version, for What's new (whats_new.c; checked by tests/whats_new_check.py).
$(BUILD_DIR)/$(PROJECT_NAME).dfs: $(FILESYSTEM_DIR)/whatsnew.txt
$(FILESYSTEM_DIR)/whatsnew.txt: $(ASSETS_DIR)/data/whatsnew.txt
	@echo "    [DATA] $@"
	@cp "$<" $@

# Which game codes belong to which series, for the Collections tab (assets/data/make_series.py).
$(BUILD_DIR)/$(PROJECT_NAME).dfs: $(FILESYSTEM_DIR)/series.txt
$(FILESYSTEM_DIR)/series.txt: $(ASSETS_DIR)/data/series.txt
	@echo "    [DATA] $@"
	@cp "$<" $@

# Small font for consoles without the Expansion Pak: the same typeface with
# Latin characters only (about 64 KB in RAM instead of 760 KB).
$(BUILD_DIR)/$(PROJECT_NAME).dfs: $(FILESYSTEM_DIR)/menu/fonts/Firple-Bold-Latin.font64
$(FILESYSTEM_DIR)/menu/fonts/Firple-Bold-Latin.font64: $(ASSETS_DIR)/fonts/Firple-Bold.ttf $(ASSETS_DIR)/fonts/charset-latin.txt
	@echo "    [FONT] $@"
	@mkdir -p $(BUILD_DIR)/font-latin
	@$(N64_MKFONT) --compress 1 --outline 1 --size 15 --charset $(ASSETS_DIR)/fonts/charset-latin.txt --ellipsis 2026,1 -o $(BUILD_DIR)/font-latin "$<"
	@mkdir -p $(dir $@)
	@cp $(BUILD_DIR)/font-latin/Firple-Bold.font64 $@

# Larger font for game titles: the same typeface at 26 px with English and
# Western European characters only (about 69 KB in RAM).
$(BUILD_DIR)/$(PROJECT_NAME).dfs: $(FILESYSTEM_DIR)/menu/fonts/Firple-Bold-Title.font64
$(FILESYSTEM_DIR)/menu/fonts/Firple-Bold-Title.font64: $(ASSETS_DIR)/fonts/Firple-Bold.ttf $(ASSETS_DIR)/fonts/charset-title.txt
	@echo "    [FONT] $@"
	@mkdir -p $(BUILD_DIR)/font-title
	@$(N64_MKFONT) --compress 1 --outline 1 --size 26 --charset $(ASSETS_DIR)/fonts/charset-title.txt --ellipsis 2026,1 -o $(BUILD_DIR)/font-title "$<"
	@mkdir -p $(dir $@)
	@cp $(BUILD_DIR)/font-title/Firple-Bold.font64 $@

# A small one (12 px, English letters only, about 10 KB in RAM) for the few
# places a second line has to fit under another, such as "Detected".
$(BUILD_DIR)/$(PROJECT_NAME).dfs: $(FILESYSTEM_DIR)/menu/fonts/Firple-Bold-Small.font64
$(FILESYSTEM_DIR)/menu/fonts/Firple-Bold-Small.font64: $(ASSETS_DIR)/fonts/Firple-Bold.ttf $(ASSETS_DIR)/fonts/charset-small.txt
	@echo "    [FONT] $@"
	@mkdir -p $(BUILD_DIR)/font-small
	@$(N64_MKFONT) --compress 1 --outline 1 --size 12 --charset $(ASSETS_DIR)/fonts/charset-small.txt -o $(BUILD_DIR)/font-small "$<"
	@mkdir -p $(dir $@)
	@cp $(BUILD_DIR)/font-small/Firple-Bold.font64 $@

# The same at 20 px, for titles too long for the 26 px one.
$(BUILD_DIR)/$(PROJECT_NAME).dfs: $(FILESYSTEM_DIR)/menu/fonts/Firple-Bold-Title20.font64
$(FILESYSTEM_DIR)/menu/fonts/Firple-Bold-Title20.font64: $(ASSETS_DIR)/fonts/Firple-Bold.ttf $(ASSETS_DIR)/fonts/charset-title.txt
	@echo "    [FONT] $@"
	@mkdir -p $(BUILD_DIR)/font-title20
	@$(N64_MKFONT) --compress 1 --outline 1 --size 20 --charset $(ASSETS_DIR)/fonts/charset-title.txt --ellipsis 2026,1 -o $(BUILD_DIR)/font-title20 "$<"
	@mkdir -p $(dir $@)
	@cp $(BUILD_DIR)/font-title20/Firple-Bold.font64 $@

# Lexend SS64 (Console > TV & Video > Menu Font): the same five files as
# Firple's, from assets/fonts/LexendSS64-Bold.ttf (make_lexend_ss64.py). The
# full one is made by the general font rule above; its title size is 25: at
# 26 its lines are taller than Firple's.
$(BUILD_DIR)/$(PROJECT_NAME).dfs: $(FILESYSTEM_DIR)/menu/fonts/LexendSS64-Bold.font64 \
	$(FILESYSTEM_DIR)/menu/fonts/LexendSS64-Bold-Latin.font64 $(FILESYSTEM_DIR)/menu/fonts/LexendSS64-Bold-Title.font64 \
	$(FILESYSTEM_DIR)/menu/fonts/LexendSS64-Bold-Title20.font64 $(FILESYSTEM_DIR)/menu/fonts/LexendSS64-Bold-Small.font64
$(FILESYSTEM_DIR)/menu/fonts/LexendSS64-Bold.font64: MKFONT_FLAGS+=--compress 1 --outline 1 --size 15 --charset $(ASSETS_DIR)/fonts/charset.txt --ellipsis 2026,1
$(FILESYSTEM_DIR)/menu/fonts/LexendSS64-Bold-Latin.font64: LEXEND_ARGS = --size 15 --charset $(ASSETS_DIR)/fonts/charset-latin.txt --ellipsis 2026,1
$(FILESYSTEM_DIR)/menu/fonts/LexendSS64-Bold-Title.font64: LEXEND_ARGS = --size 25 --charset $(ASSETS_DIR)/fonts/charset-title.txt --ellipsis 2026,1
$(FILESYSTEM_DIR)/menu/fonts/LexendSS64-Bold-Title20.font64: LEXEND_ARGS = --size 20 --charset $(ASSETS_DIR)/fonts/charset-title.txt --ellipsis 2026,1
$(FILESYSTEM_DIR)/menu/fonts/LexendSS64-Bold-Small.font64: LEXEND_ARGS = --size 12 --charset $(ASSETS_DIR)/fonts/charset-small.txt
$(FILESYSTEM_DIR)/menu/fonts/LexendSS64-Bold-%.font64: $(ASSETS_DIR)/fonts/LexendSS64-Bold.ttf $(wildcard $(ASSETS_DIR)/fonts/charset*.txt)
	@echo "    [FONT] $@"
	@mkdir -p $(BUILD_DIR)/font-lexend-$*
	@$(N64_MKFONT) --compress 1 --outline 1 $(LEXEND_ARGS) -o $(BUILD_DIR)/font-lexend-$* "$<"
	@mkdir -p $(dir $@)
	@cp $(BUILD_DIR)/font-lexend-$*/LexendSS64-Bold.font64 $@

$(BUILD_DIR)/menu/views/credits.o: .FORCE
$(BUILD_DIR)/menu/settings_backup.o: FLAGS+=-DMENU_VERSION=\"$(MENU_VERSION)\"
$(BUILD_DIR)/menu/views/credits.o: FLAGS+=-DMENU_VERSION=\"$(MENU_VERSION)\" -DBUILD_TIMESTAMP=\"$(BUILD_TIMESTAMP)\"
$(BUILD_DIR)/menu/log_file.o: .FORCE
$(BUILD_DIR)/menu/log_file.o: FLAGS+=-DMENU_VERSION=\"$(MENU_VERSION)\"

# Clips (src/menu/clip.c) swap in their own clock while recording.
$(BUILD_DIR)/$(PROJECT_NAME).elf: LDFLAGS += --wrap=get_ticks_ms
# Dim Screen (src/menu/screen_dim.c) darkens every frame last, as it goes to the TV.
$(BUILD_DIR)/$(PROJECT_NAME).elf: LDFLAGS += --wrap=rdpq_detach_show
# The log kept in memory for Save Log and crashes (src/menu/log_file.c): every debugf line, and a failed check.
$(BUILD_DIR)/$(PROJECT_NAME).elf: LDFLAGS += --wrap=write --wrap=__inspector_assertion

$(BUILD_DIR)/$(PROJECT_NAME).elf: $(OBJS)

disassembly: $(BUILD_DIR)/$(PROJECT_NAME).elf
	@$(N64_OBJDUMP) -S $< > $(BUILD_DIR)/$(PROJECT_NAME).lst
.PHONY: disassembly

$(PROJECT_NAME).z64: N64_ROM_TITLE=$(PROJECT_NAME)
$(PROJECT_NAME).z64: N64_ROM_METADATA=metadata/metadata.ini
$(PROJECT_NAME).z64: $(BUILD_DIR)/$(PROJECT_NAME).dfs

$(@info $(shell mkdir -p ./$(OUTPUT_DIR) &> /dev/null))

$(OUTPUT_DIR)/$(PROJECT_NAME).n64: $(PROJECT_NAME).z64
	@mv $< $@

64drive: $(OUTPUT_DIR)/$(PROJECT_NAME).n64
	@cp $< $(OUTPUT_DIR)/menu.bin
.PHONY: 64drive

ed64: $(OUTPUT_DIR)/$(PROJECT_NAME).n64
	@cp $< $(OUTPUT_DIR)/OS64.v64
.PHONY: ed64

ed64-clone: $(OUTPUT_DIR)/$(PROJECT_NAME).n64
	@cp $< $(OUTPUT_DIR)/OS64P.v64
.PHONY: ed64-clone

sc64: $(OUTPUT_DIR)/$(PROJECT_NAME).n64
	@cp $< $(OUTPUT_DIR)/sc64menu.n64
.PHONY: sc64

# Both release editions in output/release-v$(VERSION)/ (scripts/make_release.py).
release:
	@python3 scripts/make_release.py "$(VERSION)"
.PHONY: release

all: $(OUTPUT_DIR)/$(PROJECT_NAME).n64 64drive ed64 ed64-clone sc64
.PHONY: all

clean:
	@rm -f ./$(FILESYSTEM)
	@if [ -d "./$(FILESYSTEM_DIR)/menu" ]; then find "./$(FILESYSTEM_DIR)/menu" -type d -empty -delete; fi
	@rm -rf ./$(BUILD_DIR) ./$(OUTPUT_DIR)
.PHONY: clean

format:
	@find ./$(SOURCE_DIR) \
		-path \./$(SOURCE_DIR)/libs -prune \
		-o -iname *.c -print \
		-o -iname *.h -print \
		| xargs clang-format -i

run: $(OUTPUT_DIR)/$(PROJECT_NAME).n64
ifeq ($(OS),Windows_NT)
	./localdeploy.bat
else
	./remotedeploy.sh
endif
.PHONY: run

run-debug: $(OUTPUT_DIR)/$(PROJECT_NAME).n64
ifeq ($(OS),Windows_NT)
	./localdeploy.bat /d
else
	./remotedeploy.sh -d
endif
.PHONY: run-debug

run-debug-reboot: $(OUTPUT_DIR)/$(PROJECT_NAME).n64
ifeq ($(OS),Windows_NT)
	./localdeploy.bat /dr
else
	./remotedeploy.sh -dr
endif
.PHONY: run-debug-reboot

run-debug-upload: $(OUTPUT_DIR)/$(PROJECT_NAME).n64
ifeq ($(OS),Windows_NT)
	./localdeploy.bat /dur
else
	./remotedeploy.sh -dur
endif
.PHONY: run-debug-upload

# test:
#   TODO: run tests

.FORCE:

-include $(DEPS)
