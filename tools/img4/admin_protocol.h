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

#ifndef IMG4_ADMIN_PROTOCOL_H
#define IMG4_ADMIN_PROTOCOL_H

#include <json-c/json.h>

#define ADMIN_CHALLENGES    256
#define ADMIN_META_MAX      2048
#define ADMIN_EMPTY         "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"

struct admin_meta {
    char action[32], build[65], hash[65];
    uint64_t size;
};

static const char *admin_upload_kind(const char *a)
{
    if(!strcmp(a, "upload"))
    {
        return "firmware";
    }
    if(!strcmp(a, "upload-ota"))
    {
        return "ota";
    }
    if(!strcmp(a, "upload-rom"))
    {
        return "rom";
    }

    return NULL;
}

static int admin_valid(const struct admin_meta *m)
{
    /* known actions =3 */
    const char *actions[] = {
        "upload",
        "upload-ota",
        "upload-rom",
        "enable",
        "disable",
        "list",
        "list-all",
        "publish-firmware",
        "publish-ota",
        "publish-rom",
        "unpublish-firmware",
        "unpublish-ota",
        "unpublish-rom"
    };

    int known=0;
    for(size_t i = 0; i < sizeof(actions) / sizeof(actions[0]); i++)
    if(!strcmp(m->action, actions[i]))
    {
        known=1;
    }

    return known && cat_id(m->build) && cat_hash_valid(m->hash) && m->size <= CAT_MAX_ASSET && ((strcmp(m->action, "list") && strcmp(m->action, "list-all")) || !strcmp(m->build, "_")) && (admin_upload_kind(m->action) ? m->size > 0 : (!m->size && !strcmp(m->hash,ADMIN_EMPTY)));
}

static struct json_object *admin_json_parse(const char *s,
                                            size_t n)
{
    if(!s || !n || n > INT_MAX || memchr(s, 0, n))
    {
        return NULL;
    }

    struct json_tokener *t = json_tokener_new_ex(16);
    if(!t)
    {
        return NULL;
    }

    json_tokener_set_flags(t, JSON_TOKENER_STRICT);
    struct json_object *o = json_tokener_parse_ex(t, s, (int)n);
    size_t end = json_tokener_get_parse_end(t);
    while(end < n && strchr(" \r\n\t", s[end]))
    {
        end++;
    }

    if(json_tokener_get_error(t) != json_tokener_success || end != n)
    {
        if(o)
        {
            json_object_put(o);
        }
        o=NULL;
    }
    json_tokener_free(t);

    return o;
}

static int admin_json_string(struct json_object *o,
                             const char *name,
                             char *out,
                             size_t cap)
{
    struct json_object *v = NULL;
    if(!json_object_object_get_ex(o, name, &v) || !json_object_is_type(v, json_type_string))
    {
        return 1;
    }
    const char *s = json_object_get_string(v);
    size_t n = (size_t)json_object_get_string_len(v);

    if(n >= cap || strlen(s) != n)
    {
        return 1;
    }

    memcpy(out, s, n + 1);
    return 0;
}

static int admin_parse_meta(const char *s,
                            size_t n,
                            struct admin_meta *m)
{
    struct json_object *o = admin_json_parse(s, n), *size = NULL;
    int rc = 1;
    if(!o || !json_object_is_type(o, json_type_object) || json_object_object_length(o) != 4 || admin_json_string(o,"action", m->action, sizeof(m->action)) || admin_json_string(o, "build", m->build, sizeof(m->build)) || admin_json_string(o, "sha256", m->hash,sizeof(m->hash)) || !json_object_object_get_ex(o, "size", &size) || !json_object_is_type(size, json_type_int) || json_object_get_int64(size) < 0)
    {
        goto done;
    }

    m->size = (uint64_t)json_object_get_int64(size);
    rc = !admin_valid(m);
done:
    if(o)
    {
        json_object_put(o);
    }
    return rc;
}

static int admin_message(const struct admin_meta *m,
                         const char *nonce,
                         int64_t expiry,
                         const char *aud,
                         char msg[1024])
{
    if(!admin_valid(m) || !cat_hash_valid(nonce) || !admin_audience(aud) || expiry <= 0)
    {
        return -1;
    }

    int n = snprintf(msg, 1024, "emexLabs-TSS-Admin-v1\n%s\n%s\n%lld\n%s\n%s\n%llu\n%s\n", aud, nonce, (long long)expiry, m->action, m->build, (unsigned long long)m->size, m->hash);
    return n < 0 || n >= 1024 ? -1 : n;
}

static void admin_hex(const unsigned char d[32],
                      char out[65])
{
    for(int i = 0; i < 32; i++)
    {
        snprintf(out+2*i,3,"%02x",d[i]);
    }
}

static int admin_signature_decode(const char *s,
                                  uint8_t sig[X509_SIGNATURE_SIZE])
{
    enum {
        B64_LEN = 4 * ((X509_SIGNATURE_SIZE+2) / 3)
    };

    unsigned char tmp[B64_LEN], canonical[B64_LEN + 1];
    if(!s || strlen(s) != B64_LEN)
    {
        return 1;
    }

    int n = EVP_DecodeBlock(tmp, (const unsigned char*)s, B64_LEN);
    if(n<0)
    {
        return 1;
    }

    if(s[B64_LEN - 1] == '=')
    {
        n--;
    }
    if(s[B64_LEN - 2] == '=')
    {
        n--;
    }

    if(n != X509_SIGNATURE_SIZE)
    {
        return 1;
    }

    EVP_EncodeBlock(canonical, tmp, n);
    if(strcmp((char*)canonical, s))
    {
        return 1;
    }

    memcpy(sig, tmp, X509_SIGNATURE_SIZE);
    return 0;
}

/* owned by the single MHD polling thread. */
struct admin_challenge {
    struct admin_meta meta;
    char nonce[65];
    int64_t expiry;
};

struct admin_state {
    uint8_t pk[X509_KEY_SIZE];
    const char *audience;
    struct admin_challenge challenges[ADMIN_CHALLENGES];
};

static int admin_consume(struct admin_state *state,
                         const char *nonce,
                         const char *b64,
                         uint64_t size,
                         struct admin_meta *out)
{
    uint8_t sig[X509_SIGNATURE_SIZE];
    char msg[1024];
    if(!cat_hash_valid(nonce) || admin_signature_decode(b64, sig))
    {
        return 1;
    }

    int64_t now = (int64_t)time(NULL);
    if(now <= 0)
    {
        return 1;
    }

    for(size_t i = 0; i < ADMIN_CHALLENGES; i++)
    {
        struct admin_challenge *a = &state->challenges[i];
        if(a->expiry <= now || strcmp(a->nonce, nonce))
        {
            continue;
        }

        int n = admin_message(&a->meta, a->nonce, a->expiry, state->audience,msg);
        if(a->meta.size != size|| n < 0 || PQCP_MLDSA_NATIVE_MLDSA87_verify(sig, (const uint8_t*)msg, (size_t)n, admin_request_ctx, sizeof(admin_request_ctx)-1, state->pk))
        {
            return 1;
        }
    
        if(a->expiry <= (int64_t)time(NULL))
        {
            return 1;
        }

        *out = a->meta;
        memset(a, 0, sizeof(*a));

        return 0;
    }

    return 1;
}

#endif /* IMG4_ADMIN_PROTOCOL_H */
