#pragma once

/* Protocol of the log service (registered as "log"). */

enum log_message_type {
    LOG_WRITE = 1,      /* client -> log: data holds a 0-terminated text line */
    LOG_ACK   = 2,      /* log -> client: the line was written */
};
