#---------------------------------------------------------------------------------
# Rainbow Six: Shadow Vanguard (Xperia Play 1.1.6) -- Nintendo Switch wrapper
# (32-bit/AArch32, android32/dcr32).
#
# Ships NO game code and NO game assets: the player's own APK supplies
# librainbowsix.so and their own extracted data supplies
# gameloft/games/GloftR6HP/. Build with ./build.sh (MSYS2 + devkitARM).
#---------------------------------------------------------------------------------
TARGET               := rainbowsix_shadow_vanguard_nx
PORT_NPDM_PROGRAM_ID := 0x0100000000006E36
PORT_NPDM_VERSION    := 1.0.1
# The engine's own stack use on the phone was a few MB; the render thread
# carries path and loader buffers, so give the main thread room.
PORT_NPDM_MAIN_STACK := 0xA00000

# The engine loads its data (and reads its zips) with many small reads.
PORT_CFLAGS += -DRT_STDIO_READ_BUF=65536

# Mesa's GLES 1.1 front end: the engine's 2D/menu path still uses the
# fixed-function entry points even though its 3D path is ES 2 shaders.
#
# deko3d (PORT_GL = dkgl) serves OpenGL ES 3.x only: of the 145 gl* names this
# engine imports it has 95, 12 more are plain OES aliases, and 38 are GLES 1
# fixed-function calls (glMatrixMode, glVertexPointer, glTexEnvi, the light and
# fog calls ...) it does not implement -- tools/check_dkgl.py lists them. So a
# dkgl build leaves Mesa's GLES 1 out of the link and stops on exactly those
# names, which is the honest outcome until a GLES 1 -> ES 2 layer exists.
ifeq ($(PORT_GL),dkgl)
PORT_LIBS =
else
PORT_LIBS = -Wl,--whole-archive $(PORTLIBS)/lib/libGLESv1_CM.a -Wl,--no-whole-archive
endif
# Mesa 20 ships GLES1 and GLES2 as separate archives that both define the
# common dispatch entry points; the first definition (GLES1) is the one the
# fixed-function path needs, the second supplies the ES2-only names.
PORT_LDFLAGS += -Wl,--allow-multiple-definition

include runtime/runtime.mk

# The ExeFS `main` is a 32-bit NSO. devkitPro's elf2nso takes AArch64 only, so
# the port converts its own ELF32: three LZ4 segments, the format elf2nso.c
# writes.
$(BUILD)/$(TARGET).nso: $(TARGET).elf | $(BUILD)
	@echo $(TARGET).nso
	@python3 tools/elf2nso32.py $< $@
