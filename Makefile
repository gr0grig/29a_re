# Linux and browser version of the magazine shells.       (Windows: build.cmd)
#
#   make linux              build/linux/<issue>/<program>          needs gcc or clang, SDL2 and FreeType
#                                                                  (libsdl2-dev, libfreetype-dev)
#   make web                build/web/index.html                   needs Emscripten (emcc in the PATH)
#   make linux ISSUE=29a-2  one issue only
#   make serve              shows build/web at http://localhost:8029/ (not needed: index.html opens from the disk too)
#
# MAGAZINE is the folder that holds 29a-1, 29a-2 ...; the web version takes copies of their files.
# FONTS is the font folder of a Windows: the readers use its Tahoma, Lucida Console, MS Sans Serif and System.

MAGAZINE ?= ..
FONTS    ?= /mnt/c/Windows/Fonts
T        ?= linux
ISSUE    ?= 29a-1 29a-2 29a-3 29a-4 29a-5 29a-6 29a-7 29a-7fe 29a-8
PYTHON   ?= python3

ifeq ($(T),web)
CC       := emcc
EXT      := .js
SDL_C    := -sUSE_SDL=2
FT_C     := -sUSE_FREETYPE=1
FT_L     := -sUSE_FREETYPE=1
LDFLAGS  := -sUSE_SDL=2 -sASYNCIFY -sASYNCIFY_STACK_SIZE=65536 -sSTACK_SIZE=1MB -sALLOW_MEMORY_GROWTH \
            -sINITIAL_MEMORY=64MB -sEXIT_RUNTIME=1 -sFORCE_FILESYSTEM -sENVIRONMENT=web \
            -sEXPORTED_RUNTIME_METHODS=FS,addRunDependency,removeRunDependency -sINCOMING_MODULE_JS_API=canvas,thisProgram,arguments,print,printErr,onExit,onAbort,wasmBinary,preRun
OPT      ?= -O2
else
EXT      :=
SDL_C    ?= $(shell pkg-config --cflags sdl2 2>/dev/null || sdl2-config --cflags)
SDL_L    ?= $(shell pkg-config --libs sdl2 2>/dev/null || sdl2-config --libs)
FT_C     ?= $(shell pkg-config --cflags freetype2)
FT_L     ?= $(shell pkg-config --libs freetype2)
LDFLAGS  := $(SDL_L) -lm
OPT      ?= -O2 -g
endif

CFLAGS   := $(OPT) -std=gnu11 -fno-strict-aliasing -fwrapv -fsigned-char -Wall -Wno-unknown-pragmas -Wno-pointer-sign \
            -Wno-parentheses -Wno-unused -Wno-missing-braces -Wno-multichar $(EXTRA) \
            -include posix/posix_prefix.h -Iposix/include -Icommon $(SDL_C)
O        := build/obj-$(T)
OUT      := build/$(T)

.PHONY: all linux web pages serve programs
all: linux
linux:
	+@$(MAKE) --no-print-directory T=linux programs
web:
	+@$(MAKE) --no-print-directory T=web programs pages

obj       = $(O)/$(1)/$(2)/$(subst /,_,$(basename $(3))).o
MARKER_29a-1   := 29ADATA3.DAT
MARKER_29a-2   := 29ADATA3.DAT
MARKER_29a-3   := 29A\#3.IDX
MARKER_29a-4   := 29A-4.IDX
MARKER_29a-5   := 29A-5.IDX
MARKER_29a-6   := 29A-6.IDX
MARKER_29a-7   := 29A-7.IDX
MARKER_29a-7fe := 29A-7.IDX
MARKER_29a-8   := 29A-8.IDX
HEADERS := $(wildcard posix/*.h posix/include/*.h common/*.h win32/*.h)

# $(call compile,issue,program,source,flags)
define compile
$(call obj,$(1),$(2),$(3)): $(3) $(HEADERS)
	@mkdir -p $$(@D)
	@echo "  $(1)/$(2): $(3)"
	@$(CC) $(CFLAGS) $(4) '-DPORT_ISSUE="$(1)"' '-DPORT_MARKER="$(MARKER_$(1))"' -c -o $$@ $(3)

endef

# $(call program,issue,name,sources,flags,libraries)
define program
PROGRAMS += $(OUT)/$(1)/$(2)$(EXT)
$(foreach s,$(3),$(call compile,$(1),$(2),$(s),$(4)))
$(OUT)/$(1)/$(2)$(EXT): $(foreach s,$(3),$(call obj,$(1),$(2),$(s))) Makefile
	@mkdir -p $$(@D)
	@echo "  $$@"
	@$(CC) $(OPT) $(EXTRA) -o $$@ $$(filter-out Makefile,$$^) $(LDFLAGS) $(5)

endef
add = $(if $(filter $(1),$(ISSUE)),$(eval $(call program,$(1),$(2),$(strip $(3)),$(4),$(5))))

# $(call resources,script): its C file
resources = $(O)/$(subst /,_,$(basename $(1)))_rc.c
define resource_rule
$(call resources,$(1)): $(1) $(dir $(1))resource.h posix/rc2c.py $(wildcard $(dir $(1))res/* $(dir $(1))data/*)
	@mkdir -p $$(@D)
	@$(PYTHON) posix/rc2c.py $(1) $$@

endef
$(foreach r,29a-5/reader.rc 29a-6/reader.rc 29a-7fe/reader.rc 29a-8/reader.rc 29a-7/intro/intro.rc,\
$(eval $(call resource_rule,$(r))))

BASE    := posix/plat.c posix/files.c
DOS     := posix/dos_sdl.c common/dos_pc.c $(BASE)
MUSIC   := common/xm_player.c
LOADER  := posix/winmain.c $(BASE)
WINDOWS := posix/winmain.c posix/kernel.c posix/user.c posix/controls.c posix/gdi.c posix/fonts.c $(BASE)
READER  := posix/xaudio_sdl.c common/xaplayer.c $(WINDOWS)
WIN_C   := $(FT_C) -Iposix

# ---- issue 1 ----
$(call add,29a-1,29A1,29a-1/loader.c $(LOADER))
$(call add,29a-1,intro,29a-1/intro.c common/midas_port.c $(MUSIC) $(DOS),-DPORT_DOS)
$(call add,29a-1,viewer,29a-1/viewer.c 29a-1/data/jackpot.c common/tp_rtl.c $(DOS),-DPORT_DOS)
$(call add,29a-1,saver,29a-1/data/plasma.c $(DOS),-DPORT_DOS)
# ---- issue 2 ----
$(call add,29a-2,29A2,29a-2/loader.c $(LOADER))
$(call add,29a-2,intro,$(filter-out %/jpegmem.c,$(sort $(wildcard 29a-2/intro/*.c))) posix/jpeg_posix.c \
    common/midas_port.c $(MUSIC) $(DOS),-DPORT_DOS)
$(call add,29a-2,viewer,29a-2/viewer.c common/tp_rtl.c $(DOS),-DPORT_DOS)
$(call add,29a-2,saver,29a-2/data/cosmos.c $(DOS),-DPORT_DOS)
$(call add,29a-2,gate_game,29a-2/data/gate_game.c $(DOS),-DPORT_DOS)
$(foreach p,dementia ssr elvira sucksexee anti_eta redcode,\
$(call add,29a-2,payload_$(p),29a-2/payloads/$(p).c $(DOS),-DPORT_DOS))
# ---- issue 3 ----
$(call add,29a-3,29A3,29a-3/loader.c $(LOADER))
$(call add,29a-3,intro,29a-3/intro.c $(DOS),-DPORT_DOS)
$(call add,29a-3,viewer,$(addprefix 29a-3/,viewer.c cipher.c fileview.c menu.c mouse.c rtl.c ui.c video.c) $(DOS),-DPORT_DOS)
# ---- issue 4 ----
$(call add,29a-4,intro1,29a-4/intro1.c $(DOS),-DPORT_DOS)
$(call add,29a-4,intro2,29a-4/intro2.c $(DOS),-DPORT_DOS)
$(call add,29a-4,29A-4,29a-4/reader.c posix/console_sdl.c posix/xaudio_sdl.c posix/kernel.c $(LOADER),-DXAUDIO_SDK_32=)
# ---- issue 5 ----
$(call add,29a-5,29A-5,29a-5/reader.c common/blowfish.c $(call resources,29a-5/reader.rc) $(READER),\
    -DXAUDIO_SDK_32= $(WIN_C),$(FT_L))
$(call add,29a-5,29AIntro,$(sort $(wildcard 29a-5/intro/*.c)) posix/tinyptc_sdl.c common/minifmod_port.c $(MUSIC) $(BASE))
# ---- issue 6 ----
$(call add,29a-6,29A-6,29a-6/reader.c common/blowfish.c posix/secret_dll.c $(call resources,29a-6/reader.rc) $(READER),\
    $(WIN_C),$(FT_L))
# ---- issue 7 ----
$(call add,29a-7,intro,$(sort $(wildcard 29a-7/intro/*.c)) posix/d3d9_soft.c $(call resources,29a-7/intro/intro.rc) \
    common/minifmod_port.c $(MUSIC) $(WINDOWS),$(WIN_C),$(FT_L))
$(call add,29a-7fe,29A-7,29a-7fe/reader.c common/blowfish.c posix/secret_dll.c $(call resources,29a-7fe/reader.rc) \
    $(READER),$(WIN_C),$(FT_L))
# ---- issue 8 ----
$(call add,29a-8,29a-8,29a-8/reader.c $(call resources,29a-8/reader.rc) $(READER),$(WIN_C),$(FT_L))

# The fonts belong to Microsoft: they are copied for this computer's build and are not part of the sources.
FONT_FILES := $(addprefix $(OUT)/fonts/,tahoma.ttf tahomabd.ttf lucon.ttf sserife.fon vgasys.fon)
$(OUT)/fonts/%: $(FONTS)/%
	@mkdir -p $(@D)
	@cp $< $@
$(FONTS)/%:
	@echo "The font $@ is missing; make FONTS=<font folder of Windows>" && false

programs: $(PROGRAMS) $(FONT_FILES)

# ---- browser ----
WEB_PAGES := $(OUT)/index.html $(OUT)/run.html $(OUT)/fonts.js $(foreach i,$(ISSUE),$(OUT)/$(i)/data.js) \
             $(PROGRAMS:.js=.wasm.js)
pages: $(WEB_PAGES)
$(OUT)/%.html: posix/web/%.html
	@mkdir -p $(@D)
	@cp $< $@
$(OUT)/fonts.js: $(FONT_FILES) posix/web/pack.py
	@$(PYTHON) posix/web/pack.py $@ /fonts $(FONT_FILES)
$(OUT)/%/data.js: posix/web/pack.py
	@echo "  $@"
	@$(PYTHON) posix/web/pack.py $@ /$* $(MAGAZINE)/$*
$(OUT)/%.wasm.js: $(OUT)/%.js posix/web/pack.py
	@$(PYTHON) posix/web/pack.py $@ - $(OUT)/$*.wasm
serve:
	@echo "http://localhost:8029/"
	@$(PYTHON) -m http.server 8029 --bind 127.0.0.1 --directory build/web
