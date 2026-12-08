/* port_config.h -- Rainbow Six: Shadow Vanguard (Xperia Play, 1.1.6) for Switch.
 *
 * MACROS ONLY: the runtime's exc32.S includes this header through
 * rt_settings.h, so nothing here may be C code.
 *
 * The build this port runs is the Sony Ericsson Xperia Play release:
 *
 *   com.gameloft.android.ANMP.GloftR6HP   1.1.6
 *   lib/armeabi-v7a/librainbowsix.so      6466208 bytes (SONAME libgame.so)
 *   lib/armeabi-v7a/libStormGLOFT.so      the ATC texture overlay
 *
 * The engine is Gameloft's "glitch" 3D engine (the same family as N.O.V.A. and
 * Modern Combat), OpenGL ES 2 with ATC textures; its data lives in
 * <shared storage>/gameloft/games/GloftR6HP/{data, sounds}.
 * MIT.
 */
#ifndef PORT_CONFIG_H
#define PORT_CONFIG_H

#define PORT_TITLE "Rainbow Six Shadow Vanguard"
#define PORT_NAME  "rainbowsix_shadow_vanguard_nx"

/* The package the APK declares. The runtime's Android path translation
 * (/data/data/<pkg>/files, /data/app/<pkg>-1/base.apk) is built around it. */
#define PORT_PACKAGE "com.gameloft.android.ANMP.GloftR6HP"

/* The engine library, as the APK's lib/armeabi-v7a entry is named. Both known
 * distributions of this build carry the same engine: the Xperia Play release
 * and the "HD Free" one differ by 24 bytes of licence data in 6 places, with
 * an identical string table (106876 entries) and the same package and version
 * code, so either APK is a valid base. */
#define R6_LIB        "librainbowsix.so"
#define R6_LIB_SIZE   6466208UL
#define R6_VERSION    "1.1.6"

/* The Java namespace the engine exports its natives under. */
#define R6_PFX "Java_com_gameloft_android_ANMP_GloftR6HP_"

/* <shared storage>/gameloft/... -> <game folder>/gameloft/...  The engine
 * chdir()s into gameloft/games/GloftR6HP and opens "data/..." relative to it
 * (CFileSystem::open), so the folder has to keep its Android name. */
#define RT_PATH_SD_SUBDIRS "gameloft"

/* Folders the engine expects Android to have made for it. */
#define RT_PATH_EXTRA_DIRS "gameloft", "gameloft/games", "gameloft/games/GloftR6HP"

/* Any APK that carries the engine library is the game's, whatever it is
 * called; the manifest package is checked by the runtime. */
#define PORT_APK_ROLES                                                                 \
  {.what = "the game",                                                                 \
   .name = "Rainbow Six [1.1.6].apk",                                                  \
   .need = (const char *const[]){"lib/armeabi-v7a/" R6_LIB, NULL},                     \
   .package = "com.gameloft.android.ANMP.GloftR6HP",                                   \
   .flags = RT_APK_PACKAGE_PREFIX | RT_APK_PACKAGE_BONUS}

/* Audio is answered through the engine's own Java calls (GLMediaPlayer), not
 * through OpenSL ES. */
#define RT_OPENSLES 0

/* The engine's image is 6.2 MiB plus its .bss; 32 MiB is the runtime default
 * and leaves room for the loader's own structures. */
#define PORT_SO_REGION_BYTES (32u * 1024 * 1024)

#endif /* PORT_CONFIG_H */
