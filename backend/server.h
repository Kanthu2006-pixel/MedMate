#ifndef MEDMATE_SERVER_H
#define MEDMATE_SERVER_H

#include "api.h"

#include <stdbool.h>

#define MEDMATE_DEFAULT_HOST "127.0.0.1"
#define MEDMATE_DEFAULT_PORT 8080
#define MEDMATE_DEFAULT_DB_PATH "../database/medmate.db"

/* Starts the blocking Winsock2 HTTP/1.1 REST API server.
 * Returns 0 on clean shutdown, non-zero on initialization/bind error.
 */
int runHttpServer(MedMateApp *app, const char *host, int port);

/* Signals a running server loop to stop cleanly. */
void requestServerStop(void);

#endif /* MEDMATE_SERVER_H */
