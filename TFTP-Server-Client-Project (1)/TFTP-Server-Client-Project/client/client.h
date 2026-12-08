#ifndef TFTP_CLIENT_H
#define TFTP_CLIENT_H

#include "tftp.h"
#include <netinet/in.h>

typedef struct
{
    int sockfd;
    struct sockaddr_in server_addr;
    socklen_t server_len;
    char server_ip[INET_ADDRSTRLEN];
    int mode;
    int connected;
} tftp_client_t;

int setup_server(struct sockaddr_in *server_addr, char *ip);
void set_mode(tftp_client_t *client,char *mode);
void send_WRQ(tftp_client_t *client, char *filename);
void print_help_menu();
void send_RRQ(tftp_client_t *client, char *filename);
void client_put_file(tftp_client_t *client, char *filename);
void client_get_file(tftp_client_t *client, char *filename);
int connect_to_server(tftp_client_t *client, char *ip);

#endif