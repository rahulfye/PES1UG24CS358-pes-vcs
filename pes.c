// pes.c: full CLI implementation for PES-VCS
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include "pes.h"
#include "index.h"
#include "commit.h"

/* Forward declarations */
int object_write(ObjectType type, const void *data, size_t size, ObjectID *out);

/* ─── mkdir -p equivalent ─────────────────────────────────────────────────── */
static void mkdirp(const char *path) {
    char tmp[512];
    snprintf(tmp, sizeof(tmp), "%s", path);
    for (char *p = tmp + 1; *p; p++) {
        if (*p == '/') { *p = '\0'; mkdir(tmp, 0755); *p = '/'; }
    }
    mkdir(tmp, 0755);
}

/* ─── pes init ────────────────────────────────────────────────────────────── */
static int cmd_init(void) {
    mkdirp(OBJECTS_DIR);
    mkdirp(REFS_DIR);
    FILE *f = fopen(HEAD_FILE, "w");
    if (!f) { perror("HEAD"); return -1; }
    fprintf(f, "ref: refs/heads/main\n");
    fclose(f);
    f = fopen(INDEX_FILE, "w");
    if (f) fclose(f);
    printf("Initialized empty PES repository in .pes/\n");
    return 0;
}

/* ─── pes add ─────────────────────────────────────────────────────────────── */
static int cmd_add(int argc, char *argv[]) {
    if (argc < 3) { fprintf(stderr, "usage: pes add <file>...\n"); return 1; }
    Index idx;
    index_load(&idx);
    int rc = 0;
    for (int i = 2; i < argc; i++) {
        if (index_add(&idx, argv[i]) != 0) {
            fprintf(stderr, "error: cannot add '%s'\n", argv[i]);
            rc = 1;
        }
    }
    index_save(&idx);
    return rc;
}

/* ─── pes status ──────────────────────────────────────────────────────────── */
static int cmd_status(void) {
    Index idx;
    index_load(&idx);
    index_status(&idx);
    return 0;
}

/* ─── pes commit ──────────────────────────────────────────────────────────── */
static int cmd_commit(int argc, char *argv[]) {
    const char *message = NULL;
    for (int i = 2; i < argc - 1; i++) {
        if (strcmp(argv[i], "-m") == 0) { message = argv[i + 1]; break; }
    }
    if (!message) {
        fprintf(stderr, "error: commit requires a message (-m \"message\")\n");
        return 1;
    }
    ObjectID cid;
    if (commit_create(message, &cid) != 0) {
        fprintf(stderr, "error: commit failed\n");
        return 1;
    }
    char hex[HASH_HEX_SIZE + 1];
    hash_to_hex(&cid, hex);
    printf("Committed: %.12s... %s\n", hex, message);
    return 0;
}

/* ─── pes log ─────────────────────────────────────────────────────────────── */
static void log_cb(const ObjectID *id, const Commit *c, void *ctx) {
    (void)ctx;
    char hex[HASH_HEX_SIZE + 1];
    hash_to_hex(id, hex);
    time_t ts = (time_t)c->timestamp;
    char timebuf[64];
    strftime(timebuf, sizeof(timebuf), "%Y-%m-%d %H:%M:%S", localtime(&ts));
    printf("commit %s\n", hex);
    printf("Author: %s\n", c->author);
    printf("Date:   %s\n\n    %s\n\n", timebuf, c->message);
}

static int cmd_log(void) {
    if (commit_walk(log_cb, NULL) != 0) {
        fprintf(stderr, "error: no commits yet\n");
        return 1;
    }
    return 0;
}

/* ─── main ────────────────────────────────────────────────────────────────── */
int main(int argc, char *argv[]) {
    if (argc < 2) {
        fprintf(stderr, "usage: pes <command> [args]\ncommands: init, add, status, commit, log\n");
        return 1;
    }
    const char *cmd = argv[1];
    if (strcmp(cmd, "init")   == 0) return cmd_init();
    if (strcmp(cmd, "add")    == 0) return cmd_add(argc, argv);
    if (strcmp(cmd, "status") == 0) return cmd_status();
    if (strcmp(cmd, "commit") == 0) return cmd_commit(argc, argv);
    if (strcmp(cmd, "log")    == 0) return cmd_log();
    fprintf(stderr, "pes: unknown command '%s'\n", cmd);
    return 1;
}
// pes log: walks commit history and prints formatted output
