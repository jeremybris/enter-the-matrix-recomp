/* Starting from a launcher: --game, --data, --prepare (launcher_support.c). */
#ifndef ETM_LAUNCHER_SUPPORT_H
#define ETM_LAUNCHER_SUPPORT_H

#include <stddef.h>

/* Reads the command line and RECOMPLAUNCHER_DATA.
 *
 * Returns -1 to go on and start the game: game_dir and save_dir (UTF-8) are
 * filled in when the launcher's options named them, and left empty when the
 * program was started the old way. Any other value is the exit code: --prepare
 * has run, or the copy could not be found. */
int etm_launcher_setup(char *game_dir, size_t game_cap, char *save_dir, size_t save_cap);

/* The same on Linux (launcher_support_posix.c), where the command line is
 * main()'s. */
int etm_launcher_setup_args(int argc, char **argv, char *game_dir, size_t game_cap,
                            char *save_dir, size_t save_cap);

#endif
