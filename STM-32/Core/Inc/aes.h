#ifndef AES_H
#define AES_H
#include <stdint.h>

#define AES_BLOCK_SIZE 16
#define AES_KEY_SIZE   16 //NOT USING YET HAVE TO REMOVE
#define AES_ROUNDS     10

void AES_EncryptBlock(const uint8_t input[16], uint8_t output[16], const uint8_t key[16]);

#endif
