#ifndef AES_CTR_H
#define AES_CTR_H

#include <stdint.h>

void AES_CTR_Process(uint8_t *data, uint32_t len, const uint8_t key[16], const uint8_t counter[16]);

#endif
