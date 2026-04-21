// util.c: hash conversion utilities
#include <stdio.h>
#include <string.h>
#include "pes.h"

void hash_to_hex(const ObjectID *id, char *hex_out) {
    for (int i = 0; i < HASH_SIZE; i++)
        sprintf(hex_out + (i * 2), "%02x", id->hash[i]);
    hex_out[HASH_HEX_SIZE] = '\0';
}

int hex_to_hash(const char *hex, ObjectID *id_out) {
    for (int i = 0; i < HASH_SIZE; i++)
        sscanf(hex + (i * 2), "%2hhx", &id_out->hash[i]);
    return 0;
}
