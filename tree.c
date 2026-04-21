// tree_serialize: sorts entries by name for deterministic hashing
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pes.h"
#include "tree.h"
#include "index.h"

/* Provided in object.c */
int object_write(ObjectType type, const void *data, size_t size, ObjectID *out);

/* Comparator: sort TreeEntries by name */
static int entry_cmp(const void *a, const void *b) {
    const TreeEntry *ea = (const TreeEntry *)a;
    const TreeEntry *eb = (const TreeEntry *)b;
    return strcmp(ea->name, eb->name);
}

/*
 * tree_serialize
 *
 * Serializes a Tree to raw bytes sorted by entry name.
 * Format per entry: "<octal_mode> <name>\0<HASH_SIZE raw bytes>"
 */
int tree_serialize(const Tree *tree, void **out_data, size_t *out_len) {
    if (!tree || !out_data || !out_len) return -1;

    /* Sort a copy so we don't mutate the caller's data */
    Tree sorted = *tree;
    qsort(sorted.entries, (size_t)sorted.count, sizeof(TreeEntry), entry_cmp);

    /* Calculate total buffer size */
    size_t total = 0;
    for (int i = 0; i < sorted.count; i++) {
        char tmp[32];
        int mlen = snprintf(tmp, sizeof(tmp), "%o", sorted.entries[i].mode);
        total += (size_t)mlen + 1;                    /* "mode " */
        total += strlen(sorted.entries[i].name) + 1;  /* "name\0" */
        total += HASH_SIZE;
    }

    char *buf = malloc(total);
    if (!buf) return -1;
    char *ptr = buf;

    for (int i = 0; i < sorted.count; i++) {
        const TreeEntry *e = &sorted.entries[i];
        int written = sprintf(ptr, "%o %s", e->mode, e->name);
        ptr += written;
        *ptr++ = '\0';
        memcpy(ptr, e->hash.hash, HASH_SIZE);
        ptr += HASH_SIZE;
    }

    *out_data = buf;
    *out_len  = total;
    return 0;
}

/*
 * tree_parse
 *
 * Parses raw tree bytes back into a Tree struct.
 */
int tree_parse(const void *data, size_t len, Tree *tree_out) {
    if (!data || !tree_out) return -1;

    memset(tree_out, 0, sizeof(Tree));

    const char *ptr = (const char *)data;
    const char *end = ptr + len;

    while (ptr < end) {
        if (tree_out->count >= MAX_TREE_ENTRIES) return -1;
        TreeEntry *e = &tree_out->entries[tree_out->count];

        /* Parse octal mode */
        const char *sp = (const char *)memchr(ptr, ' ', (size_t)(end - ptr));
        if (!sp) return -1;
        char mode_buf[16];
        size_t mlen = (size_t)(sp - ptr);
        if (mlen >= sizeof(mode_buf)) return -1;
        memcpy(mode_buf, ptr, mlen);
        mode_buf[mlen] = '\0';
        e->mode = (uint32_t)strtoul(mode_buf, NULL, 8);
        ptr = sp + 1;

        /* Parse null-terminated name */
        const char *nul = (const char *)memchr(ptr, '\0', (size_t)(end - ptr));
        if (!nul) return -1;
        size_t name_len = (size_t)(nul - ptr);
        if (name_len >= sizeof(e->name)) return -1;
        memcpy(e->name, ptr, name_len);
        e->name[name_len] = '\0';
        ptr = nul + 1;

        /* Parse raw hash */
        if (end - ptr < (ptrdiff_t)HASH_SIZE) return -1;
        memcpy(e->hash.hash, ptr, HASH_SIZE);
        ptr += HASH_SIZE;

        tree_out->count++;
    }
    return 0;
}

/*
 * tree_from_index
 *
 * Builds a flat Tree from the current index and writes it as a tree object.
 * Returns the root tree's ObjectID in *id_out.
 */
int tree_from_index(ObjectID *id_out) {
    if (!id_out) return -1;

    Index idx;
    if (index_load(&idx) != 0) return -1;

    Tree tree;
    memset(&tree, 0, sizeof(tree));

    for (int i = 0; i < idx.count && tree.count < MAX_TREE_ENTRIES; i++) {
        TreeEntry *te = &tree.entries[tree.count];
        te->mode = (idx.entries[i].mode == 0100755) ? 0100755 : 0100644;
        te->hash = idx.entries[i].hash;

        /* Use only the basename for a flat tree */
        const char *slash = strrchr(idx.entries[i].path, '/');
        const char *name  = slash ? slash + 1 : idx.entries[i].path;
        strncpy(te->name, name, sizeof(te->name) - 1);
        te->name[sizeof(te->name) - 1] = '\0';

        tree.count++;
    }

    void *data = NULL;
    size_t size = 0;
    if (tree_serialize(&tree, &data, &size) != 0) return -1;

    int rc = object_write(OBJ_TREE, data, size, id_out);
    free(data);
    return rc;
}
// tree.c: complete tree object implementation
