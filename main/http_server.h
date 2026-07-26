#ifndef HTTP_SERVER_H
#define HTTP_SERVER_H

#include <stdbool.h>
#include <stdint.h>

/**
 * Start the HTTP server and register all URI handlers.
 * Must be called after Wi-Fi AP is initialized.
 */
void http_server_start(void);
bool http_server_has_activity(void);
uint32_t http_server_last_activity_ms(void);

#endif /* HTTP_SERVER_H */
