#include <sys/socket.h>
#include <stdio.h>
#include  <arpa/inet.h>
#include <netinet/in.h>
#include <unistd.h>
#include <string.h>
#include <stdbool.h>

    int handle_client(int client_socket){
     ssize_t n = 0;
     char buffer[100];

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

         printf("%s",buffer);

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
         printf("got a connection!\n");

         rc = handle_client(client_socket);

         }

         exit:
         close(tcp_socket);
         return ret;



    }