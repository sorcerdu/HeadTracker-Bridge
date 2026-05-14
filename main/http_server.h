#ifndef HTTP_SERVER_H
#define HTTP_SERVER_H

/**
 * Start the HTTP server and register all URI handlers.
 * Must be called after Wi-Fi AP is initialized.
 */
void http_server_start(void);

#endif /* HTTP_SERVER_H */
