/* files.h: LeptOS's files for the guest (9P2000.L over virtio; Linux mounts
   them at GUEST_FILES). Whatever is done there is done by this program, with
   the rights of the user who runs it. */
#ifndef FILES_H
#define FILES_H

#include "proto.h"

struct device *files_device(const char *disk);  /* the guest's own disk: not to be touched there */
void files_end(void);           /* when the guest has ended */

#endif
