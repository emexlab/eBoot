/*
 * SPDX-License-Identifier: LicenseRef-EPSL-1.2
 *
 * Copyright (C) 2026 emexlab
 *
 * This file is part of eBoot.
 *
 * Licensed under the emexLabs Public Source License, version 1.2
 * (EPSL 1.2).
 *
 * Private use and modification are permitted under the license.
 * Redistribution of source or binaries, modified or unmodified,
 * requires prior written permission from emexLabs.
 *
 * External deployment is subject to the source-availability
 * requirements and other conditions of the license.
 *
 * Provided "AS IS", without warranty, to the extent permitted by law.
 *
 * See LICENSE for the full license terms.
 */

#ifndef IMG4_CATALOG_H
#define IMG4_CATALOG_H

#include <sqlite3.h>
#include <openssl/evp.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>

#define CAT_MAX_ASSET  (8ULL * 1024 * 1024 * 1024)
#define CAT_MAX_RECORD 65536

struct cat_measurement {
    char *record;
    size_t record_size;
    char *product;
    char *version;
};

typedef int (*cat_measure_fn)(const char *,
                              const char *,
                              const char *,
                              struct cat_measurement *);

static int cat_id(const char *s)
{
    size_t n = strlen(s);
    return n && n <= 64 && s[0] != '.' && strspn(s, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789._-") == n;
}

static int cat_filename(const char *s)
{
    size_t n = strlen(s);
    return n && n < 128 && s[0] != '.' && strspn(s, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789._-") == n;
}

static int cat_kind(const char *s)
{
    return !strcmp(s, "firmware") || !strcmp(s, "ota") || !strcmp(s, "rom");
}

static int cat_join(char out[PATH_MAX],
                    const char *a,
                    const char *b)
{
    int n = snprintf(out, PATH_MAX, "%s/%s", a, b);
    return n < 0 || n >= PATH_MAX ? -1 : 0;
}

static int cat_private_dir(const char *path,
                           int create)
{
    struct stat st;
    if(create && mkdir(path, 0700) && errno != EEXIST)
    {
        return -1;
    }

    if(lstat(path, &st) || !S_ISDIR(st.st_mode) || st.st_uid != geteuid() || (st.st_mode & 077))
    {
        fprintf(stderr, "IMG4 store: expected private directory: %s\n", path);
        return -1;
    }

    return 0;
}

static int cat_sync_dir(const char *path)
{
    int fd = open(path, O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW);
    if(fd < 0)
    {
        return -1;
    }

    int rc = fsync(fd);
    close(fd);
    return rc;
}

static int cat_sql(sqlite3 *db,
                   const char *sql)
{
    int rc = sqlite3_exec(db, sql, NULL, NULL, NULL);
    if(rc != SQLITE_OK)
    {
        fprintf(stderr, "IMG4 store: %s\n", sqlite3_errmsg(db));
    }

    return rc == SQLITE_OK ? 0 : -1;
}

static sqlite3 *cat_open(const char *root,
                         int create,
                         int writable)
{
    char path[PATH_MAX], objects[PATH_MAX];
    sqlite3 *db = NULL;
    struct stat st;

    if(cat_private_dir(root, create) || cat_join(objects, root, "objects") ||
       cat_private_dir(objects, create) || cat_join(path, root, "releases.sqlite3"))
    {
        return NULL;
    }

    if(!lstat(path, &st))
    {
        if(!S_ISREG(st.st_mode) || st.st_uid != geteuid() || (st.st_mode & 077))
        {
            return NULL;
        }
    }
    else if(errno != ENOENT || !create)
    {
        return NULL;
    }

    if(create)
    {
        int fd = open(path, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600);
        if(fd >= 0)
        {
            close(fd);
        }
        else if(errno != EEXIST)
        {
            return NULL;
        }
    }

    int flags = writable ? SQLITE_OPEN_READWRITE : SQLITE_OPEN_READONLY;
    if(sqlite3_open_v2(path, &db, flags, NULL) != SQLITE_OK)
    {
        goto fail;
    }

    sqlite3_busy_timeout(db, 5000);
    if(writable && cat_sql(db, "PRAGMA synchronous=FULL;"))
    {
        goto fail;
    }

    sqlite3_stmt *schema = NULL;
    int ver = -1;
    if(sqlite3_prepare_v2(db, "PRAGMA user_version", -1, &schema, NULL) == SQLITE_OK && sqlite3_step(schema) == SQLITE_ROW)
    {
        ver = sqlite3_column_int(schema, 0);
    }

    sqlite3_finalize(schema);
    if(ver != 1 && !(create && ver == 0))
    {
        goto fail;
    }

    if(create && ver == 0 && cat_sql(db,
        "BEGIN IMMEDIATE;"
        "CREATE TABLE IF NOT EXISTS release("
        "kind TEXT NOT NULL CHECK(kind IN ('firmware','ota','rom')),"
        "build TEXT NOT NULL,filename TEXT NOT NULL,sha256 TEXT NOT NULL,"
        "size INTEGER NOT NULL CHECK(size>0),product TEXT NOT NULL,version TEXT NOT NULL,"
        "record BLOB,published INTEGER NOT NULL DEFAULT 0 CHECK(published IN (0,1)),"
        "PRIMARY KEY(kind,build),CHECK((kind='rom' AND record IS NULL) OR (kind!='rom' AND record IS NOT NULL)));"
        "CREATE TABLE IF NOT EXISTS policy(build TEXT PRIMARY KEY,enabled INTEGER NOT NULL CHECK(enabled IN (0,1)));"
        "PRAGMA user_version=1;COMMIT;"))
    {
        goto fail;
    }

    sqlite3_stmt *v = NULL;
    int ok = sqlite3_prepare_v2(db, "PRAGMA user_version", -1, &v, NULL) == SQLITE_OK && sqlite3_step(v) == SQLITE_ROW && sqlite3_column_int(v, 0) == 1;
    sqlite3_finalize(v);
    if(!ok)
    {
        goto fail;
    }

    if(create && cat_sync_dir(root))
    {
        goto fail;
    }

    return db;

fail:
    if(db)
    {
        sqlite3_close(db);
    }

    return NULL;
}

static int cat_init(const char *root)
{
    sqlite3 *db = cat_open(root, 1, 1);
    if(!db)
    {
        return 1;
    }

    sqlite3_close(db);
    return 0;
}

static int cat_write(int fd,
                     const unsigned char *p,
                     size_t n)
{
    while(n)
    {
        ssize_t k = write(fd, p, n);
        if(k < 0 && errno == EINTR)
        {
            continue;
        }

        if(k <= 0)
        {
            return -1;
        }

        p += k;
        n -= (size_t)k;
    }

    return 0;
}

static int cat_copy(const char *src,
                    int out,
                    char hash[65],
                    uint64_t *size)
{
    unsigned char buf[128 * 1024], digest[32];
    unsigned int dn = 0;
    struct stat st;
    int in = open(src, O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK), rc = -1;
    EVP_MD_CTX *ctx = EVP_MD_CTX_new();
    *size = 0;

    if(in < 0 || fstat(in, &st) || !S_ISREG(st.st_mode) || st.st_size <= 0 || (uint64_t)st.st_size > CAT_MAX_ASSET || !ctx || EVP_DigestInit_ex(ctx, EVP_sha256(), NULL) != 1)
    {
        goto done;
    }

    for(;;)
    {
        ssize_t n = read(in, buf, sizeof(buf));
        if(n < 0 && errno == EINTR)
        {
            continue;
        }

        if(n < 0)
        {
            goto done;
        }

        if(!n)
        {
            break;
        }

        if((uint64_t)n > CAT_MAX_ASSET - *size || cat_write(out, buf, (size_t)n) || EVP_DigestUpdate(ctx, buf, (size_t)n) != 1)
        {
            goto done;
        }

        *size += (uint64_t)n;
    }

    if(!*size || EVP_DigestFinal_ex(ctx, digest, &dn) != 1 || dn != 32 || fchmod(out, 0400) || fsync(out))
    {
        goto done;
    }

    for(unsigned i = 0; i < 32; i++)
    {
        snprintf(hash + i * 2, 3, "%02x", digest[i]);
    }

    rc = 0;

done:
    EVP_MD_CTX_free(ctx);
    if(in >= 0)
    {
        close(in);
    }

    return rc;
}

static int cat_hash_valid(const char *s)
{
    return s && strlen(s) == 64 && strspn(s, "0123456789abcdef") == 64;
}

static int cat_import(const char *root,
                      const char *kind,
                      const char *build,
                      const char *src,
                      cat_measure_fn measure)
{
    if(!cat_id(build) || !cat_kind(kind))
    {
        return 1;
    }

    sqlite3 *db = cat_open(root, 0, 1);
    sqlite3_stmt *q = NULL;
    if(!db)
    {
        return 1;
    }

    char objects[PATH_MAX], temp[PATH_MAX] = {0}, path[PATH_MAX], hash[65], filename[128];
    uint64_t size = 0;
    int fd = -1, rc = 1, transaction = 0;
    struct cat_measurement m = {0};

    if(cat_join(objects, root, "objects") || cat_join(temp, objects, ".incoming-XXXXXX"))
    {
        temp[0] = 0;
        goto done;
    }

    fd = mkstemp(temp);
    if(fd < 0)
    {
        temp[0] = 0;
        goto done;
    }

    if(cat_copy(src, fd, hash, &size))
    {
        goto done;
    }

    if(close(fd))
    {
        fd = -1;
        goto done;
    }

    fd = -1;
    if(strcmp(kind, "rom"))
    {
        if(!measure || measure(temp, kind, build, &m) || !m.record || !m.record_size || m.record_size > CAT_MAX_RECORD)
        {
            goto done;
        }
    }

    const char *base = strrchr(src, '/');
    base = base ? base + 1 : src;
    if(cat_filename(base))
    {
        snprintf(filename, sizeof(filename), "%s", base);
    }
    else
    {
        snprintf(filename, sizeof(filename), "%s.%s", build, !strcmp(kind, "ota") ? "zip" : !strcmp(kind, "firmware") ? "epsw" : "bin");
    }

    if(cat_sql(db, "BEGIN IMMEDIATE"))
    {
        goto done;
    }

    transaction = 1;
    if(sqlite3_prepare_v2(db, "INSERT INTO release(kind,build,filename,sha256,size,product,version,record) VALUES(?,?,?,?,?,?,?,?)", -1, &q, NULL) != SQLITE_OK)
    {
        goto done;
    }

    sqlite3_bind_text(q, 1, kind, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(q, 2, build, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(q, 3, filename, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(q, 4, hash, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(q, 5, (sqlite3_int64)size);
    sqlite3_bind_text(q, 6, m.product ? m.product : "", -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(q, 7, m.version ? m.version : "", -1, SQLITE_TRANSIENT);
    if(m.record)
    {
        sqlite3_bind_blob(q, 8, m.record, (int)m.record_size, SQLITE_TRANSIENT);
    }
    else
    {
        sqlite3_bind_null(q, 8);
    }

    if(sqlite3_step(q) != SQLITE_DONE)
    {
        goto done;
    }

    sqlite3_finalize(q);
    q = NULL;
    if(cat_join(path, objects, hash))
    {
        goto done;
    }

    if(link(temp, path))
    {
        if(errno != EEXIST)
        {
            goto done;
        }

        int a = open(temp, O_RDONLY | O_CLOEXEC | O_NOFOLLOW), b = open(path, O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
        struct stat st;
        unsigned char x[65536], y[65536];
        int equal = 0;

        if(a >= 0 && b >= 0 && !fstat(b, &st) && S_ISREG(st.st_mode) && (uint64_t)st.st_size == size && !(st.st_mode & 0222))
        {
            for(;;)
            {
                ssize_t n = read(a, x, sizeof(x)), k = read(b, y, sizeof(y));
                if(n < 0 || k != n || (n && memcmp(x, y, (size_t)n)))
                {
                    break;
                }

                if(!n)
                {
                    equal = 1;
                    break;
                }
            }
        }

        if(a >= 0)
        {
            close(a);
        }

        if(b >= 0)
        {
            close(b);
        }

        if(!equal)
        {
            goto done;
        }
    }

    if(cat_sync_dir(objects) || cat_sql(db, "COMMIT"))
    {
        goto done;
    }

    transaction = 0;
    rc = 0;
    printf("Imported %s %s (%llu bytes, SHA256 %s), unpublished\n", kind, build, (unsigned long long)size, hash);

done:
    if(rc)
    {
        fprintf(stderr, "IMG4 store: import failed (invalid artifact, existing release, I/O or database error): %s\n", sqlite3_errmsg(db));
    }

    sqlite3_finalize(q);
    if(transaction)
    {
        cat_sql(db, "ROLLBACK");
    }

    if(fd >= 0)
    {
        close(fd);
    }

    if(temp[0])
    {
        unlink(temp);
    }

    free(m.record);
    free(m.product);
    free(m.version);
    sqlite3_close(db);
    return rc;
}

static int cat_publish(const char *root,
                       const char *kind,
                       const char *build,
                       int published)
{
    if(!cat_kind(kind) || !cat_id(build))
    {
        return 1;
    }

    sqlite3 *db = cat_open(root, 0, 1);
    sqlite3_stmt *q = NULL;
    int rc = 1;
    if(!db)
    {
        return 1;
    }

    if(sqlite3_prepare_v2(db, "UPDATE release SET published=? WHERE kind=? AND build=?", -1, &q, NULL) == SQLITE_OK)
    {
        sqlite3_bind_int(q, 1, published);
        sqlite3_bind_text(q, 2, kind, -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(q, 3, build, -1, SQLITE_TRANSIENT);
        if(sqlite3_step(q) == SQLITE_DONE && sqlite3_changes(db) == 1)
        {
            rc = 0;
        }
    }

    sqlite3_finalize(q);
    sqlite3_close(db);
    return rc;
}

static int cat_enable(const char *root,
                      const char *build,
                      int enabled)
{
    if(!cat_id(build))
    {
        return 1;
    }

    sqlite3 *db = cat_open(root, 0, 1);
    sqlite3_stmt *q = NULL;
    int rc = 1;
    if(!db)
    {
        return 1;
    }

    if(sqlite3_prepare_v2(db, "INSERT INTO policy(build,enabled) SELECT ?,? WHERE EXISTS(SELECT 1 FROM release WHERE build=? AND kind!='rom') ON CONFLICT(build) DO UPDATE SET enabled=excluded.enabled", -1, &q, NULL) == SQLITE_OK)
    {
        sqlite3_bind_text(q, 1, build, -1, SQLITE_TRANSIENT);
        sqlite3_bind_int(q, 2, enabled);
        sqlite3_bind_text(q, 3, build, -1, SQLITE_TRANSIENT);
        if(sqlite3_step(q) == SQLITE_DONE && sqlite3_changes(db) == 1)
        {
            rc = 0;
        }
    }

    sqlite3_finalize(q);
    sqlite3_close(db);
    return rc;
}

static char *cat_record(const char *root,
                        const char *kind,
                        const char *build,
                        size_t *n)
{
    *n = 0;
    if(!cat_id(build) || !cat_kind(kind) || !strcmp(kind, "rom"))
    {
        return NULL;
    }

    sqlite3 *db = cat_open(root, 0, 0);
    sqlite3_stmt *q = NULL;
    char *out = NULL;
    if(!db)
    {
        return NULL;
    }

    if(sqlite3_prepare_v2(db, "SELECT record FROM release JOIN policy USING(build) WHERE kind=? AND build=? AND published=1 AND enabled=1", -1, &q, NULL) == SQLITE_OK)
    {
        sqlite3_bind_text(q, 1, kind, -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(q, 2, build, -1, SQLITE_TRANSIENT);
        if(sqlite3_step(q) == SQLITE_ROW)
        {
            int k = sqlite3_column_bytes(q, 0);
            const void *p = sqlite3_column_blob(q, 0);
            if(p && k > 0 && k <= CAT_MAX_RECORD && (out = malloc((size_t)k)))
            {
                memcpy(out, p, (size_t)k);
                *n = (size_t)k;
            }
        }
    }

    sqlite3_finalize(q);
    sqlite3_close(db);
    return out;
}

static void cat_json_string(sqlite3_str *s,
                            const char *v)
{
    sqlite3_str_appendchar(s, 1, '"');
    for(const unsigned char *p = (const unsigned char *)(v ? v : ""); *p; p++)
    {
        if(*p == '"' || *p == '\\')
        {
            sqlite3_str_appendchar(s, 1, '\\');
        }

        if(*p < 32)
        {
            sqlite3_str_appendf(s, "\\u%04x", (unsigned)*p);
        }
        else
        {
            sqlite3_str_appendchar(s, 1, (char)*p);
        }
    }

    sqlite3_str_appendchar(s, 1, '"');
}

static char *cat_list(const char *root,
                      const char *kind,
                      int public_only)
{
    if(kind && !cat_kind(kind))
    {
        return NULL;
    }

    sqlite3 *db = cat_open(root, 0, 0);
    sqlite3_stmt *q = NULL;
    if(!db)
    {
        return NULL;
    }

    sqlite3_str *s = sqlite3_str_new(db);
    char *out = NULL;
    if(sqlite3_prepare_v2(db, "SELECT kind,build,filename,sha256,size,product,version,published,COALESCE(enabled,0) FROM release LEFT JOIN policy USING(build) WHERE (?1 IS NULL OR kind=?1) AND (?2=0 OR published=1) ORDER BY kind,build LIMIT 10001", -1, &q, NULL) != SQLITE_OK)
    {
        goto done;
    }

    if(kind)
    {
        sqlite3_bind_text(q, 1, kind, -1, SQLITE_TRANSIENT);
    }
    else
    {
        sqlite3_bind_null(q, 1);
    }

    sqlite3_bind_int(q, 2, public_only);
    sqlite3_str_appendall(s, "{\"schemaVersion\":1,\"releases\":[");
    int step, count = 0;

    while((step = sqlite3_step(q)) == SQLITE_ROW)
    {
        if(++count > 10000)
        {
            goto done;
        }

        const char *k = (const char *)sqlite3_column_text(q, 0), *b = (const char *)sqlite3_column_text(q, 1);
        if(!cat_kind(k) || !cat_id(b))
        {
            goto done;
        }

        if(count > 1)
        {
            sqlite3_str_appendchar(s, 1, ',');
        }

        sqlite3_str_appendall(s, "{\"kind\":");
        cat_json_string(s, k);
        const char *names[] = {"build", "filename", "sha256"};
        for(int i = 1; i <= 3; i++)
        {
            sqlite3_str_appendf(s, ",\"%s\":", names[i - 1]);
            cat_json_string(s, (const char *)sqlite3_column_text(q, i));
        }

        sqlite3_str_appendf(s, ",\"size\":%lld,\"product\":", sqlite3_column_int64(q, 4));
        cat_json_string(s, (const char *)sqlite3_column_text(q, 5));
        sqlite3_str_appendall(s, ",\"version\":");
        cat_json_string(s, (const char *)sqlite3_column_text(q, 6));
        int published = sqlite3_column_int(q, 7), enabled = sqlite3_column_int(q, 8) && published && strcmp(k, "rom");
        sqlite3_str_appendf(s, ",\"published\":%s,\"signing\":%s,\"url\":\"/assets/%s/%s\"}", published ? "true" : "false", enabled ? "true" : "false", k, b);
    }

    if(step != SQLITE_DONE)
    {
        goto done;
    }

    sqlite3_str_appendall(s, "]}\n");
    out = sqlite3_str_finish(s);
    s = NULL;

done:
    if(s)
    {
        sqlite3_free(sqlite3_str_finish(s));
    }

    sqlite3_finalize(q);
    sqlite3_close(db);
    return out;
}

static int cat_print(const char *root)
{
    char *json = cat_list(root, NULL, 0);
    if(!json)
    {
        return 1;
    }

    fputs(json, stdout);
    sqlite3_free(json);
    return 0;
}

static int cat_asset(const char *root,
                     const char *kind,
                     const char *build,
                     uint64_t *size,
                     char filename[128])
{
    if(!cat_kind(kind) || !cat_id(build))
    {
        return -1;
    }

    sqlite3 *db = cat_open(root, 0, 0);
    sqlite3_stmt *q = NULL;
    int fd = -1;
    if(!db)
    {
        return -1;
    }

    if(sqlite3_prepare_v2(db, "SELECT sha256,size,filename FROM release WHERE kind=? AND build=? AND published=1", -1, &q, NULL) == SQLITE_OK)
    {
        sqlite3_bind_text(q, 1, kind, -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(q, 2, build, -1, SQLITE_TRANSIENT);
        if(sqlite3_step(q) == SQLITE_ROW)
        {
            const char *hash = (const char *)sqlite3_column_text(q, 0), *name = (const char *)sqlite3_column_text(q, 2);
            sqlite3_int64 n = sqlite3_column_int64(q, 1);
            char objects[PATH_MAX], path[PATH_MAX];
            struct stat st;
            if(cat_hash_valid(hash) && name && cat_filename(name) && n > 0 && !cat_join(objects, root, "objects") && !cat_join(path, objects, hash))
            {
                fd = open(path, O_RDONLY | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK);
                if(fd >= 0 && (fstat(fd, &st) || !S_ISREG(st.st_mode) || st.st_size != n || (st.st_mode & 0222)))
                {
                    close(fd);
                    fd = -1;
                }

                if(fd >= 0)
                {
                    *size = (uint64_t)n;
                    snprintf(filename, 128, "%s", name);
                }
            }
        }
    }

    sqlite3_finalize(q);
    sqlite3_close(db);
    return fd;
}

#endif /* IMG4_CATALOG_H */
