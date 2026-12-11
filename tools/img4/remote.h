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

#ifndef IMG4_REMOTE_H
#define IMG4_REMOTE_H

#include <curl/curl.h>

struct remote_reply {
    char *p;
    size_t n;
};

static size_t remote_receive(char *p,
                             size_t a,
                             size_t b,
                             void *arg)
{
    struct remote_reply *r = arg;
    if(a && b > SIZE_MAX / a)
    {
        return 0;
    }

    size_t n = a * b;
    if(n > 8 * 1024 * 1024 - r->n)
    {
        return 0;
    }

    char *next = realloc(r->p, r->n + n + 1);
    if(!next)
    {
        return 0;
    }

    r->p = next;
    memcpy(next + r->n, p, n);
    r->n += n;
    next[r->n] = 0;
    return n;
}

static int remote_origin(const char *url)
{
    if(strncmp(url, "https://", 8) || !url[8] || strlen(url) > 1024)
    {
        return 0;
    }

    const char *p = url + 8;
    return strspn(p, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789.:-[]") == strlen(p);
}

static int remote_post(const char *base,
                       const char *path,
                       const char *pin,
                       const char *ca,
                       const void *body,
                       size_t n,
                       FILE *file,
                       uint64_t size,
                       const char *nonce,
                       const char *sig,
                       struct remote_reply *r)
{
    char url[1200], nh[128], sh[7000];
    struct curl_slist *headers = NULL;
    CURL *c = NULL;
    int rc = 1;

    if(!remote_origin(base))
    {
        return 1;
    }

    snprintf(url, sizeof(url), "%s%s", base, path);
    c = curl_easy_init();
    if(!c)
    {
        goto done;
    }

#define HADD(x) do { \
    struct curl_slist *h = curl_slist_append(headers, x); \
    if(!h) \
    { \
        goto done; \
    } \
    headers = h; \
} while(0)

    HADD(nonce ? "Content-Type: application/octet-stream" : "Content-Type: application/json");
    if(nonce)
    {
        snprintf(nh, sizeof(nh), "X-TSS-Nonce: %s", nonce);
        snprintf(sh, sizeof(sh), "X-TSS-Signature: %s", sig);
        HADD(nh);
        HADD(sh);
    }

#define RSET(o, v) do { \
    if(curl_easy_setopt(c, o, v) != CURLE_OK) \
    { \
        goto done; \
    } \
} while(0)

    RSET(CURLOPT_URL, url);
    RSET(CURLOPT_POST, 1L);
    RSET(CURLOPT_HTTPHEADER, headers);
    RSET(CURLOPT_FOLLOWLOCATION, 0L);
    RSET(CURLOPT_SSL_VERIFYPEER, 1L);
    RSET(CURLOPT_SSL_VERIFYHOST, 2L);
    RSET(CURLOPT_SSLVERSION, (long)CURL_SSLVERSION_TLSv1_3);
    RSET(CURLOPT_PINNEDPUBLICKEY, pin);
    if(ca && *ca)
    {
        RSET(CURLOPT_CAINFO, ca);
    }

    RSET(CURLOPT_CONNECTTIMEOUT, 15L);
    RSET(CURLOPT_TIMEOUT, 1800L);
    RSET(CURLOPT_NOSIGNAL, 1L);
    RSET(CURLOPT_LOW_SPEED_LIMIT, 1024L);
    RSET(CURLOPT_LOW_SPEED_TIME, 60L);
    RSET(CURLOPT_WRITEFUNCTION, remote_receive);
    RSET(CURLOPT_WRITEDATA, r);
#if LIBCURL_VERSION_NUM >= 0x075500
    RSET(CURLOPT_PROTOCOLS_STR, "https");
#else
    RSET(CURLOPT_PROTOCOLS, (long)CURLPROTO_HTTPS);
#endif
    if(file)
    {
        RSET(CURLOPT_READDATA, file);
        RSET(CURLOPT_POSTFIELDSIZE_LARGE, (curl_off_t)size);
    }
    else
    {
        RSET(CURLOPT_POSTFIELDS, body ? body : "");
        RSET(CURLOPT_POSTFIELDSIZE_LARGE, (curl_off_t)n);
    }

    CURLcode code = curl_easy_perform(c);
    long status = 0;
    curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &status);
    if(code != CURLE_OK || status != 200)
    {
        fprintf(stderr, "remote: HTTP %ld, %s\n", status, curl_easy_strerror(code));
        if(r->p)
        {
            fprintf(stderr, "%.*s\n", (int)(r->n > 1024 ? 1024 : r->n), r->p);
        }

        goto done;
    }

    rc = 0;

#undef RSET
#undef HADD

done:
    if(c)
    {
        curl_easy_cleanup(c);
    }

    curl_slist_free_all(headers);
    return rc;
}

static int remote_hash(FILE *f,
                       struct admin_meta *m)
{
    struct stat st;
    unsigned char buf[128 * 1024], digest[32];
    unsigned int dn = 0;
    size_t n;
    int rc = 1;
    EVP_MD_CTX *ctx = EVP_MD_CTX_new();

    if(!ctx || fstat(fileno(f), &st) || !S_ISREG(st.st_mode) || st.st_size <= 0 || (uint64_t)st.st_size > CAT_MAX_ASSET || EVP_DigestInit_ex(ctx, EVP_sha256(), NULL) != 1)
    {
        goto out;
    }

    m->size = 0;
    while((n = fread(buf, 1, sizeof(buf), f)))
    {
        if(n > CAT_MAX_ASSET - m->size || EVP_DigestUpdate(ctx, buf, n) != 1)
        {
            goto out;
        }

        m->size += n;
    }

    if(ferror(f) || m->size != (uint64_t)st.st_size || EVP_DigestFinal_ex(ctx, digest, &dn) != 1 || dn != 32 || fseeko(f, 0, SEEK_SET))
    {
        goto out;
    }

    admin_hex(digest, m->hash);
    rc = 0;

out:
    EVP_MD_CTX_free(ctx);
    return rc;
}

/* img4 remote <https-origin> <audience> <identity> <action> <build> [file] */
static int remote_run(int argc,
                      char **argv)
{
    if(argc < 4 || argc > 6)
    {
        return 2;
    }

    const char *url = argv[0], *aud = argv[1], *dir = argv[2], *action = argv[3];
    struct admin_meta m = {0};
    char pin[53], msg[1024], nonce[65], returned[129];
    uint8_t pk[X509_KEY_SIZE], derived[X509_KEY_SIZE], sk[SECRET_KEY_SIZE] = {0}, sig[X509_SIGNATURE_SIZE];
    unsigned char b64[4 * ((X509_SIGNATURE_SIZE + 2) / 3) + 1];
    struct remote_reply r = {0};
    struct json_object *meta = NULL, *challenge = NULL, *exp = NULL;
    FILE *f = NULL;
    int rc = 1, initialized = 0;

    if(!remote_origin(url) || !admin_audience(aud) || cat_private_dir(dir, 0) || admin_verify_pin(dir, aud, pin) || admin_load_public(dir, dir, pk))
    {
        fprintf(stderr, "remote: invalid identity or root-authorized TLS pin\n");
        goto done;
    }

    if(strlen(action) >= sizeof(m.action))
    {
        goto done;
    }

    strcpy(m.action, action);
    if(!strcmp(action, "list") || !strcmp(action, "list-all"))
    {
        if(argc != 4)
        {
            goto done;
        }

        strcpy(m.build, "_");
    }
    else
    {
        if(argc < 5 || !cat_id(argv[4]))
        {
            goto done;
        }

        strcpy(m.build, argv[4]);
    }

    if(admin_upload_kind(action))
    {
        if(argc != 6)
        {
            goto done;
        }

        int fd = open(argv[5], O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC);
        if(fd < 0)
        {
            goto done;
        }

        f = fdopen(fd, "rb");
        if(!f)
        {
            close(fd);
            goto done;
        }

        if(remote_hash(f, &m))
        {
            goto done;
        }
    }
    else
    {
        if(argc > 5)
        {
            goto done;
        }

        strcpy(m.hash, ADMIN_EMPTY);
    }

    if(!admin_valid(&m) || read_key(dir, "admin.key", sk) || PQCP_MLDSA_NATIVE_MLDSA87_pk_from_sk(derived, sk) || memcmp(derived, pk, sizeof(pk)))
    {
        goto done;
    }

    if(curl_global_init(CURL_GLOBAL_DEFAULT) != CURLE_OK)
    {
        goto done;
    }

    initialized = 1;
    meta = json_object_new_object();
    json_object_object_add(meta, "action", json_object_new_string(m.action));
    json_object_object_add(meta, "build", json_object_new_string(m.build));
    json_object_object_add(meta, "size", json_object_new_int64((int64_t)m.size));
    json_object_object_add(meta, "sha256", json_object_new_string(m.hash));

    const char *json = json_object_to_json_string_ext(meta, JSON_C_TO_STRING_PLAIN), *ca = getenv("IMG4_CA_FILE");
    if(remote_post(url, "/admin/v1/challenge", pin, ca, json, strlen(json), NULL, 0, NULL, NULL, &r))
    {
        goto done;
    }

    challenge = admin_json_parse(r.p, r.n);
    if(!challenge || !json_object_is_type(challenge, json_type_object) || admin_json_string(challenge, "nonce", nonce, sizeof(nonce)) || admin_json_string(challenge, "audience", returned, sizeof(returned)) || strcmp(aud, returned) || !json_object_object_get_ex(challenge, "expiry", &exp) || !json_object_is_type(exp, json_type_int))
    {
        goto done;
    }

    int64_t expiry = json_object_get_int64(exp), now = (int64_t)time(NULL);
    if(now <= 0 || expiry <= now || expiry > now + 180)
    {
        goto done;
    }

    int n = admin_message(&m, nonce, expiry, aud, msg);
    if(n < 0 || PQCP_MLDSA_NATIVE_MLDSA87_signature(sig, (const uint8_t *)msg, (size_t)n, admin_request_ctx, sizeof(admin_request_ctx) - 1, sk))
    {
        goto done;
    }

    crypto_wipe(sk, sizeof(sk));
    EVP_EncodeBlock(b64, sig, sizeof(sig));
    free(r.p);
    r = (struct remote_reply){0};

    if(remote_post(url, "/admin/v1/execute", pin, ca, NULL, 0, f, m.size, nonce, (const char *)b64, &r))
    {
        goto done;
    }

    if(r.p)
    {
        puts(r.p);
    }

    rc = 0;

done:
    if(rc)
    {
        fprintf(stderr, "remote operation failed\n");
    }

    crypto_wipe(sk, sizeof(sk));
    if(meta)
    {
        json_object_put(meta);
    }

    if(challenge)
    {
        json_object_put(challenge);
    }

    free(r.p);
    if(f)
    {
        fclose(f);
    }

    if(initialized)
    {
        curl_global_cleanup();
    }

    return rc;
}

#endif /* IMG4_REMOTE_H */
