#include "tftp.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include <fcntl.h>
#include <stdint.h>
#include <errno.h>
#include <sys/socket.h>
#include <sys/select.h>
#include <netinet/in.h>
#include <arpa/inet.h>

#define SERVER_PORT 6969
#define TIMEOUT_SEC 5

/* Creates the UDP socket, binds the server port, and waits for client requests. */
int main(void)
{
    int server_fd = socket(AF_INET, SOCK_DGRAM, 0);

    if (server_fd < 0) {
        perror("socket creation failed");
        return 1;
    }

    struct sockaddr_in server_addr;
    memset(&server_addr, 0, sizeof(server_addr));

    server_addr.sin_family = AF_INET;
    server_addr.sin_addr.s_addr = htonl(INADDR_ANY);
    server_addr.sin_port = htons(SERVER_PORT);

    if (bind(server_fd, (struct sockaddr *)&server_addr,
             sizeof(server_addr)) < 0) {
        perror("bind");
        close(server_fd);
        return 1;
    }

    printf("TFTP Server listening on port %d...\n", SERVER_PORT);

    fd_set activefds, readfds;
    FD_ZERO(&activefds);
    FD_SET(server_fd, &activefds);

    while (1) {
        readfds = activefds;

        struct timeval tv;
        tv.tv_sec = TIMEOUT_SEC;
        tv.tv_usec = 0;

        int result = select(server_fd + 1, &readfds, NULL, NULL, &tv);

        if (result < 0) {
            if (errno == EINTR)
                continue;
            perror("select");
            break;
        }

        if (result == 0)
            continue;

        if (FD_ISSET(server_fd, &readfds)) {
            unsigned char request[1024];

            struct sockaddr_in client;
            socklen_t client_len = sizeof(client);

            // Receives a request and records the client's address.
            int n = recvfrom(
                server_fd, request, sizeof(request), 0,
                (struct sockaddr *)&client, &client_len
            );

            if (n < 0) {
                perror("recvfrom");
                continue;
            }

            handle_client(server_fd, client, client_len, request, n);
        }
    }

    close(server_fd);
    return 0;
}

/* Validates the request, extracts the filename and mode, and handles RRQ or WRQ. */
void handle_client(int sockfd, struct sockaddr_in client_addr,
                   socklen_t client_len, unsigned char *buffer, int n){
    if (n < 4) {
        printf("Invalid request packet\n");
        return;
    }

    uint16_t opcode;
    memcpy(&opcode, buffer, 2);
    opcode = ntohs(opcode);  // Converts the opcode to host byte order.

    // Extracts the null-terminated filename after the opcode.
    char filename[256];

    size_t filename_len = strnlen((char *)buffer + 2, n - 2);

    if (filename_len == 0 ||
        filename_len >= sizeof(filename) ||
        filename_len == (size_t)(n - 2)) {
        printf("Invalid filename\n");
        return;
    }

    memcpy(filename, buffer + 2, filename_len);
    filename[filename_len] = '\0';

    // Locates and extracts the transfer mode after the filename.
    size_t mode_offset = 2 + filename_len + 1;

    if (mode_offset >= (size_t)n) {
        printf("Missing transfer mode\n");
        return;
    }

    char *mode_str = (char *)buffer + mode_offset;
    size_t remaining = (size_t)n - mode_offset;
    size_t mode_len = strnlen(mode_str, remaining);

    if (mode_len == 0 || mode_len == remaining) {
        printf("Invalid transfer mode\n");
        return;
    }

    int mode;

    // Converts the received mode string into an internal mode constant.
    if (strcasecmp(mode_str, "octet") == 0) {
        mode = OCTET;
    }
    else if (strcasecmp(mode_str, "netascii") == 0) {
        mode = NETASCII;
    }
    else {
        printf("Unsupported transfer mode: %s\n", mode_str);
        return;
    }

    printf("Request received for file: %s\n", filename);

    // RRQ: Opens the requested file and sends it to the client.
    if (opcode == RRQ) {
        printf("RRQ request\n");

        int fd = open(filename, O_RDONLY);

        if (fd < 0) {
            unsigned char err[64];
            uint16_t err_opcode = htons(ERROR);
            uint16_t err_code;
            const char *msg;

            // Selects the appropriate error message.
            if (errno == ENOENT) {
                err_code = htons(1);
                msg = "File not found";
            }
            else {
                err_code = htons(2);
                msg = "Access violation";
            }

            memcpy(err, &err_opcode, 2);
            memcpy(err + 2, &err_code, 2);
            strcpy((char *)err + 4, msg);

            sendto(sockfd, err, strlen(msg) + 5, 0,
                   (struct sockaddr *)&client_addr, client_len);

            printf("%s\n", msg);
            return;
        }

        close(fd);

        // Sends the requested file using the selected transfer mode.
        send_file(sockfd, client_addr, client_len, filename, mode);
    }

    // WRQ: Creates a new destination file and receives data from the client.
    else if (opcode == WRQ) {
        printf("WRQ request\n");

        // O_EXCL prevents overwriting a file that already exists.
        int fd = open(filename, O_WRONLY | O_CREAT | O_EXCL, 0644);

        if (fd < 0) {
            unsigned char err[64];
            uint16_t err_opcode = htons(ERROR);
            uint16_t err_code;
            const char *msg;

            // Reports whether the file exists or cannot be created.
            if (errno == EEXIST) {
                err_code = htons(6);
                msg = "File already exists";
            }
            else {
                err_code = htons(2);
                msg = "Cannot create file";
            }

            memcpy(err, &err_opcode, 2);
            memcpy(err + 2, &err_code, 2);
            strcpy((char *)err + 4, msg);

            sendto(sockfd, err, strlen(msg) + 5, 0,
                   (struct sockaddr *)&client_addr, client_len);

            printf("%s\n", msg);
            return;
        }

        close(fd);

        // Sends ACK for block 0 to allow the client to start uploading.
        unsigned char ack[4];

        uint16_t ack_opcode = htons(ACK);
        uint16_t ack_block = htons(0);

        memcpy(ack, &ack_opcode, 2);
        memcpy(ack + 2, &ack_block, 2);

        if (sendto(sockfd, ack, sizeof(ack), 0,
                   (struct sockaddr *)&client_addr, client_len) < 0) {
            perror("ACK send failed");
            unlink(filename);  // Removes the empty file if ACK fails.
            return;
        }

        // Receives the uploaded file using the selected transfer mode.
        receive_file(sockfd, client_addr, client_len, filename, mode);
    }

    else {
        printf("Unknown opcode: %u\n", opcode);
    }
}
