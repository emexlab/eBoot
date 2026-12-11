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

#ifndef IMG4_ADMIN_IDENTITY_H
#define IMG4_ADMIN_IDENTITY_H

#include <openssl/evp.h>
#include <openssl/pem.h>
#include <openssl/rand.h>
#include <time.h>

static const uint8_t admin_grant_ctx[] = "emexLabs-IMG4-Admin-Grant-v1";
static const uint8_t admin_request_ctx[] = "emexLabs-TSS-Admin-v1";
static const uint8_t admin_transport_ctx[] = "emexLabs-IMG4-TLS-Pin-v1";

static int admin_fixed(const char *dir,
                       const char *name,
                       void *out,
                       size_t len)
{
    char path[PATH_MAX];
    if(cat_join(path, dir, name))
    {
        return 1;
    }

    int fd = open(path,O_RDONLY | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK);
    struct stat st;
    if(fd < 0)
    {
        return 1;
    }

    int rc = 1;
    size_t n = 0;
    if(fstat(fd, &st) || !S_ISREG(st.st_mode) || (uint64_t)st.st_size != len)
    {
        goto done;
    }

    while(n<len)
    {
        ssize_t k = read(fd, (uint8_t*)out + n, len - n);
        if(k < 0 && errno == EINTR)
        {
            continue;
        }

        if(k<=0)
        {
            goto done;
        }
        
        n += (size_t)k;
    }

    rc = 0;

done:
    close(fd);
    return rc;
}

static int admin_save(const char *dir,
                      const char *name,
                      const void *p,
                      size_t n)
{
    char path[PATH_MAX];
    if(cat_join(path, dir, name))
    {
        return 1;
    }

    return write_file(path, p, n, 1);
}

static int admin_root(const char *folder,
                      struct cert_file *root)
{
    return read_cert(folder, "root.der", root) || !root->cert.is_ca || x509_check(&root->cert, root->cert.public_key);
}

static int admin_root_sign(const char *folder,
                           const uint8_t *ctx,
                           size_t ctxn,
                           const void *p,
                           size_t n,
                           uint8_t sig[X509_SIGNATURE_SIZE])
{
    struct cert_file root = {0};
    uint8_t sk[SECRET_KEY_SIZE] = {0}, pk[X509_KEY_SIZE];
    int rc = 1;
    if(!admin_root(folder, &root) && !read_key(folder, "root.key", sk) && !PQCP_MLDSA_NATIVE_MLDSA87_pk_from_sk(pk, sk) && !memcmp(pk, root.cert.public_key, sizeof(pk)))
    {
        rc = PQCP_MLDSA_NATIVE_MLDSA87_signature(sig, p, n, ctx, ctxn, sk) != 0;
    }

    crypto_wipe(sk, sizeof(sk));
    free(root.der);

    return rc;
}

static int admin_root_verify(const char *folder,
                             const uint8_t *ctx,
                             size_t ctxn,
                             const void *p,
                             size_t n,
                             const uint8_t sig[X509_SIGNATURE_SIZE])
{
    struct cert_file root = {0};
    int rc = 1;
    if(!admin_root(folder, &root))
    {
        rc = PQCP_MLDSA_NATIVE_MLDSA87_verify(sig, p, n, ctx, ctxn, root.cert.public_key) != 0;
    }
    free(root.der);
    return rc;
}

/* separate administrator key */
static int admin_init_identity(const char *root,
                               const char *dir)
{
    uint8_t sk[SECRET_KEY_SIZE] = {0}, pk[X509_KEY_SIZE], sig[X509_SIGNATURE_SIZE];
    int rc = 1;
    if(mkdir(dir,0700))
    {
        perror("new identity directory");
        return 1;
    }

    if(new_key(sk,pk) || admin_root_sign(root,admin_grant_ctx, sizeof(admin_grant_ctx)-1, pk, sizeof(pk), sig) || admin_save(dir, "admin.key", sk, sizeof(sk)) || admin_save(dir, "admin.pub", pk, sizeof(pk)) || admin_save(dir, "admin.sig", sig, sizeof(sig)))
    {
        goto out;
    }

    struct cert_file cert = {0};
    if(admin_root(root,&cert))
    {
        free(cert.der);
        goto out;
    }

    rc = admin_save(dir, "root.der", cert.der, cert.size);
    free(cert.der);
out:
    crypto_wipe(sk, sizeof(sk));
    if(rc)
    {
        fprintf(stderr, "admin-init failed, remove incomplete identity directory locally before retrying\n");
    }
    return rc;
}

static int admin_load_public(const char *root,
                             const char *dir,
                             uint8_t pk[X509_KEY_SIZE])
{
    uint8_t sig[X509_SIGNATURE_SIZE];
    return admin_fixed(dir, "admin.pub", pk, X509_KEY_SIZE) || admin_fixed(dir, "admin.sig", sig, sizeof(sig)) || admin_root_verify(root, admin_grant_ctx, sizeof(admin_grant_ctx)-1, pk,X509_KEY_SIZE, sig);
}

static int admin_trust(const char *root,
                       const char *store,
                       const char *dir)
{
    uint8_t pk[X509_KEY_SIZE], sig[X509_SIGNATURE_SIZE];
    if(cat_private_dir(store, 0) || admin_load_public(root, dir, pk) || admin_fixed(dir, "admin.sig", sig, sizeof(sig)))
    {
        return 1;
    }

    if(admin_save(store, "admin.pub", pk, sizeof(pk)) || admin_save(store, "admin.sig", sig, sizeof(sig)))
    {
        return 1;
    }

    return cat_sync_dir(store) != 0;
}

static int admin_audience(const char *s)
{
    return s && *s && strlen(s) <= 128 && strspn(s,"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789.:-") == strlen(s);
}

static int admin_pin_cert(const char *cert,
                          char pin[53])
{
    FILE *f = fopen(cert,"rb");
    if(!f)
    {
        return 1;
    }

    X509 *x = PEM_read_X509(f, NULL, NULL, NULL);
    fclose(f);
    if(!x)
    {
        return 1;
    }

    EVP_PKEY *p = X509_get_pubkey(x);
    unsigned char *der = NULL, d[32];
    unsigned int dn = 0;
    int n = p ? i2d_PUBKEY(p,&der) : -1;
    int rc = 1;
    if(n > 0 && EVP_Digest(der, (size_t)n, d, &dn, EVP_sha256(), NULL) == 1 && dn == 32)
    {
        memcpy(pin, "sha256//", 8);
        EVP_EncodeBlock((unsigned char*)pin + 8, d, 32);
        rc=0;
    }

    OPENSSL_free(der);
    EVP_PKEY_free(p);
    X509_free(x);
    return rc;
}

static int admin_pin_message(const char *aud,
                             const char *pin,
                             char msg[256])
{
    if(!admin_audience(aud) || strlen(pin) != 52 || strncmp(pin, "sha256//", 8))
    {
        return -1;
    }
    int n=snprintf(msg, 256, "%s\n%s\n", aud, pin);
    return n < 0 || n >= 256 ? -1 : n;
}

/* offline root authorizes the TLS server's SPKI, without using root key in TLS */
static int admin_bind_server(const char *root,
                             const char *dir,
                             const char *cert,
                             const char *aud)
{
    char pin[53], msg[256];
    uint8_t sig[X509_SIGNATURE_SIZE];
    int n;
    if(cat_private_dir(dir, 0) || admin_pin_cert(cert, pin) || (n=admin_pin_message(aud, pin, msg)) < 0 || admin_root_sign(root, admin_transport_ctx, sizeof(admin_transport_ctx)-1, msg, (size_t)n, sig))
    {
        return 1;
    }

    return admin_save(dir, "server.pin", pin, 52) || admin_save(dir, "server.sig", sig, sizeof(sig));
}

static int admin_verify_pin(const char *dir,
                            const char *aud,
                            char pin[53])
{
    char msg[256];
    uint8_t sig[X509_SIGNATURE_SIZE];
    int n;
    pin[52] = 0;
    return admin_fixed(dir, "server.pin", pin, 52) || admin_fixed(dir, "server.sig", sig, sizeof(sig)) || (n = admin_pin_message(aud, pin, msg)) < 0 || admin_root_verify(dir, admin_transport_ctx, sizeof(admin_transport_ctx)-1, msg, (size_t)n, sig);
}

#endif /* IMG4_ADMIN_IDENTITY_H */
