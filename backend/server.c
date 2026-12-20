#include "server.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
typedef SOCKET mm_socket_t;
#define MM_INVALID_SOCKET INVALID_SOCKET
#define MM_SOCKET_ERROR SOCKET_ERROR
#define mm_close_socket closesocket
#define mm_last_sock_err() WSAGetLastError()
#else
#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
typedef int mm_socket_t;
#define MM_INVALID_SOCKET (-1)
#define MM_SOCKET_ERROR (-1)
#define mm_close_socket close
#define mm_last_sock_err() errno
#endif

#define MAX_REQUEST_SIZE (256 * 1024)
#define RECV_CHUNK_SIZE 4096

static volatile bool g_stop_requested = false;
static mm_socket_t g_listen_socket = MM_INVALID_SOCKET;

void requestServerStop(void) {
    g_stop_requested = true;
    if (g_listen_socket != MM_INVALID_SOCKET) {
        mm_close_socket(g_listen_socket);
        g_listen_socket = MM_INVALID_SOCKET;
    }
}

#ifdef _WIN32
static BOOL WINAPI consoleCtrlHandler(DWORD ctrl_type) {
    if (ctrl_type == CTRL_C_EVENT || ctrl_type == CTRL_BREAK_EVENT || ctrl_type == CTRL_CLOSE_EVENT) {
        requestServerStop();
        return TRUE;
    }
    return FALSE;
}
#else
static void posixSignalHandler(int sig) {
    (void)sig;
    requestServerStop();
}
#endif

static const char *httpStatusText(int code) {
    switch (code) {
        case 200: return "OK";
        case 201: return "Created";
        case 204: return "No Content";
        case 400: return "Bad Request";
        case 401: return "Unauthorized";
        case 404: return "Not Found";
        case 405: return "Method Not Allowed";
        case 409: return "Conflict";
        case 413: return "Payload Too Large";
        case 500: return "Internal Server Error";
        default:  return "OK";
    }
}

static bool sendAll(mm_socket_t sock, const char *data, size_t len) {
    size_t total_sent = 0;
    while (total_sent < len) {
        size_t remaining = len - total_sent;
        int chunk = (remaining > 65536) ? 65536 : (int)remaining;
#ifdef _WIN32
        int sent = send(sock, data + total_sent, chunk, 0);
#else
        ssize_t sent = send(sock, data + total_sent, (size_t)chunk, 0);
#endif
        if (sent <= 0) {
            return false;
        }
        total_sent += (size_t)sent;
    }
    return true;
}

static void sendHttpResponse(mm_socket_t client,
                             int status_code,
                             const char *content_type,
                             const char *set_cookie,
                             const char *body,
                             size_t body_len) {
    char header[1536];
    char cookie_line[320] = {0};
    if (set_cookie != NULL && set_cookie[0] != '\0') {
        snprintf(cookie_line, sizeof(cookie_line), "Set-Cookie: %s\r\n", set_cookie);
    }
    int header_len = snprintf(
        header, sizeof(header),
        "HTTP/1.1 %d %s\r\n"
        "Content-Type: %s; charset=utf-8\r\n"
        "Content-Length: %lu\r\n"
        "Access-Control-Allow-Origin: *\r\n"
        "Access-Control-Allow-Methods: GET, POST, PUT, DELETE, OPTIONS\r\n"
        "Access-Control-Allow-Headers: Content-Type, Authorization\r\n"
        "%s"
        "Connection: close\r\n"
        "\r\n",
        status_code,
        httpStatusText(status_code),
        content_type ? content_type : "application/json",
        (unsigned long)body_len,
        cookie_line
    );
    if (header_len > 0) {
        sendAll(client, header, (size_t)header_len);
    }
    if (body != NULL && body_len > 0) {
        sendAll(client, body, body_len);
    }
}

static const char *findHeaderValueIgnoreCase(const char *headers,
                                             size_t headers_len,
                                             const char *name) {
    size_t name_len = strlen(name);
    const char *end = headers + headers_len;
    const char *line = headers;

    while (line < end) {
        const char *crlf = strstr(line, "\r\n");
        const char *line_end = (crlf != NULL && crlf < end) ? crlf : end;
        size_t line_len = (size_t)(line_end - line);

        if (line_len > name_len && line[name_len] == ':') {
            bool match = true;
            for (size_t i = 0; i < name_len; i++) {
                if (tolower((unsigned char)line[i]) != tolower((unsigned char)name[i])) {
                    match = false;
                    break;
                }
            }
            if (match) {
                const char *val = line + name_len + 1;
                while (val < line_end && (*val == ' ' || *val == '\t')) {
                    val++;
                }
                return val;
            }
        }
        if (crlf == NULL || crlf >= end) {
            break;
        }
        line = crlf + 2;
    }
    return NULL;
}

static bool parseContentLength(const char *headers, size_t headers_len, size_t *out_len) {
    *out_len = 0;
    const char *val = findHeaderValueIgnoreCase(headers, headers_len, "Content-Length");
    if (val == NULL) {
        return true;
    }
    size_t result = 0;
    bool has_digit = false;
    while (isdigit((unsigned char)*val)) {
        has_digit = true;
        result = result * 10 + (size_t)(*val - '0');
        if (result > MAX_REQUEST_SIZE) {
            return false;
        }
        val++;
    }
    if (!has_digit) {
        return false;
    }
    *out_len = result;
    return true;
}

static void extractAuthToken(const char *headers,
                             size_t headers_len,
                             char *out_token,
                             size_t out_size) {
    out_token[0] = '\0';
    const char *end = headers + headers_len;

    /* 1. Prefer Authorization: Bearer <token> */
    const char *auth = findHeaderValueIgnoreCase(headers, headers_len, "Authorization");
    if (auth != NULL) {
        const char *crlf = strstr(auth, "\r\n");
        const char *line_end = (crlf != NULL && crlf < end) ? crlf : end;
        if ((size_t)(line_end - auth) > 7 &&
            tolower((unsigned char)auth[0]) == 'b' &&
            tolower((unsigned char)auth[1]) == 'e' &&
            tolower((unsigned char)auth[2]) == 'a' &&
            tolower((unsigned char)auth[3]) == 'r' &&
            tolower((unsigned char)auth[4]) == 'e' &&
            tolower((unsigned char)auth[5]) == 'r' &&
            auth[6] == ' ') {
            const char *tok = auth + 7;
            while (tok < line_end && (*tok == ' ' || *tok == '\t')) tok++;
            size_t len = (size_t)(line_end - tok);
            while (len > 0 && (tok[len - 1] == ' ' || tok[len - 1] == '\t')) len--;
            if (len > 0 && len < out_size) {
                memcpy(out_token, tok, len);
                out_token[len] = '\0';
                return;
            }
        }
    }

    /* 2. Fallback to Cookie: medmate_session=<token> */
    const char *cookie = findHeaderValueIgnoreCase(headers, headers_len, "Cookie");
    if (cookie != NULL) {
        const char *crlf = strstr(cookie, "\r\n");
        const char *line_end = (crlf != NULL && crlf < end) ? crlf : end;
        const char *key = "medmate_session=";
        size_t key_len = strlen(key);
        const char *p = cookie;
        while (p < line_end) {
            while (p < line_end && (*p == ' ' || *p == ';')) p++;
            if ((size_t)(line_end - p) >= key_len && strncmp(p, key, key_len) == 0) {
                const char *val = p + key_len;
                const char *semi = memchr(val, ';', (size_t)(line_end - val));
                const char *val_end = semi ? semi : line_end;
                size_t len = (size_t)(val_end - val);
                if (len > 0 && len < out_size) {
                    memcpy(out_token, val, len);
                    out_token[len] = '\0';
                }
                return;
            }
            const char *next = memchr(p, ';', (size_t)(line_end - p));
            if (!next) break;
            p = next + 1;
        }
    }
}

static void handleClientConnection(MedMateApp *app, mm_socket_t client) {
#ifdef _WIN32
    DWORD timeout_ms = 5000;
    setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, (const char *)&timeout_ms, sizeof(timeout_ms));
    setsockopt(client, SOL_SOCKET, SO_SNDTIMEO, (const char *)&timeout_ms, sizeof(timeout_ms));
#else
    struct timeval tv;
    tv.tv_sec = 5;
    tv.tv_usec = 0;
    setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    setsockopt(client, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
#endif

    char *buffer = (char *)malloc(MAX_REQUEST_SIZE + 1);
    if (buffer == NULL) {
        const char *msg = "{\"error\":\"Out of memory\",\"code\":500}";
        sendHttpResponse(client, 500, "application/json", NULL, msg, strlen(msg));
        return;
    }

    size_t received = 0;
    const char *header_end = NULL;
    size_t content_length = 0;
    bool headers_parsed = false;

    while (received < MAX_REQUEST_SIZE) {
        int n = recv(client, buffer + received,
                     (int)((MAX_REQUEST_SIZE - received) < RECV_CHUNK_SIZE
                               ? (MAX_REQUEST_SIZE - received)
                               : RECV_CHUNK_SIZE),
                     0);
        if (n <= 0) {
            break;
        }
        received += (size_t)n;
        buffer[received] = '\0';

        if (!headers_parsed) {
            header_end = strstr(buffer, "\r\n\r\n");
            if (header_end != NULL) {
                headers_parsed = true;
                size_t hdr_len = (size_t)(header_end - buffer);
                if (!parseContentLength(buffer, hdr_len, &content_length)) {
                    const char *msg = "{\"error\":\"Invalid or oversized Content-Length\",\"code\":413}";
                    sendHttpResponse(client, 413, "application/json", NULL, msg, strlen(msg));
                    free(buffer);
                    return;
                }
                size_t body_offset = hdr_len + 4;
                if (body_offset + content_length > MAX_REQUEST_SIZE) {
                    const char *msg = "{\"error\":\"Request payload too large\",\"code\":413}";
                    sendHttpResponse(client, 413, "application/json", NULL, msg, strlen(msg));
                    free(buffer);
                    return;
                }
            }
        }

        if (headers_parsed) {
            size_t body_offset = (size_t)(header_end - buffer) + 4;
            if (received >= body_offset + content_length) {
                break;
            }
        }
    }

    if (!headers_parsed || received == 0) {
        const char *msg = "{\"error\":\"Malformed HTTP request\",\"code\":400}";
        sendHttpResponse(client, 400, "application/json", NULL, msg, strlen(msg));
        free(buffer);
        return;
    }

    size_t hdr_len = (size_t)(header_end - buffer);
    size_t body_offset = hdr_len + 4;
    if (received < body_offset + content_length) {
        const char *msg = "{\"error\":\"Incomplete HTTP request body\",\"code\":400}";
        sendHttpResponse(client, 400, "application/json", NULL, msg, strlen(msg));
        free(buffer);
        return;
    }
    buffer[body_offset + content_length] = '\0';

    /* Extract auth token BEFORE modifying request line with null terminator. */
    char auth_token[128] = {0};
    extractAuthToken(buffer, hdr_len, auth_token, sizeof(auth_token));

    /* Parse request line: METHOD TARGET HTTP/1.x */
    char *line_end = strstr(buffer, "\r\n");
    if (line_end == NULL) {
        const char *msg = "{\"error\":\"Malformed HTTP request line\",\"code\":400}";
        sendHttpResponse(client, 400, "application/json", NULL, msg, strlen(msg));
        free(buffer);
        return;
    }
    *line_end = '\0';

    char method[16] = {0};
    char target[1024] = {0};
    char version[16] = {0};
    if (sscanf(buffer, "%15s %1023s %15s", method, target, version) < 2) {
        const char *msg = "{\"error\":\"Malformed HTTP request line\",\"code\":400}";
        sendHttpResponse(client, 400, "application/json", NULL, msg, strlen(msg));
        free(buffer);
        return;
    }

    /* Handle CORS preflight OPTIONS immediately. */
    if (strcmp(method, "OPTIONS") == 0) {
        sendHttpResponse(client, 204, "text/plain", NULL, "", 0);
        free(buffer);
        return;
    }

    char *query = strchr(target, '?');
    if (query != NULL) {
        *query = '\0';
        query++;
    } else {
        query = "";
    }

    HttpRequest req;
    req.method = method;
    req.path = target;
    req.query = query;
    req.body = (content_length > 0) ? (buffer + body_offset) : "";
    req.auth_token = auth_token;

    HttpResponse resp;
    apiDispatch(app, &req, &resp);

    printf("[MedMate API] %s %s -> %d\n", method, target, resp.status_code);
    fflush(stdout);

    sendHttpResponse(client, resp.status_code, resp.content_type,
                     resp.set_cookie, resp.body, resp.body_len);
    httpResponseFree(&resp);
    memset(auth_token, 0, sizeof(auth_token));
    free(buffer);
}

int runHttpServer(MedMateApp *app, const char *host, int port) {
    if (app == NULL || port <= 0 || port > 65535) {
        fprintf(stderr, "Invalid server configuration.\n");
        return 1;
    }

    const char *bind_host = (host != NULL && host[0] != '\0') ? host : MEDMATE_DEFAULT_HOST;

#ifdef _WIN32
    WSADATA wsa_data;
    if (WSAStartup(MAKEWORD(2, 2), &wsa_data) != 0) {
        fprintf(stderr, "WSAStartup failed.\n");
        return 1;
    }
    g_stop_requested = false;
    SetConsoleCtrlHandler(consoleCtrlHandler, TRUE);
#else
    g_stop_requested = false;
    signal(SIGPIPE, SIG_IGN);
    signal(SIGINT, posixSignalHandler);
    signal(SIGTERM, posixSignalHandler);
#endif

    mm_socket_t server_sock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (server_sock == MM_INVALID_SOCKET) {
        fprintf(stderr, "Failed to create socket (error %d).\n", mm_last_sock_err());
#ifdef _WIN32
        WSACleanup();
#endif
        return 1;
    }

    int opt = 1;
    setsockopt(server_sock, SOL_SOCKET, SO_REUSEADDR, (const char *)&opt, sizeof(opt));

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons((unsigned short)port);
    if (strcmp(bind_host, "0.0.0.0") == 0) {
        addr.sin_addr.s_addr = htonl(INADDR_ANY);
    } else {
        addr.sin_addr.s_addr = inet_addr(bind_host);
        if (addr.sin_addr.s_addr == INADDR_NONE) {
            addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        }
    }

    if (bind(server_sock, (struct sockaddr *)&addr, sizeof(addr)) == MM_SOCKET_ERROR) {
        fprintf(stderr, "Failed to bind %s:%d (error %d).\n",
                bind_host, port, mm_last_sock_err());
        mm_close_socket(server_sock);
#ifdef _WIN32
        WSACleanup();
#endif
        return 1;
    }

    if (listen(server_sock, 16) == MM_SOCKET_ERROR) {
        fprintf(stderr, "Failed to listen on %s:%d (error %d).\n",
                bind_host, port, mm_last_sock_err());
        mm_close_socket(server_sock);
#ifdef _WIN32
        WSACleanup();
#endif
        return 1;
    }

    g_listen_socket = server_sock;

    printf("================================================================\n");
    printf("  MedMate HTTP REST API Server\n");
    printf("  Listening on: http://%s:%d\n", bind_host, port);
    printf("  SQLite DB:    %s\n", app->db.db_path);
    printf("  Loaded:       %lu medicines, %lu pending doses, %lu reminders\n",
           (unsigned long)app->medicines.count,
           (unsigned long)app->pending_doses.size,
           (unsigned long)app->reminders.count);
    printf("  Press Ctrl+C to stop.\n");
    printf("================================================================\n");
    fflush(stdout);

    while (!g_stop_requested) {
        struct sockaddr_in client_addr;
#ifdef _WIN32
        int client_len = (int)sizeof(client_addr);
#else
        socklen_t client_len = (socklen_t)sizeof(client_addr);
#endif
        mm_socket_t client_sock = accept(server_sock, (struct sockaddr *)&client_addr, &client_len);
        if (client_sock == MM_INVALID_SOCKET) {
            if (g_stop_requested) {
                break;
            }
            continue;
        }
        handleClientConnection(app, client_sock);
        mm_close_socket(client_sock);
    }

    if (g_listen_socket != MM_INVALID_SOCKET) {
        mm_close_socket(g_listen_socket);
        g_listen_socket = MM_INVALID_SOCKET;
    }
#ifdef _WIN32
    SetConsoleCtrlHandler(consoleCtrlHandler, FALSE);
    WSACleanup();
#endif
    printf("MedMate HTTP Server stopped cleanly.\n");
    return 0;
}
