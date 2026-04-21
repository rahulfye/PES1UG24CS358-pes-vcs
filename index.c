// index_load: parses text-based index file
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <dirent.h>
#include <unistd.h>
#include <fcntl.h>
#include "pes.h"
#include "index.h"

/* Forward declaration from object.c */
int object_write(ObjectType type, const void *data, size_t size, ObjectID *out);

/* ── index_load ──────────────────────────────────────────────────────────── */
int index_load(Index *idx) {
    memset(idx, 0, sizeof(Index));
    FILE *f = fopen(INDEX_FILE, "r");
    if (!f) return 0;  /* no index yet — that's fine */

    while (!feof(f)) {
        IndexEntry e;
        char hex[HASH_HEX_SIZE + 1];
        if (fscanf(f, "%o %64s %lu %u %511s",
                   &e.mode, hex,
                   (unsigned long *)&e.mtime_sec,
                   &e.size, e.path) != 5)
            break;
        hex_to_hash(hex, &e.hash);
        idx->entries[idx->count++] = e;
    }
    fclose(f);
    return 0;
}

/* ── index_save (atomic: temp + rename) ─────────────────────────────────── */
int index_save(const Index *idx) {
    char tmp_path[] = INDEX_FILE ".tmp";
    FILE *f = fopen(tmp_path, "w");
    if (!f) return -1;

    for (int i = 0; i < idx->count; i++) {
        const IndexEntry *e = &idx->entries[i];
        char hex[HASH_HEX_SIZE + 1];
        hash_to_hex(&e->hash, hex);
        fprintf(f, "%o %s %lu %u %s\n",
                e->mode, hex,
                (unsigned long)e->mtime_sec,
                e->size, e->path);
    }
    fflush(f);
    fsync(fileno(f));
    fclose(f);
    return rename(tmp_path, INDEX_FILE);
}

/* ── index_find ──────────────────────────────────────────────────────────── */
IndexEntry *index_find(Index *idx, const char *path) {
    for (int i = 0; i < idx->count; i++) {
        if (strcmp(idx->entries[i].path, path) == 0)
            return &idx->entries[i];
    }
    return NULL;
}

/* ── index_remove ────────────────────────────────────────────────────────── */
int index_remove(Index *idx, const char *path) {
    for (int i = 0; i < idx->count; i++) {
        if (strcmp(idx->entries[i].path, path) == 0) {
            /* Shift remaining entries left */
            memmove(&idx->entries[i], &idx->entries[i + 1],
                    (size_t)(idx->count - i - 1) * sizeof(IndexEntry));
            idx->count--;
            return 0;
        }
    }
    return -1;  /* not found */
}

/* ── index_add ───────────────────────────────────────────────────────────── */
int index_add(Index *idx, const char *path) {
    struct stat st;
    if (stat(path, &st) < 0) return -1;

    FILE *f = fopen(path, "rb");
    if (!f) return -1;

    void *data = malloc((size_t)st.st_size + 1);
    if (!data) { fclose(f); return -1; }
    size_t nread = fread(data, 1, (size_t)st.st_size, f);
    fclose(f);

    ObjectID id;
    object_write(OBJ_BLOB, data, nread, &id);
    free(data);

    /* Update existing entry or append a new one */
    IndexEntry *existing = index_find(idx, path);
    IndexEntry *e = existing ? existing : &idx->entries[idx->count];

    e->mode     = (st.st_mode & 0111) ? 0100755 : 0100644;
    e->hash     = id;
    e->mtime_sec = (uint64_t)st.st_mtime;
    e->size     = (uint32_t)st.st_size;
    strncpy(e->path, path, sizeof(e->path) - 1);
    e->path[sizeof(e->path) - 1] = '\0';

    if (!existing) idx->count++;
    return 0;
}

/* ── Helper: collect working-directory files recursively ─────────────────── */
static void collect_files(const char *dir, char paths[][512], int *n, int max) {
    DIR *d = opendir(dir);
    if (!d) return;
    struct dirent *ent;
    while ((ent = readdir(d)) != NULL && *n < max) {
        if (ent->d_name[0] == '.') continue;  /* skip hidden / .pes */
        char full[512];
        snprintf(full, sizeof(full), "%s/%s",
                 strcmp(dir, ".") == 0 ? "" : dir, ent->d_name);
        /* remove leading "/" if dir was "." */
        const char *rel = (full[0] == '/') ? full + 1 : full;
        struct stat st;
        if (stat(rel, &st) < 0) continue;
        if (S_ISDIR(st.st_mode)) {
            collect_files(rel, paths, n, max);
        } else if (S_ISREG(st.st_mode)) {
            strncpy(paths[*n], rel, 511);
            paths[*n][511] = '\0';
            (*n)++;
        }
    }
    closedir(d);
}

/* ── index_status ────────────────────────────────────────────────────────── */
int index_status(const Index *idx) {
    /* Collect all regular files in the working directory */
    static char wd_files[MAX_INDEX_ENTRIES][512];
    int wd_count = 0;
    collect_files(".", wd_files, &wd_count, MAX_INDEX_ENTRIES);

    /* ---- Staged changes (everything in the index) ---- */
    printf("Staged changes:\n");
    if (idx->count == 0) {
        printf("    (nothing to show)\n");
    } else {
        for (int i = 0; i < idx->count; i++) {
            printf("    staged:     %s\n", idx->entries[i].path);
        }
    }
    printf("\n");

    /* ---- Unstaged changes (tracked files differing from index) ---- */
    printf("Unstaged changes:\n");
    int unstaged = 0;
    for (int i = 0; i < idx->count; i++) {
        const char *p = idx->entries[i].path;
        struct stat st;
        if (stat(p, &st) < 0) {
            printf("    deleted:    %s\n", p);
            unstaged++;
        } else {
            /* Quick check: mtime or size changed */
            if ((uint64_t)st.st_mtime != idx->entries[i].mtime_sec ||
                (uint32_t)st.st_size  != idx->entries[i].size) {
                printf("    modified:   %s\n", p);
                unstaged++;
            }
        }
    }
    if (!unstaged) printf("    (nothing to show)\n");
    printf("\n");

    /* ---- Untracked files ---- */
    printf("Untracked files:\n");
    int untracked = 0;
    for (int i = 0; i < wd_count; i++) {
        int found = 0;
        for (int j = 0; j < idx->count; j++) {
            if (strcmp(wd_files[i], idx->entries[j].path) == 0) {
                found = 1;
                break;
            }
        }
        if (!found) {
            printf("    untracked:  %s\n", wd_files[i]);
            untracked++;
        }
    }
    if (!untracked) printf("    (nothing to show)\n");

    return 0;
}
// index_status: compares working dir against index
