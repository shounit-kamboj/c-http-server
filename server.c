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

#define CRLF "\r\n"
#define SPACE " "


typedef struct {
    string method;
    string uri;
    string version;
} http_req_line;

typedef enum  http_result{
    HTTP_RES_OK = 200,
    HTTP_RES_BAD_REQUESTS = 400,
    HTTP_RES_NOT_FOUND = 404,
    HTTP_RES_INTERNAL_SERVER_ERR = 500,
} http_result;

const char* http_result_to_string(http_result result){
    switch(result){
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

string http_resp_generate(char* buffer, size_t buffer_len,http_result result, size_t body_len){
	 int n = 0;
	 string response;
	 response.len = 0;
	 memset(buffer,0,buffer_len);

	 response.len += sprintf(buffer, "%s %d %s" CRLF,"HTTP/1.0",result, http_result_to_string(result));
	 response.len +=  sprintf(buffer + response.len, "Content-Length: %zu" CRLF, body_len);
	 response.len += sprintf(buffer + response.len, "Content-Type: text/html" CRLF);
	 response.len +=  sprintf(buffer + response.len, CRLF);
	 response.data = buffer;
	 return response;
}

bool http_send_resp(int socket, string header, string body){
	ssize_t n = send(socket,header.data,header.len,0);

	if(n < 0){
	perror("send()");
	return false;
	}
	if(n == 0){
		fprintf(stderr, "send() returned 0\n");
		return false;
	}
	n = send(socket,body.data,body.len,0);

	return true;
}


int handle_client(int client_socket) {
    ssize_t n = 0;
    char buffer[1024];
    string hello_body = string_from_cstr("Hello, World!");
    string bye_body = string_from_cstr("Bye, World!");
    string err_404 = string_from_cstr("ERROR 404: Not Found <a href=\"/\">back to home</a>");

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

        free_splits(&lines);

        if (result != HTTP_RES_OK) {
            printf("Error: failed to parse req line\n");
            return -1;
        }

        string route_hello = string_from_cstr("/hello");
        string route_bye = string_from_cstr("/bye");

        if (string_equal(&req_line.uri, &route_hello)) {
           if(!http_send_resp(client_socket, http_resp_generate(buffer,sizeof(buffer),HTTP_RES_OK, hello_body.len), hello_body)){
           return -1;
           }
        }
       else if (string_equal(&req_line.uri, &route_bye)) {
            if(!http_send_resp(client_socket, http_resp_generate(buffer, sizeof(buffer), HTTP_RES_OK, bye_body.len), bye_body)){
            return -1;
            }
        }
        else {
           printf("ERROR: Unknown route: \"%.*s\"\n", (int)req_line.uri.len, req_line.uri.data);
           (void)http_send_resp(client_socket, http_resp_generate(buffer, sizeof(buffer), HTTP_RES_NOT_FOUND, err_404.len), err_404);
           return -1;
        }


        close(client_socket);
        break;
    }

    printf("\n-----\n");
    return 0;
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

    printf("listening on http://localhost:%d/\n",PORT);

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