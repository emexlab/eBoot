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

#ifndef IMG4_ADMIN_SERVER_H
#define IMG4_ADMIN_SERVER_H

#include <strings.h>

struct admin_request {
    int is_admin;
    int challenge;
    int fd;
    char path[PATH_MAX];
    size_t meta_len;
    char body[ADMIN_META_MAX];
    struct admin_meta meta;
    uint64_t received;
    EVP_MD_CTX *digest;
    int failed;
};

static void admin_request_free(struct admin_request *r)
{
    if(!r)
    {
        return;
    }

    if(r->fd>=0)
    {
        close(r->fd);
    }

    if(r->path[0])
    {
        unlink(r->path);
    }

    EVP_MD_CTX_free(r->digest);
    free(r);
}

struct admin_header_counts {
    unsigned length, transfer, nonce, signature;
};

static enum MHD_Result admin_count_header(void *cls,
                                          enum MHD_ValueKind,
                                          const char *key,
                                          const char *)
{
    struct admin_header_counts *h = cls;
    if(!key)
    {
        return MHD_YES;
    }

    if(!strcasecmp(key, "Content-Length"))
    {
        h->length++;
    }
    else if(!strcasecmp(key, "Transfer-Encoding"))
    {
        h->transfer++;
    }
    else if(!strcasecmp(key, "X-TSS-Nonce"))
    {
        h->nonce++;
    }
    else if(!strcasecmp(key, "X-TSS-Signature"))
    {
        h->signature++;
    }

    return MHD_YES;
}

static int admin_content_length(struct MHD_Connection *c,
                                uint64_t *n)
{
    struct admin_header_counts h = {0};
    MHD_get_connection_values(c, MHD_HEADER_KIND, admin_count_header, &h);
    if(h.length != 1 || h.transfer)
    {
        return 1;
    }

    const char *s = MHD_lookup_connection_value(c, MHD_HEADER_KIND, "Content-Length");
    if(!s || !*s || strlen(s) > 20 || strspn(s, "0123456789") != strlen(s) || MHD_lookup_connection_value(c, MHD_HEADER_KIND, "Transfer-Encoding"))
    {
        return 1;
    }

    errno=0;
    char *e=NULL;
    unsigned long long v = strtoull(s, &e, 10);
    if(errno || *e || v > CAT_MAX_ASSET)
    {
        return 1;
    }

    *n = (uint64_t)v;
    return 0;
}

static enum MHD_Result admin_challenge_reply(struct admin_state *state,
                                             struct MHD_Connection *c,
                                             struct admin_request *r)
{
    struct admin_meta m = {0};
    if(r->failed || r->received != r->meta_len || admin_parse_meta(r->body, r->meta_len, &m))
    {
        return wire_error(c, 400, "invalid metadata");
    }

    int64_t now = (int64_t)time(NULL);
    if(now <= 0)
    {
        return wire_error(c, 500, "clock unavailable");
    }

    size_t i;
    for(i = 0; i < ADMIN_CHALLENGES; i++)
    {
        if(state->challenges[i].expiry<=now)
        {
            break;
        }
    }

    if(i == ADMIN_CHALLENGES)
    {
        return wire_error(c, 429, "too many challenges");
    }

    struct admin_challenge *a = &state->challenges[i];
    unsigned char b[32];
    if(RAND_bytes(b, sizeof(b)) != 1)
    {
        return wire_error(c, 500, "random source unavailable");
    }

    a->meta = m;
    admin_hex(b, a->nonce);
    a->expiry = now + 120;

    struct json_object *o = json_object_new_object();
    json_object_object_add(o, "nonce", json_object_new_string(a->nonce));
    json_object_object_add(o, "expiry", json_object_new_int64(a->expiry));
    json_object_object_add(o, "audience", json_object_new_string(state->audience));

    return wire_reply(c, 200, o);
}

static int admin_auth(struct admin_state *state,
                      struct MHD_Connection *c,
                      struct admin_request *r,
                      uint64_t size)
{
    struct admin_header_counts h = {0};
    MHD_get_connection_values(c, MHD_HEADER_KIND, admin_count_header, &h);
    if(h.nonce != 1 || h.signature != 1)
    {
        return 1;
    }

    const char *nonce = MHD_lookup_connection_value(c, MHD_HEADER_KIND, "X-TSS-Nonce");
    const char *b64 = MHD_lookup_connection_value(c, MHD_HEADER_KIND, "X-TSS-Signature");

    return admin_consume(state, nonce,b64,size, &r->meta);
}

static int admin_legacy_publish(const char *root,
                                const char *build)
{
    sqlite3 *db = cat_open(root, 0, 1);
    sqlite3_stmt *q = NULL;
    int rc = 1;
    if(!db)
    {
        return 1;
    }

    if(sqlite3_prepare_v2(db, "UPDATE release SET published=1 WHERE kind='firmware' AND build=? AND NOT EXISTS(SELECT 1 FROM policy WHERE build=? AND enabled=1)", -1, &q, NULL) == SQLITE_OK)
    {
        sqlite3_bind_text(q, 1, build, -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(q, 2, build, -1, SQLITE_TRANSIENT);
        if(sqlite3_step(q) == SQLITE_DONE && sqlite3_changes(db) == 1)
        {
            rc = 0;
        }
    }

    sqlite3_finalize(q);
    sqlite3_close(db);
    return rc;
}

static struct json_object *admin_legacy_list(const char *root)
{
    sqlite3 *db = cat_open(root, 0, 0);
    sqlite3_stmt *q = NULL;
    struct json_object *o = NULL, *rows = NULL;
    int step, count = 0;
    if(!db)
    {
        return NULL;
    }

    if(sqlite3_prepare_v2(db, "SELECT build,sha256,published,COALESCE(enabled,0) FROM release LEFT JOIN policy USING(build) WHERE kind='firmware' ORDER BY build LIMIT 10001", -1, &q, NULL) != SQLITE_OK)
    {
        goto fail;
    }

    o = json_object_new_object();
    rows = json_object_new_array();
    json_object_object_add(o, "builds", rows);

    while((step = sqlite3_step(q)) == SQLITE_ROW)
    {
        if(++count > 10000)
        {
            goto fail;
        }

        const char *b = (const char*)sqlite3_column_text(q, 0), *h = (const char*)sqlite3_column_text(q, 1);
        int enabled = sqlite3_column_int(q, 3) && sqlite3_column_int(q, 2);
        struct json_object *w = wire_row(root, "firmware", b, h, enabled), *r = json_object_new_object();
        json_object_object_add(r, "build", json_object_new_string(b));
        json_object_object_add(r, "signed", json_object_new_boolean(enabled));
        json_object_object_add(r, "available", json_object_new_boolean(w != NULL));
        json_object_object_add(r, "filename", w ? json_object_new_string(wire_s(w, "filename")) : NULL);
        if(w)
        {
            json_object_put(w);
        }
        
        json_object_array_add(rows, r);
    }

    if(step != SQLITE_DONE)
    {
        goto fail;
    }

    sqlite3_finalize(q);
    sqlite3_close(db);
    
    return o;
fail:
    if(o)
    {
        json_object_put(o);
    }

    sqlite3_finalize(q);
    sqlite3_close(db);
    return NULL;
}

static enum MHD_Result admin_execute(struct tss_server *s,
                                     struct MHD_Connection *c,
                                     struct admin_request *r)
{
    struct admin_meta *m = &r->meta;
    const char *a = m->action, *b = m->build, *kind = admin_upload_kind(a);
    struct json_object *o = NULL;
    if(!admin_valid(m) || r->failed || r->received != m->size)
    {
        return wire_error(c, 400, "truncated upload or write failure");
    }

    if(kind)
    {
        unsigned char digest[32];
        unsigned int n = 0;
        char hash[65];
        if(!r->digest || EVP_DigestFinal_ex(r->digest, digest, &n) != 1 || n != 32)
        {
            return wire_error(c,500, "digest failed");
        }

        admin_hex(digest, hash);
        if(strcmp(hash, m->hash))
        {
            return wire_error(c, 400, "digest mismatch");
        }

        if(fsync(r->fd))
        {
            return wire_error(c, 500, "storage failure");
        }

        if(close(r->fd))
        {
            r->fd = -1;
            return wire_error(c, 500, "storage failure");
        }

        r->fd=-1;
        if(wire_validate_upload(r->path, kind, b))
        {
            return wire_error(c, 400, "invalid release metadata");
        }

        if(cat_import(s->database,kind, b, r->path, tss_catalog_measure))
        {
            return wire_error(c, 409, "invalid artifact or build already exists");
        }

        if(!strcmp(kind, "firmware"))
        {
            if(admin_legacy_publish(s->database, b))
            {
                return wire_error(c, 409, "imported unpublished, signing policy already enabled or publication failed");
            }

            o = wire_row(s->database, kind, b, hash, 0);

            if(!o)
            {
                return wire_error(c, 500, "imported, metadata unavailable");
            }

            struct json_object *out = json_object_new_object();
            json_object_object_add(out, "build", json_object_new_string(b));
            json_object_object_add(out, "signed", json_object_new_boolean(0));
            json_object_object_add(out, "filename", json_object_new_string(wire_s(o, "filename")));
            json_object_object_add(out, "url", json_object_new_string(wire_s(o, "url")));
            json_object_put(o);

            o=out;
        }
        else
        {
            o = json_object_new_object();
            json_object_object_add(o, "build", json_object_new_string(b));
            json_object_object_add(o, "kind", json_object_new_string(kind));
            json_object_object_add(o, "published", json_object_new_boolean(0));
            json_object_object_add(o, "signed", json_object_new_boolean(0));
        }
    }
    else if(!strcmp(a, "list"))
    {
        o = admin_legacy_list(s->database);
        if(!o)
        {
            return wire_error(c, 503, "unavailable");
        }
    }
    else if(!strcmp(a, "list-all"))
    {
        char *json = cat_list(s->database, NULL, 0);
        if(!json)
        {
            return wire_error(c, 503, "unavailable");
        }

        enum MHD_Result rc = tss_reply(c, 200, "application/json", json, strlen(json));
        sqlite3_free(json);
        return rc;
    }
    else if(!strcmp(a, "enable") || !strcmp(a, "disable"))
    {
        int enable = !strcmp(a, "enable");
        if(cat_enable(s->database, b, enable))
        {
            return wire_error(c, 400, "operation rejected");
        }
        o = json_object_new_object();
        json_object_object_add(o, "build", json_object_new_string(b));
        json_object_object_add(o, "signed", json_object_new_boolean(enable));
    }
    else
    {
        int pub = !strncmp(a, "publish-", 8);
        kind = a + (pub ? 8: 10);
        if(cat_publish(s->database, kind, b, pub))
        {
            return wire_error(c, 400, "operation rejected");
        }

        o = json_object_new_object();
        json_object_object_add(o, "build", json_object_new_string(b));
        json_object_object_add(o, "kind", json_object_new_string(kind));
        json_object_object_add(o, "published", json_object_new_boolean(pub));
    }

    fprintf(stderr, "IMG4 admin: action=%s build=%s success\n", a, b);
    return wire_reply(c, 200, o);
}

static enum MHD_Result admin_http(struct tss_server *s,
                                  struct MHD_Connection *c,
                                  const char *url,
                                  const char *method,
                                  const char *data,
                                  size_t *n,
                                  void **cls)
{
    /* no management endpoint on the plaintext server */
    if(!s->admin || strcmp(method, "POST") || (strcmp(url, "/admin/v1/challenge") && strcmp(url, "/admin/v1/execute")))
    {
        return wire_error(c, 404, "unknown endpoint");
    }

    struct admin_request *r = *cls;
    if(!r)
    {
        uint64_t length = 0;
        if(admin_content_length(c, &length))
        {
            return wire_error(c, 400, "Content-Length required");
        }

        int challenge = !strcmp(url, "/admin/v1/challenge");
        if(challenge && length > ADMIN_META_MAX)
        {
            return wire_error(c, 413, "metadata too large");
        }

        r=calloc(1, sizeof(*r));
        if(!r)
        {
            return MHD_NO;
        }

        r->is_admin = 1;
        r->fd = -1;
        r->challenge = challenge;
        r->meta_len = (size_t)(challenge ? length : 0);
        *cls = r;

        if(!challenge)
        {
            if(admin_auth(s->admin, c, r, length))
            {
                return wire_error(c, 401, "invalid or expired credentials");
            }

            if(length)
            {
                char dir[PATH_MAX];
                if(cat_join(dir, s->database, "objects") || cat_join(r->path,dir, ".upload-XXXXXX"))
                {
                    r->path[0] = 0;
                    return wire_error(c, 500, "storage failure");
                }

                r->fd = mkstemp(r->path);
                if(r->fd < 0)
                {
                    r->path[0] = 0;
                    return wire_error(c, 500, "storage failure");
                }

                r->digest = EVP_MD_CTX_new();
                if(!r->digest || EVP_DigestInit_ex(r->digest, EVP_sha256(), NULL) != 1)
                {
                    return wire_error(c, 500, "storage failure");
                }
            }
        }

        return MHD_YES;
    }

    if(*n)
    {
        uint64_t limit = r->challenge ? r->meta_len : r->meta.size;
        if((uint64_t) *n > limit-r->received)
        {
            r->failed=1;
        }

        if(!r->failed)
        {
            if(r->challenge)
            {
                memcpy(r->body + r->received,data, *n);
            }
            else if(r->fd < 0|| cat_write(r->fd, (const unsigned char*)data, *n)|| EVP_DigestUpdate(r->digest, data, *n) != 1)
            {
                r->failed=1;
            }
        }

        if(!r->failed)
        {
            r->received += *n;
        }

        *n = 0;
        return MHD_YES;
    }

    return r->challenge ? admin_challenge_reply(s->admin, c, r) : admin_execute(s, c, r);
}

#endif /* IMG4_ADMIN_SERVER_H */
