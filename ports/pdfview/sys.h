/* sys.h - what pdfview asks of LeptOS besides the window. */
#ifndef SYS_H
#define SYS_H
#include <stddef.h>

void sys_poke(void);                            /* a message to ourselves: mgf_process returns */
/* Put text on the clipboard: how many bytes of it (0: none). Whole letters only. */
size_t sys_copy(const char *text, size_t n);
#endif
