#include "tftp.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <arpa/inet.h>
#include <stdint.h>
#include <errno.h>

/* Reads a file and sends it to the client in DATA blocks, waiting for ACKs. */
void send_file(int sockfd, struct sockaddr_in client_addr,
               socklen_t client_len, char *filename, int mode){
    int fd = open(filename, O_RDONLY);
    if (fd < 0) {
        perror("File open failed");
        return;
    }

    char buffer[BUFFER_SIZE];
    uint16_t block = 1;

    printf("Starting file transfer: %s\n", filename);

    while (1) {
        memset(buffer, 0, BUFFER_SIZE);

        /* Prepare the DATA packet header. */
        uint16_t opcode = htons(DATA);
        uint16_t block_num = htons(block);

        memcpy(buffer, &opcode, 2);
        memcpy(buffer + 2, &block_num, 2);

        int bytes_read;

        // Reads file data according to the selected transfer mode.
        if (mode == OCTET) {
            bytes_read = read(fd, buffer + 4, 512);
        }
        else if (mode == NETASCII) {
            char temp[512];

            bytes_read = read(fd, temp, 512);

            if (bytes_read < 0) {
                perror("File read failed");
                close(fd);
                return;
            }

            int j = 0;

            // Converts newline characters to CR-LF for NETASCII.
            for (int i = 0; i < bytes_read; i++) {
                if (temp[i] == '\n') {
                    buffer[4 + j++] = '\r';
                }

                buffer[4 + j++] = temp[i];
            }

            bytes_read = j;
        }
        else {
            bytes_read = read(fd, buffer + 4, 512);
        }

        if (bytes_read < 0) {
            perror("File read failed");
            close(fd);
            return;
        }

        int retries = 0;

        // Retries sending the current block if its ACK is not received.
        while (retries < MAX_RETRIES) {
            int sent = sendto(
                sockfd, buffer, bytes_read + 4, 0,
                (struct sockaddr *)&client_addr, client_len
            );

            if (sent < 0) {
                perror("sendto failed");
                close(fd);
                return;
            }

            printf("Sent block %u\n", block);

            char ack_buf[BUFFER_SIZE];

            int n = recvfrom(
                sockfd, ack_buf, BUFFER_SIZE, 0,
                (struct sockaddr *)&client_addr, &client_len
            );

            if (n >= 4) {
                uint16_t ack_opcode;
                uint16_t ack_block;

                memcpy(&ack_opcode, ack_buf, 2);
                memcpy(&ack_block, ack_buf + 2, 2);

                ack_opcode = ntohs(ack_opcode);
                ack_block = ntohs(ack_block);

                // Accepts only an ACK for the current block.
                if (ack_opcode == ACK && ack_block == block) {
                    printf("Received ACK %u\n", block);
                    break;
                }
            }

            retries++;
            printf("Retry %d for block %u\n", retries, block);
        }

        if (retries == MAX_RETRIES) {
            printf("Transfer failed: Max retries reached\n");
            close(fd);
            return;
        }

        // A block shorter than 512 bytes marks the end of the file.
        if (bytes_read < 512)
            break;

        block++;
    }

    printf("File transfer completed\n");
    close(fd);
}

/* Receives DATA blocks, writes them to a file, and acknowledges each block. */
void receive_file(int sockfd, struct sockaddr_in client_addr,
                  socklen_t client_len, char *filename, int mode){
    int fd = open(filename, O_WRONLY | O_CREAT);

    if (fd < 0) {
        perror("File create failed");
        return;
    }

    char buffer[BUFFER_SIZE];
    uint16_t expected_block = 1;
    int retries = 0;

    printf("Receiving file: %s\n", filename);

    while (1) {
        int n = recvfrom(
            sockfd, buffer, BUFFER_SIZE, 0,
            (struct sockaddr *)&client_addr, &client_len
        );

        if (n < 0) {
            if (errno == EINTR)
                continue;

            perror("recvfrom failed");
            close(fd);
            return;
        }

        if (n < 4) {
            retries++;

            if (retries == MAX_RETRIES) {
                printf("Receive failed: Max retries reached\n");
                close(fd);
                return;
            }

            continue;
        }

        uint16_t opcode;
        uint16_t block;

        memcpy(&opcode, buffer, 2);
        memcpy(&block, buffer + 2, 2);

        opcode = ntohs(opcode);
        block = ntohs(block);

        // Processes the expected DATA block and writes its payload.
        if (opcode == DATA && block == expected_block) {
            int data_size = n - 4;
            int written = 0;

            /* Handles partial writes until all received data is saved. */
            while (written < data_size) {
                ssize_t count = write(
                    fd, buffer + 4 + written,
                    data_size - written
                );

                if (count < 0) {
                    if (errno == EINTR)
                        continue;

                    perror("File write failed");
                    close(fd);
                    return;
                }

                if (count == 0) {
                    fprintf(stderr, "File write made no progress\n");
                    close(fd);
                    return;
                }

                written += (int)count;
            }

            // Sends an ACK for the successfully received block.
            char ack[4];

            uint16_t ack_opcode = htons(ACK);
            uint16_t ack_block = htons(block);

            memcpy(ack, &ack_opcode, 2);
            memcpy(ack + 2, &ack_block, 2);

            if (sendto(
                    sockfd, ack, 4, 0,
                    (struct sockaddr *)&client_addr, client_len
                ) < 0) {
                perror("ACK send failed");
                close(fd);
                return;
            }

            printf("Received block %u\n", block);

            // Stops receiving when the final, short DATA block arrives.
            if (data_size < 512)
                break;

            expected_block++;
            retries = 0;
        }
        else if (opcode == DATA &&
                 block == (uint16_t)(expected_block - 1)) {
            /* Resends the ACK when a duplicate DATA block arrives. */
            char ack[4];

            uint16_t ack_opcode = htons(ACK);
            uint16_t ack_block = htons(block);

            memcpy(ack, &ack_opcode, 2);
            memcpy(ack + 2, &ack_block, 2);

            sendto(
                sockfd, ack, 4, 0,
                (struct sockaddr *)&client_addr, client_len
            );
        }
    }

    printf("File received successfully\n");
    close(fd);
}
