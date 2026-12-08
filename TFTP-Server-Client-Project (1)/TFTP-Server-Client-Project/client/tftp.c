/*
 * File: tftp.c
 * Description: Creates and processes TFTP packets.
 */

#include "tftp.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>

// Sends a file to the client using DATA and ACK packets.
void send_file(int sockfd, struct sockaddr_in client_addr,
               socklen_t client_len, char *filename, int mode)
{
    // Open the file in read-only mode.
    int fd = open(filename, O_RDONLY);
    if (fd < 0) {
        perror("file open failed");
        return;
    }

    char buffer[BUFFER_SIZE];
    uint16_t block = 1;    // First DATA block starts from 1.
    int bytes_read;
    int retries;

    printf("Starting file transfer: %s\n", filename);

    while (1) {
        // Clear the buffer before creating each DATA packet.
        memset(buffer, 0, BUFFER_SIZE);

        // Set the DATA opcode and convert it to network byte order.
        uint16_t opcode = htons(DATA);
        uint16_t net_block = htons(block);

        // Store the opcode and block number in the packet header.
        memcpy(buffer, &opcode, 2);
        memcpy(buffer + 2, &net_block, 2);

        if (mode == OCTET) {
            // Read up to 512 bytes directly into the packet payload.
            bytes_read = read(fd, buffer + 4, 512);
        }
        else if (mode == NETASCII) {
            char temp[512];

            // Read file data into a temporary buffer for conversion.
            bytes_read = read(fd, temp, 512);

            if (bytes_read < 0) {
                perror("file read failed");
                close(fd);
                return;
            }

            int j = 0;

            // Convert each newline to CR-LF.
            for (int i = 0; i < bytes_read && j < 512; i++) {
                if (temp[i] == '\n' && j < 511) {
                    buffer[4 + j] = '\r';
                    j++;
                }

                // Copy the original character into the payload.
                buffer[4 + j] = temp[i];
                j++;
            }

            // Store the converted payload length.
            bytes_read = j;
        }
        else {
            // Stop if the transfer mode is invalid.
            printf("Invalid transfer mode\n");
            close(fd);
            return;
        }

        // Handle errors while reading the file.
        if (bytes_read < 0) {
            perror("file read failed");
            close(fd);
            return;
        }

        retries = 0;

        while (retries < MAX_RETRIES) {
            // Send the DATA packet to the client.
            sendto(sockfd, buffer, bytes_read + 4, 0,
                   (struct sockaddr *)&client_addr, client_len);

            printf("sent block %u\n", block);

            char ack_buf[BUFFER_SIZE];

            // Wait for the client's ACK packet.
            int n = recvfrom(sockfd, ack_buf, BUFFER_SIZE, 0,
                             (struct sockaddr *)&client_addr, &client_len);

            if (n >= 4) {
                uint16_t ack_opcode, ack_block;

                // Extract the ACK opcode and block number safely.
                memcpy(&ack_opcode, ack_buf, 2);
                memcpy(&ack_block, ack_buf + 2, 2);

                // Convert the received values to host byte order.
                ack_opcode = ntohs(ack_opcode);
                ack_block = ntohs(ack_block);

                // Accept the ACK only for the current DATA block.
                if (ack_opcode == ACK && ack_block == block) {
                    printf("Received ACK %u\n", block);
                    break;
                }
            }

            // Retry if the correct ACK was not received.
            retries++;
            printf("Retry %d for block %u\n", retries, block);
        }

        // Stop the transfer if all retries fail.
        if (retries == MAX_RETRIES) {
            printf("Transfer failed: Max retries reached\n");
            close(fd);
            return;
        }

        // A payload smaller than 512 bytes marks the final block.
        if (bytes_read < 512)
            break;

        // Move to the next DATA block.
        block++;
    }

    printf("File transfer completed\n");

    // Release the file descriptor.
    close(fd);
}

// Receives DATA packets, saves their payload, and sends ACK packets.
void receive_file(int sockfd, struct sockaddr_in client_addr,
                  socklen_t client_len, char *filename, int mode){
    // Create the destination file or truncate an existing file.
    int fd = open(filename, O_WRONLY | O_CREAT | O_TRUNC, 0644);

    if (fd < 0) {
        perror("File create failed");
        return;
    }

    char buffer[BUFFER_SIZE];
    uint16_t expected_block = 1;    // First expected DATA block.
    int retries = 0;

    printf("Receiving file: %s\n", filename);

    while (1) {
        // Receive a DATA packet from the sender.
        int n = recvfrom(sockfd, buffer, BUFFER_SIZE, 0,
                         (struct sockaddr *)&client_addr, &client_len);

        if (n < 0) {
            // Retry receiving after an error or timeout.
            retries++;

            if (retries >= MAX_RETRIES) {
                printf("Receive failed: Max retries reached\n");
                close(fd);
                return;
            }

            continue;
        }

        // Ignore packets that do not contain a complete header.
        if (n < 4)
            continue;

        uint16_t opcode, block;

        // Extract the opcode and block number from the header.
        memcpy(&opcode, buffer, 2);
        memcpy(&block, buffer + 2, 2);

        // Convert packet fields to host byte order.
        opcode = ntohs(opcode);
        block = ntohs(block);

        // Process only the expected DATA block.
        if (opcode == DATA && block == expected_block) {

            // Write the payload after the 4-byte TFTP header.
            int total = 0;

            while (total < n - 4) {
                int written = write(fd, buffer + 4 + total,
                                    n - 4 - total);

                // Handle errors and partial writes.
                if (written <= 0) {
                    perror("file write failed");
                    close(fd);
                    return;
                }

                total += written;
            }

            char ack[4];

            // Prepare the ACK opcode and received block number.
            uint16_t ack_opcode = htons(ACK);
            uint16_t ack_block = htons(block);

            // Store the ACK header in network byte order.
            memcpy(ack, &ack_opcode, 2);
            memcpy(ack + 2, &ack_block, 2);

            // Send ACK to confirm successful receipt of the block.
            sendto(sockfd, ack, 4, 0,
                   (struct sockaddr *)&client_addr, client_len);

            printf("Received block %u\n", block);

            // Stop when the final DATA packet contains fewer than 512 bytes.
            if (n - 4 < 512)
                break;

            // Expect the next block and reset the retry counter.
            expected_block++;
            retries = 0;
        }
    }

    printf("File received successfully\n");

    // Close the destination file.
    close(fd);
}
