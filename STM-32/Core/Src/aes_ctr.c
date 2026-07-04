#include <stdio.h>
#include <string.h>
#include "aes.h"
#include "aes_ctr.h"

static void AES_CTR_IncrementCounter(uint8_t counter[16])
{
    for(int i = 15; i >= 0; i--)
    {
        counter[i]++;

        if(counter[i] != 0)
            break;
    }
}

void AES_CTR_Process(uint8_t *data, uint32_t len, const uint8_t key[16], const uint8_t counter[16])
{
    uint8_t keystream[16];
    uint8_t local_counter[16];
    uint32_t remaining = len;
    uint32_t block_len;
    memcpy(local_counter, counter, 16);
    while(remaining > 0)
    {
        AES_EncryptBlock(local_counter,keystream,key);

        if(remaining > AES_BLOCK_SIZE)
        {
        block_len = AES_BLOCK_SIZE;
        }
        else
        {
        block_len = remaining;
        }

        for(int i = 0; i < block_len ; i++){
            data[i] ^= keystream[i];
        }

        AES_CTR_IncrementCounter(local_counter);

        data += block_len;

        remaining -= block_len;
    }
}
