
#include "tftp.h"
#include "client.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <arpa/inet.h>

// Configure the server IP and port.
int setup_server(struct sockaddr_in *server_addr, char *ip)
{
    memset(server_addr, 0, sizeof(*server_addr));

    server_addr->sin_family = AF_INET;
    server_addr->sin_port = htons(PORT);

    if (inet_pton(AF_INET, ip, &server_addr->sin_addr) != 1)
        return -1;

    return 0;
}

// Set the transfer mode.
void set_mode(tftp_client_t *client, char *mode)
{
    if (strcasecmp(mode, "octet") == 0)
        client->mode = OCTET;
    else if (strcasecmp(mode, "netascii") == 0)
        client->mode = NETASCII;
    else
        printf("Invalid mode. Use octet or netascii.\n");
}

// Send a Read Request to download a file.
void send_RRQ(tftp_client_t *client, char *filename)
{
    char buffer[BUFFER_SIZE];
    int index = 0;
    unsigned short opcode = htons(RRQ);

    memcpy(buffer + index, &opcode, 2);
    index += 2;

    strcpy(buffer + index, filename);
    index += strlen(filename) + 1;

    char *mode = (client->mode == NETASCII) ? "netascii" : "octet";
    strcpy(buffer + index, mode);
    index += strlen(mode) + 1;

    sendto(client->sockfd, buffer, index, 0,
           (struct sockaddr *)&client->server_addr,
           client->server_len);
}

// Send a Write Request to upload a file.
void send_WRQ(tftp_client_t *client, char *filename)
{
    char buffer[BUFFER_SIZE];
    int index = 0;
    unsigned short opcode = htons(WRQ);

    memcpy(buffer + index, &opcode, 2);
    index += 2;

    strcpy(buffer + index, filename);
    index += strlen(filename) + 1;

    char *mode = (client->mode == NETASCII) ? "netascii" : "octet";
    strcpy(buffer + index, mode);
    index += strlen(mode) + 1;

    sendto(client->sockfd, buffer, index, 0,
           (struct sockaddr *)&client->server_addr,
           client->server_len);
}

// Upload a local file to the server.
void client_put_file(tftp_client_t *client, char *filename)
{
    int fd = open(filename, O_RDONLY);

    if (fd == -1) {
        perror("File open failed");
        return;
    }
    close(fd);

    send_WRQ(client, filename);

    char buffer[BUFFER_SIZE];
    struct sockaddr_in server;
    socklen_t server_len = sizeof(server);

    int n = recvfrom(client->sockfd, buffer, sizeof(buffer), 0,
                     (struct sockaddr *)&server, &server_len);

    if (n < 0) {
        perror("WRQ response");
        return;
    }

    if (n < 2) {
        printf("Invalid server response\n");
        return;
    }

    unsigned short opcode;
    memcpy(&opcode, buffer, 2);
    opcode = ntohs(opcode);

    if (opcode == ERROR) {
        if (n > 4)
            printf("Server error: %s\n", buffer + 4);
        else
            printf("Server returned an error\n");
        return;
    }

    if (opcode != ACK || n < 4) {
        printf("Invalid server response\n");
        return;
    }

    unsigned short block;
    memcpy(&block, buffer + 2, 2);
    block = ntohs(block);

    if (block != 0) {
        printf("Expected ACK block 0\n");
        return;
    }

    send_file(client->sockfd, server, server_len,
              filename, client->mode);
}

// Download a file from the server.
void client_get_file(tftp_client_t *client, char *filename)
{
    send_RRQ(client, filename);

    receive_file(client->sockfd, client->server_addr,
                 client->server_len, filename, client->mode);
}

// Create a UDP connection to the server.
int connect_to_server(tftp_client_t *client, char *ip)
{
    if (client->sockfd >= 0)
        close(client->sockfd);

    client->sockfd = -1;
    client->connected = 0;

    if (setup_server(&client->server_addr, ip) == -1) {
        printf("Invalid server IP address\n");
        return -1;
    }

    client->sockfd = socket(AF_INET, SOCK_DGRAM, 0);

    if (client->sockfd == -1) {
        perror("Socket creation failed");
        return -1;
    }

    struct timeval tv;
    tv.tv_sec = TIMEOUT_SEC;
    tv.tv_usec = 0;

    if (setsockopt(client->sockfd, SOL_SOCKET, SO_RCVTIMEO,&tv, sizeof(tv)) == -1) {
        perror("setsockopt failed");
        close(client->sockfd);
        client->sockfd = -1;
        return -1;
    }

    client->server_len = sizeof(client->server_addr);
    strcpy(client->server_ip, ip);
    client->connected = 1;

    printf("Connected to server %s\n", ip);
    return 0;
}

void print_help_menu(){
	// print help message to the stdout
	fprintf(stdout, "\n> Options:\n"
		"   mode <mode>\t\tSets the transfer mode to be used: "
		"   octet or netascii.\n"
		"   get <filename>\t get file from server and save it.\n"
		"   put <filename> put file from client to sever and save it.\n"
		"   quit\t\tQuit and close the client.\n"
		"   help\t\tPrint this help menu.\n");
}

// Run the client command loop.
int main(void){
    tftp_client_t client;
    char command[BUFFER_SIZE];
    char cmd[20];

    memset(&client, 0, sizeof(client));
    client.sockfd = -1;
    client.mode = OCTET;

    print_help_menu();

    // Infinite execution loop.
    while (1)
    {
        printf("tftp> ");
        fflush(stdout);

        // Read the command.
        if (scanf("%1023s", command) != 1)
            break;

        cmd[0] = '\0';
        sscanf(command, "%19s", cmd);

        // HELP
        if (strncmp(cmd, "help", 5) == 0)
        {
            print_help_menu();
        }
        // CONNECT
        else if (strncmp(cmd, "connect", 8) == 0)
        {
            char ip[20];

            if (scanf("%15s", ip) != 1)
                printf("Usage: connect <server_ip>\n");
            else
                connect_to_server(&client, ip);
        }
        // MODE
        else if (strncmp(cmd, "mode", 5) == 0){
           if (!client.connected)
                printf("Connect to a server first\n");
            char mode[20];
            if (scanf("%19s", mode) != 1)
                 printf("Usage: mode <octet|netascii>\n");
             else
                set_mode(&client, mode);
        }
        // GET
        else if (strncmp(cmd, "get", 4) == 0){
            char filename[BUFFER_SIZE];

            if (!client.connected)
                printf("Connect to a server first\n");
            else if (scanf("%1023s", filename) != 1)
                printf("Usage: get <filename>\n");
            else
                client_get_file(&client, filename);
        }
        // PUT
        else if (strncmp(cmd, "put", 4) == 0)
        {
            char filename[BUFFER_SIZE];

            if (!client.connected)
                printf("Connect to a server first\n");
            else if (scanf("%1023s", filename) != 1)
                printf("Usage: put <filename>\n");
            else
                client_put_file(&client, filename);
        }
        // QUIT
        else if (strncmp(cmd, "quit", 5) == 0)
        {
            printf("Quitting TFTP Client as requested.\n");
            break;
        }
        // INVALID COMMAND
        else
        {
            printf("Invalid command.\n");
        }
    }

    if (client.sockfd >= 0)
        close(client.sockfd);
}