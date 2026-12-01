// frank-duke: startup-window hooks for builds without a launcher window
// (the FRANK board and its host reference build), as frank-blood's
#include "compat.h"
#include "baselayer.h"

struct startwin_settings;

int startwin_open(void) { return 0; }
int startwin_close(void) { return 0; }
int startwin_puts(const char *s) { (void)s; return 0; }
int startwin_settitle(const char *s) { (void)s; return 0; }
int startwin_idle(void *v) { (void)v; return 0; }
int startwin_run(struct startwin_settings *s) { (void)s; return STARTWIN_RUN; }
