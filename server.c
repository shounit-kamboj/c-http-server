#include <sys/socket.h>
#include <stdio.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <unistd.h>
#include <string.h>
#include <stdbool.h>
#include <stdlib.h>
#include <assert.h>
#include "string_op.h"
#include <limits.h>
#include <sys/stat.h>
#include "fs.h"
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <netinet/tcp.h>

#define CRLF "\r\n"
#define SPACE " "

const string_view WEB_ROOT = STRING_VIEW_FROM_LITERAL("./www/");

typedef struct {
    string_view method;
    string_view uri;
    string_view version;
} http_req_line;

typedef enum http_result {
    HTTP_RES_OK = 200,
    HTTP_RES_BAD_REQUESTS = 400,
    HTTP_RES_NOT_FOUND = 404,
    HTTP_RES_INTERNAL_SERVER_ERR = 500,
} http_result;

const char *http_result_to_string(http_result result) {
    switch (result) {
    case HTTP_RES_OK:
        return "OK";
    case HTTP_RES_BAD_REQUESTS:
        return "Bad Request";
    case HTTP_RES_INTERNAL_SERVER_ERR:
        return "Internal Server Error";
    case HTTP_RES_NOT_FOUND:
        return "Not Found";
    default:
        return "Unknown";
    }
}

http_req_line http_req_line_init(void) {
    http_req_line line;
    memset(&line, 0, sizeof(line));
    return line;
}

http_result parse_req_line(const char *buffer, size_t len, http_req_line *req_line) {
    if (!buffer || !req_line) {
        return HTTP_RES_INTERNAL_SERVER_ERR;
    }
    string_splits components = split_string(buffer, len, SPACE);

    if (components.count != 3) {
        printf("ERROR: invalid req, expected 3 components, got %zu\n", components.count);
        return HTTP_RES_BAD_REQUESTS;
    }

    req_line->method.data = components.splits[0].data;
    req_line->method.len = components.splits[0].len;
    req_line->uri.data = components.splits[1].data;
    req_line->uri.len = components.splits[1].len;
    req_line->version.data = components.splits[2].data;
    req_line->version.len = components.splits[2].len;

    free_splits(&components);

    return HTTP_RES_OK;
}

string_view http_resp_generate(char *buffer, size_t buffer_len, http_result result, size_t body_len) {
    string_view response;
    response.len = 0;
    memset(buffer, 0, buffer_len);

    response.len += sprintf(buffer, "%s %d %s" CRLF, "HTTP/1.1", result, http_result_to_string(result));
    response.len += sprintf(buffer + response.len, "Content-Length: %zu" CRLF, body_len);
    response.len += sprintf(buffer + response.len, "Content-Type: text/html" CRLF);
    response.len += sprintf(buffer + response.len, CRLF);
    response.data = buffer;
    return response;
}

bool http_send_resp(int socket, string_view header, string_view body) {
    ssize_t n = send(socket, header.data, header.len, 0);

    if (n < 0) {
        perror("send()");
        return false;
    }
    if (n == 0) {
        fprintf(stderr, "send() returned 0\n");
        return false;
    }
    n = send(socket, body.data, body.len, 0);

    return true;
}

static string_view err_404 = STRING_VIEW_FROM_LITERAL("ERROR 404: Not Found <a href=\"/\">back to home</a>");

bool http_serve_file(int socket, string_view filename) {
    char buffer[1024];
    int in_fd = -1;
    char filename_buffer[PATH_MAX];
    string_view header;
    bool return_val = true;

        // block any path containing ".." so requests can't leave WEB_ROOT
    for (size_t i = 0; i + 1 < filename.len; ++i) {
       if (filename.data[i] == '.' && filename.data[i + 1] == '.') {
                http_send_resp(socket,
                               http_resp_generate(buffer, sizeof(buffer), HTTP_RES_NOT_FOUND, err_404.len), err_404);
                return false;
       }
    }


    memcpy(filename_buffer, WEB_ROOT.data, WEB_ROOT.len);
    memcpy(filename_buffer + WEB_ROOT.len, filename.data, filename.len);
    filename_buffer[WEB_ROOT.len + filename.len] = 0;
    printf("filenamebuf: %s",filename_buffer);

    fs_metadata file_meta = get_fs_metadata(string_from_cstr(filename_buffer));
    if (!file_meta.exists) {
        (void)http_send_resp(socket,
                             http_resp_generate(buffer, sizeof(buffer), HTTP_RES_NOT_FOUND, err_404.len), err_404);
        return false;
    }

    header = http_resp_generate(buffer, sizeof(buffer), HTTP_RES_OK, file_meta.size);

    ssize_t n = send(socket, header.data, header.len, 0);

    if (n < 0) {
        perror("send()");
        return_val = false;
        goto cleanup;
    }
    if (n == 0) {
        fprintf(stderr, "send() returned 0\n");
        return_val = false;
        goto cleanup;
    }

    in_fd = open(filename_buffer, O_RDONLY);
    if (in_fd < 0) {
        http_send_resp(socket,
                       http_resp_generate(buffer, sizeof(buffer), HTTP_RES_NOT_FOUND, err_404.len), err_404);
        return_val = false;
        goto cleanup;
    }
    // send file contents in chunks using read() + send()
    char chunk[4096];
    ssize_t bytes_read;
    while ((bytes_read = read(in_fd, chunk, sizeof(chunk))) > 0) {
        ssize_t chunk_sent = 0;
        while (chunk_sent < bytes_read) {
            ssize_t s = send(socket, chunk + chunk_sent, (size_t)(bytes_read - chunk_sent), 0);
            if (s < 0) {
                perror("send()");
                return_val = false;
                goto cleanup;
            }
            chunk_sent += s;
        }
    }
    if (bytes_read < 0) {
        perror("read()");
        return_val = false;
        goto cleanup;
    }

cleanup:
    if (in_fd != -1) {
        close(in_fd);
    }
    return return_val;
}

void* handle_client(void* client_socket_ptr) {
	int client_socket = (int) client_socket_ptr;
    ssize_t n = 0;
    char buffer[1024];
    int result = 0;

    string_view err_404 = string_from_cstr("ERROR 404: Not Found <a href=\"/\">back to home</a>");

    while (1) {
        memset(buffer, 0, sizeof(buffer));
        n = read(client_socket, buffer, sizeof(buffer) - 1);

        if (n < 0) {
            perror("read(client_socket)");
            result = -1;
            break;
        }

        if (n == 0) {
            printf("connection closed gracefully\n");
            break;
        }

        printf("Requests:\n%s", buffer);

        string_splits lines = split_string(buffer, n, CRLF);

        if (lines.count < 1) {
            printf("ERROR: empty request\n");
            result =  -1;
            break;
        }

        http_req_line req_line = http_req_line_init();

        http_result result_parse = parse_req_line(lines.splits[0].data, lines.splits[0].len, &req_line);

        free_splits(&lines);

        if (result_parse != HTTP_RES_OK) {
            printf("Error: failed to parse req line\n");
             result =  -1;
             break;
        }

        string_view route_root = string_from_cstr("/");

        if (string_equal(&req_line.uri, &route_root)) {
            if (!http_serve_file(client_socket, string_from_cstr("index.html"))) {
        		result = -1;
				break;
            }

        } else {
        	if (!http_serve_file(client_socket, req_line.uri)) {
        		result = -1;
              	break;

            }


        }


    }

       printf("closing connection result: %d\n", result);

    close(client_socket);
    printf("\n-----\n");

   return ((void*)result);

}

const int PORT = 6969;

int main(void) {
    // declare
    int rc = 0;
    struct sockaddr_in bind_addr;
    int tcp_socket = 0;
    int ret = 0;
    int client_socket = 0;
    int enabled = true;
    pthread_t* threads = NULL;
 	size_t thread_count = 0;
 	size_t thread_cap = 10;
 	threads = calloc(thread_cap,sizeof(pthread_t));

    const char *web_root = "./www";

    fs_metadata web_root_meta = get_fs_metadata(string_from_cstr(web_root));
    if (!web_root_meta.exists) {
        mkdir(web_root, S_IRWXU | S_IRGRP | S_IXGRP | S_IROTH | S_IXOTH);
    }

    // init
    memset(&bind_addr, 0, sizeof(bind_addr));
    tcp_socket = socket(AF_INET, SOCK_STREAM, 0);
    if (tcp_socket < 0) {
        perror("socket");
        return 1;
    }

    printf("socket creation succeeded\n");

    (void)setsockopt(tcp_socket, SOL_SOCKET, SO_REUSEADDR, &enabled, sizeof(enabled));

    bind_addr.sin_port = htons(PORT);
    bind_addr.sin_family = AF_INET;
    bind_addr.sin_addr.s_addr = INADDR_ANY;

    rc = bind(tcp_socket, (const struct sockaddr *)&bind_addr, sizeof(bind_addr));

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

    printf("listening on http://localhost:%d/\n", PORT);



    while (1) {
        printf("waiting for connection...\n");
        client_socket = accept(tcp_socket, NULL, NULL);
        if (client_socket < 0) {
            perror("accept");
            continue;
        }
        printf("got a connection!\n");

         int one = 1;
		 setsockopt(client_socket, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));

        pthread_t thread;


        rc = pthread_create(&thread, NULL, handle_client, (void*)client_socket);
		if(rc != 0){
        perror("pthread_create");
        continue;
        }
        threads[thread_count++] = thread;
        if(thread_count + 1 > thread_cap){
        	thread_cap *= 2;
	        pthread_t* new_threads = realloc(threads, thread_cap*sizeof(pthread_t));

        	if(!new_threads){
        		perror("realloc");
        		goto exit;
        	}
        	threads = new_threads;
        }





    }

exit:
        for(size_t i = 0;  i < thread_count; ++i){
        	pthread_kill(threads[i],SIGTERM);
        }
        close(tcp_socket);
        return ret;
}
