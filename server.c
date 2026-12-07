#include <sys/socket.h>
#include <stdio.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <unistd.h>
#include <string.h>
#include <stdbool.h>
#include <stdlib.h>
#include <assert.h>

#define CRLF "\r\n"
#define SPACE " "

typedef struct {
    const char* data;
    size_t len;
} string;

bool string_equal(string* l, string* r) {
    return l->len == r->len && memcmp(l->data, r->data, l->len) == 0;
}

string string_from_cstr(const char* str) {
    string s;
    s.len = strlen(str);
    s.data = str;
    return s;
}

typedef struct {
    string method;
    string uri;
    string version;
} http_req_line;

typedef enum {
    HTTP_RES_OK = 200,
    HTTP_RES_BAD_REQUESTS = 400,
    HTTP_RES_INTERNAL_SERVER_ERR = 500,
} http_result;

typedef struct {
    const char* start;
    size_t len;
} string_view;

typedef struct {
    string_view* splits;
    size_t count;
    size_t capacity;
} string_splits;

static string_splits split_string(const char* str, size_t len, const char* split_by) {
    string_splits result;
    const char* start = str;
    size_t result_i = 0;
    size_t split_by_len = strlen(split_by);

    result.capacity = 8;
    result.splits = (string_view*)calloc(result.capacity, sizeof(string_view)); // fixed: (count, size)
    result.count = 0;
    if (!result.splits) {                                                       // added: NULL check
        perror("calloc()");
        abort();
    }

    for (size_t i = 0; i < len; ++i) {
        if (i + split_by_len <= len && memcmp(&str[i], split_by, split_by_len) == 0) { // fixed: <=
            result.splits[result_i].start = start;                              // fixed: .start, not .data
            result.splits[result_i].len = &str[i] - start;
            result.count += 1;
            result_i += 1;
            start = &str[i + split_by_len];
            i += split_by_len - 1;                                              // fixed: loop's ++i adds the last 1

            if (result.count == result.capacity) {
                result.capacity *= 2;
                string_view* temp = (string_view*)realloc(result.splits, sizeof(string_view) * result.capacity);
                if (temp) {
                    result.splits = temp;
                } else {
                    perror("realloc()");
                    abort();
                }
            }
        }
    }

    // added: the piece after the last delimiter (always has room, since we grow right after each append)
    result.splits[result_i].start = start;
    result.splits[result_i].len = &str[len] - start;
    result.count += 1;

    return result;
}

static void free_splits(string_splits* splits) {
    if (splits) {
        free(splits->splits);
        splits->splits = NULL;
    }
}

http_req_line http_req_line_init() {
    http_req_line line;
    memset(&line, 0, sizeof(line));
    return line;
}

http_result parse_req_line(const char* buffer, size_t len, http_req_line* req_line) {
    if (!buffer || !req_line) {
        return HTTP_RES_INTERNAL_SERVER_ERR;
    }
    string_splits components = split_string(buffer, len, SPACE);

    if (components.count != 3) {
        printf("ERROR: invalid req, expected 3 components, got %zu\n", components.count);
        return HTTP_RES_BAD_REQUESTS;
    }

    req_line->method.data = components.splits[0].start;
    req_line->method.len = components.splits[0].len;
    req_line->uri.data = components.splits[1].start;
    req_line->uri.len = components.splits[1].len;
    req_line->version.data = components.splits[2].start;
    req_line->version.len = components.splits[2].len;

    free_splits(&components);

    return HTTP_RES_OK;
}

int handle_client(int client_socket) {
    ssize_t n = 0;
    char buffer[1024];
    const char* hello = "HTTP/1.0 200 OK\r\n"
                        "Content-Type: text/plain\r\n"
                        "Content-Length: 13\r\n"
                        "Connection: close\r\n"
                        "\r\n"
                        "Hello, World!";
    const char* bye = "HTTP/1.0 200 OK\r\n"
                      "Content-Type: text/plain\r\n"
                      "Content-Length: 11\r\n"
                      "Connection: close\r\n"
                      "\r\n"
                      "Bye, World!";

    while (1) {
        memset(buffer, 0, sizeof(buffer));
        n = read(client_socket, buffer, sizeof(buffer) - 1);

        if (n < 0) {
            perror("read(client_socket)");
            return -1;
        }

        if (n == 0) {
            printf("connection closed gracefully");
            break;
        }

        printf("Requests:\n%s", buffer);

        string_splits lines = split_string(buffer, n, CRLF);

        if (lines.count < 1) {
            printf("ERROR: empty request\n");
            return -1;
        }

        http_req_line req_line = http_req_line_init();

        http_result result = parse_req_line(lines.splits[0].start, lines.splits[0].len, &req_line);

        if (result != HTTP_RES_OK) {
            printf("Error: failed to parse req line\n");
            return -1;
        }

        string route_hello = string_from_cstr("/hello");
        string route_bye = string_from_cstr("/bye");

        if (string_equal(&req_line.uri, &route_hello)) {
            (void)write(client_socket, hello, strlen(hello));
        }
        else if (string_equal(&req_line.uri, &route_bye)) {
            (void)write(client_socket, bye, strlen(bye));
        }
        else {
            printf("ERROR: Unknown route: \"%.*s\"\n", (int)req_line.uri.len, req_line.uri.data);
            return -1;
        }

        free_splits(&lines);
        close(client_socket);
        break;
    }

    printf("\n-----\n");
    return 0;
}

int main(void) {
    // declare
    int rc = 0;
    struct sockaddr_in bind_addr;
    int tcp_socket = 0;
    int ret = 0;
    int client_socket = 0;
    int enabled = true;

    // init
    memset(&bind_addr, 0, sizeof(bind_addr));
    tcp_socket = socket(AF_INET, SOCK_STREAM, 0);
    if (tcp_socket < 0) {
        perror("socket");
        return 1;
    }

    printf("socket creation succeeded\n");

    (void)setsockopt(tcp_socket, SOL_SOCKET, SO_REUSEADDR, &enabled, sizeof(enabled));

    bind_addr.sin_port = htons(6969);
    bind_addr.sin_family = AF_INET;
    bind_addr.sin_addr.s_addr = INADDR_ANY;

    rc = bind(tcp_socket, (const struct sockaddr*)&bind_addr, sizeof(bind_addr));

    if (rc < 0) {
        perror("bind");
        ret = 1;
        goto exit;
    }
    printf("bind succeeded\n");

    rc = listen(tcp_socket, SOMAXCONN);
    if (rc < 0) {
        perror("listen");
        ret = 1;
        goto exit;
    }

    printf("listen succeeded\n");

    while (1) {
        printf("waiting for connection...\n");
        client_socket = accept(tcp_socket, NULL, NULL);
        if (client_socket < 0) {
            perror("accept");
            continue;
        }
        printf("got a connection!\n");

        rc = handle_client(client_socket);
    }

exit:
    close(tcp_socket);
    return ret;
}