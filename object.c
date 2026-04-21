#include <openssl/sha.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stddef.h>
#include "pes.h"

// ---------- OBJECT PATH ----------

void object_path(const ObjectID *id, char *path_out) {
    char hex[HASH_HEX_SIZE + 1];
    hash_to_hex(id, hex);
    sprintf(path_out, "%s/%s", OBJECTS_DIR, hex);
}

// ---------- WRITE OBJECT ----------

int object_write(ObjectType type, const void *data, size_t size, ObjectID *out) {
    SHA256_CTX ctx;
    SHA256_Init(&ctx);

    SHA256_Update(&ctx, &type, sizeof(type));
    SHA256_Update(&ctx, data, size);
    SHA256_Final(out->hash, &ctx);

    char path[256];
    object_path(out, path);

    FILE *f = fopen(path, "wb");
    if (!f) return -1;

    if (fwrite(&type, sizeof(type), 1, f) != 1) {
        fclose(f);
        return -1;
    }

    if (fwrite(data, size, 1, f) != 1) {
        fclose(f);
        return -1;
    }

    fclose(f);
    return 0;
}

// ---------- READ OBJECT (FINAL VERSION WITH INTEGRITY CHECK) ----------

int object_read(const ObjectID *id, ObjectType *type, void **data, size_t *size) {
    char path[256];
    object_path(id, path);

    FILE *f = fopen(path, "rb");
    if (!f) return -1;

    // Get file size
    fseek(f, 0, SEEK_END);
    long fsize = ftell(f);

    if (fsize <= sizeof(ObjectType)) {
        fclose(f);
        return -1;
    }

    rewind(f);

    // Read full file
    unsigned char *buffer = malloc(fsize);
    if (!buffer) {
        fclose(f);
        return -1;
    }

    if (fread(buffer, fsize, 1, f) != 1) {
        free(buffer);
        fclose(f);
        return -1;
    }

    fclose(f);

    // ---------- HASH CHECK ----------
    unsigned char computed_hash[32];
    SHA256_CTX ctx;

    SHA256_Init(&ctx);
    SHA256_Update(&ctx, buffer, fsize);
    SHA256_Final(computed_hash, &ctx);

    if (memcmp(computed_hash, id->hash, 32) != 0) {
        free(buffer);
        return -1;   // integrity failed
    }

    // ---------- EXTRACT ----------
    memcpy(type, buffer, sizeof(ObjectType));

    if (*type != OBJ_BLOB && *type != OBJ_TREE && *type != OBJ_COMMIT) {
        free(buffer);
        return -1;
    }

    *size = fsize - sizeof(ObjectType);
    /* Allocate size+1 and null-terminate so string parsers (commit_parse) work */
    *data = malloc(*size + 1);

    if (!*data) {
        free(buffer);
        return -1;
    }

    memcpy(*data, buffer + sizeof(ObjectType), *size);
    ((char *)*data)[*size] = '\0';

    free(buffer);
    return 0;
}
// Phase 1: object store implementation complete
