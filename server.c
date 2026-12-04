#include <sys/socket.h>
#include <stdio.h>
#include  <arpa/inet.h>
#include <netinet/in.h>
#include <unistd.h>
#include <string.h>
#include <stdbool.h>
#include <stdlib.h>

    const char* CRLF = "\r\n";
    const char* SPACE = " ";

    typedef struct {
        char* method;
        char* uri;
        char* version;
    } http_req_line;

    typedef enum{
        HTTP_RES_OK,
        HTTP_RES_INTERNAL_SERVER_ERR,
    } http_result;

    typedef struct{
        char* start;
        size_t len;
    }string_view;

    typedef struct{
        string_view* splits;
        size_t count;
        size_t capacity;
    }string_splits;

    static string_splits split_string(const char* str, size_t len, char split_by){
        string_splits result;
        const char* start = str;
        size_t result_i = 0;

        result.capacity = 8;
        result.splits = calloc(sizeof(string_view), result.capacity);
        result.count = 0;

        for(size_t i = 0; i < len; i++){
            if(str[i] == split_by){
                result.splits[result_i].start = start;
                result.splits[result_i].len = &str[i] -  start;
                result.count++;
                result_i++;
                start = &str[i+1];

                if(result.count >= result.capacity){
                    result.capacity *= 2;
                    string_view* temp = realloc(result.splits, sizeof(string_view) * result.capacity);
                   if(temp){
                    result.splits = temp;
                   }
                   else{
                    perror("realloc");
                    abort();
                   }
                }
            }

        }

        size_t last_len = &str[len] - start;
        if(last_len > 0){
           result.splits[result_i].start = start;
           result.splits[result_i].len = last_len;
           result.count++;
        }
         return result;
    }

    static void free_splits(string_splits* splits){
        if(splits){
            free(splits->splits);
            splits->splits = NULL;
        }
    }

    http_req_line http_req_line_init(){
        http_req_line line;
        line.method = NULL;
        line.uri = NULL;
        line.version = NULL;
        return line;
    }

    http_result parse_req_line(const char* buffer, size_t len, http_req_line* req_line){
         if(!buffer || !req_line){
             return HTTP_RES_INTERNAL_SERVER_ERR;
         }
         req_line -> method = "Get"; //hard coded for now
         req_line -> version = "HTTP/1.0"; //hard coded for now
         HTTP_RES_OK;
    }

    int handle_client(int client_socket){
     ssize_t n = 0;
     char buffer[1024];
     const char* hello = "HTTP/1.0 200 OK\r\n"
                        "Content-Type: text/plain\r\n"
                        "Content-Length: 13\r\n"
                        "Connection: close\r\n"
                        "\r\n"
                        "Hello, World!";

     while(1){
        memset(buffer,0,sizeof(buffer));
        n = read(client_socket, buffer, sizeof(buffer) - 1);

        if(n < 0){
            perror("read(client_socket)");
            return -1;
        }

         if(n == 0){
            printf("connection closed gracefully");
            break;
         }

         printf("Requests:\n%s",buffer);
        (void)write(client_socket, hello, strlen(hello));
        close(client_socket);
        break;

     }

        printf("\n-----\n");
        return 0;
    }



    int main(void){
        //declare
        int rc = 0;
        struct sockaddr_in bind_addr;
        int tcp_socket = 0;
        int ret = 0;
        int client_socket = 0;
        int enabled = true;

        //init
        memset(&bind_addr, 0, sizeof(bind_addr));
        tcp_socket = socket( AF_INET, SOCK_STREAM, 0);
        if(tcp_socket < 0){
            perror("socket");
            return 1;
        }

        printf("socket creation succeeded\n");

        (void)setsockopt(tcp_socket, SOL_SOCKET, SO_REUSEADDR, &enabled,  sizeof(enabled));


        bind_addr.sin_port = htons(6969);
        bind_addr.sin_family = AF_INET;
        bind_addr.sin_addr.s_addr = INADDR_ANY;

         rc = bind(tcp_socket, (const struct sockaddr*)&bind_addr, sizeof(bind_addr));

        if(rc < 0){
        perror("bind");
        ret = 1;
        goto exit;
        }
        printf("bind succeeded\n");

       rc = listen(tcp_socket, SOMAXCONN);
       if(rc < 0){
        perror("listen");
        ret = 1;
        goto exit;
        }

         printf("listen succeeded\n");

        while(1){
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