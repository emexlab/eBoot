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

#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#ifdef __APPLE__
#include <sys/random.h>
#endif /* __APPLE__ */

#include <mldsa_native.h>
#include <src/fips202/fips202.h>
#include <libimg4pq/img4.h>
#include <libimg4pq/der.h>

#define SECRET_KEY_SIZE MLDSA87_SECRETKEYBYTES

struct buf {
    uint8_t *p;
    size_t n;
    size_t cap;
};

static void put(struct buf *b,
                const void *data,
                size_t n)
{
    if(b->n + n > b->cap)
    {
        size_t cap = b->cap ? b->cap : 256;
        while(cap < b->n + n)
        {
            cap *= 2;
        }
        b->p = realloc(b->p, cap);
        if(b->p == NULL)
        {
            fprintf(stderr, "img4: out of memory\n");
            exit(1);
        }
        b->cap = cap;
    }
    memcpy(b->p + b->n, data, n);
    b->n += n;
}

static void put_byte(struct buf *b,
                     uint8_t byte)
{
    put(b, &byte, 1);
}

static void tlv(struct buf *out,
                int cls,
                int constructed,
                uint32_t tag,
                const void *content,
                size_t length)
{
    uint8_t first = (uint8_t)(cls << 6) | (uint8_t)(constructed << 5);
    if(tag < 0x1F)
    {
        put_byte(out, first | (uint8_t)tag);
    }
    else
    {
        uint8_t digits[5];
        int n = 0;
        do
        {
            digits[n++] = tag & 0x7F;
            tag >>= 7;
        } while(tag != 0);
        put_byte(out, first | 0x1F);
        while(n-- > 0)
        {
            put_byte(out, digits[n] | (n > 0 ? 0x80 : 0));
        }
    }

    if(length < 0x80)
    {
        put_byte(out, (uint8_t)length);
    }
    else
    {
        uint8_t digits[8];
        int n = 0;
        for(size_t l = length; l != 0; l >>= 8)
        {
            digits[n++] = (uint8_t)l;
        }
        put_byte(out, 0x80 | (uint8_t)n);
        while(n-- > 0)
        {
            put_byte(out, digits[n]);
        }
    }
    put(out, content, length);
}

static void wrap(struct buf *out,
                 int cls,
                 int constructed,
                 uint32_t tag,
                 struct buf *content)
{
    tlv(out, cls, constructed, tag, content->p, content->n);
    free(content->p);
    *content = (struct buf){ 0 };
}

static void sequence(struct buf *out,
                     struct buf *content)
{
    wrap(out, DER_UNIVERSAL, 1, DER_SEQUENCE, content);
}

static void integer(struct buf *out,
                    uint64_t value)
{
    uint8_t bytes[9];
    int n = 0;
    do
    {
        bytes[8 - n++] = (uint8_t)value;
        value >>= 8;
    } while(value != 0);
    if(bytes[9 - n] & 0x80)
    {
        bytes[8 - n++] = 0;
    }
    tlv(out, DER_UNIVERSAL, 0, DER_INTEGER, bytes + 9 - n, (size_t)n);
}

static void boolean(struct buf *out,
                    int value)
{
    uint8_t byte = value ? 0xFF : 0x00;
    tlv(out, DER_UNIVERSAL, 0, DER_BOOLEAN, &byte, 1);
}

static void ia5(struct buf *out,
                const char *text)
{
    tlv(out, DER_UNIVERSAL, 0, DER_IA5_STRING, text, strlen(text));
}

static int compare_encodings(const void *a,
                             const void *b)
{
    const struct buf *x = a;
    const struct buf *y = b;
    size_t n = x->n < y->n ? x->n : y->n;
    int c = memcmp(x->p, y->p, n);
    return c != 0 ? c : (x->n > y->n) - (x->n < y->n);
}

static void set(struct buf *out,
                struct buf *elements,
                int count)
{
    struct buf content = { 0 };
    qsort(elements, (size_t)count, sizeof(*elements), compare_encodings);
    for(int i = 0; i < count; i++)
    {
        put(&content, elements[i].p, elements[i].n);
        free(elements[i].p);
        elements[i] = (struct buf){ 0 };
    }
    wrap(out, DER_UNIVERSAL, 1, DER_SET, &content);
}

static void property(struct buf *out,
                     const char *name,
                     struct buf *value)
{
    struct buf seq = { 0 }, body = { 0 };
    ia5(&body, name);
    put(&body, value->p, value->n);
    free(value->p);
    *value = (struct buf){ 0 };
    sequence(&seq, &body);
    wrap(out, DER_PRIVATE, 1, IMG4_FOURCC(name), &seq);
}

static void property_integer(struct buf *out,
                             const char *name,
                             uint64_t number)
{
    struct buf value = { 0 };
    integer(&value, number);
    property(out, name, &value);
}

static void property_bool(struct buf *out,
                          const char *name,
                          int flag)
{
    struct buf value = { 0 };
    boolean(&value, flag);
    property(out, name, &value);
}

static void property_bytes(struct buf *out,
                           const char *name,
                           const uint8_t *bytes,
                           size_t size)
{
    struct buf value = { 0 };
    tlv(&value, DER_UNIVERSAL, 0, DER_OCTET_STRING, bytes, size);
    property(out, name, &value);
}

static int fail(const char *what,
                const char *path)
{
    fprintf(stderr, "img4: %s %s (%s)\n", what, path, strerror(errno));
    return 1;
}

static uint8_t *read_file(const char *path,
                          size_t *size)
{
    FILE *f = fopen(path, "rb");
    if(f == NULL)
    {
        return NULL;
    }
    struct buf b = { 0 };
    uint8_t chunk[65536];
    size_t n;
    while((n = fread(chunk, 1, sizeof(chunk), f)) > 0)
    {
        put(&b, chunk, n);
    }
    int error = ferror(f);
    fclose(f);
    if(error)
    {
        free(b.p);
        return NULL;
    }
    *size = b.n;
    return b.p != NULL ? b.p : malloc(1);
}

static int write_file(const char *path,
                      const void *data,
                      size_t size,
                      int secret)
{
    int fd = secret ? open(path, O_WRONLY | O_CREAT | O_EXCL, 0600) : open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if(fd < 0)
    {
        return fail("cannot create", path);
    }

    const uint8_t *p = data;
    size_t remaining = size;

    while(remaining > 0)
    {
        size_t chunk = remaining > (1UL << 20) ? (1UL << 20) : remaining;
        ssize_t written = write(fd, p, chunk);
        if(written < 0 && errno == EINTR)
        {
            continue;
        }

        if(written <= 0)
        {
            int saved_errno = written == 0 ? EIO : errno;
            close(fd);
            unlink(path);
            errno = saved_errno;
            return fail("cannot write", path);
        }

        p += written;
        remaining -= (size_t)written;
    }

    if(close(fd) != 0)
    {
        int saved_errno = errno;
        unlink(path);
        errno = saved_errno;
        return fail("cannot write", path);
    }

    return 0;
}

static void path_in(char *out,
                    size_t size,
                    const char *folder,
                    const char *name)
{
    snprintf(out, size, "%s/%s", folder, name);
}

static int read_key(const char *folder,
                    const char *name,
                    uint8_t key[SECRET_KEY_SIZE])
{
    char path[4096];
    size_t size;
    path_in(path, sizeof(path), folder, name);
    uint8_t *data = read_file(path, &size);
    if(data == NULL)
    {
        return fail("cannot read", path);
    }
    if(size != SECRET_KEY_SIZE)
    {
        crypto_wipe(data, size);
        free(data);
        fprintf(stderr, "img4: %s is not a key made by img4 init\n", path);
        return 1;
    }
    memcpy(key, data, SECRET_KEY_SIZE);
    crypto_wipe(data, size);
    free(data);
    return 0;
}

struct cert_file {
    uint8_t *der;
    size_t size;
    struct x509 cert;
};

static int read_cert(const char *folder,
                     const char *name,
                     struct cert_file *c)
{
    char path[4096];
    path_in(path, sizeof(path), folder, name);
    c->der = read_file(path, &c->size);
    if(c->der == NULL)
    {
        return fail("cannot read", path);
    }
    if(x509_parse(c->der, c->size, &c->cert) != 0)
    {
        fprintf(stderr, "img4: %s is not a certificate img4 can use\n", path);
        return 1;
    }
    return 0;
}

static const uint8_t mldsa87_algorithm[] = {
    0x06, 0x09,
    0x60, 0x86, 0x48, 0x01, 0x65,
    0x03, 0x04, 0x03, 0x13
};

static void algorithm(struct buf *out)
{
    tlv(out, DER_UNIVERSAL, 1, DER_SEQUENCE, mldsa87_algorithm, sizeof(mldsa87_algorithm));
}

static void name(struct buf *out,
                 const char *common_name)
{
    static const uint8_t oid_o[] = { 0x55, 0x04, 0x0A };
    static const uint8_t oid_cn[] = { 0x55, 0x04, 0x03 };
    struct buf rdns = { 0 }, attribute = { 0 }, rdn = { 0 };

    tlv(&attribute, DER_UNIVERSAL, 0, DER_OID, oid_o, sizeof(oid_o));
    tlv(&attribute, DER_UNIVERSAL, 0, 12, "emexLabs", 8);
    sequence(&rdn, &attribute);
    wrap(&rdns, DER_UNIVERSAL, 1, DER_SET, &rdn);

    tlv(&attribute, DER_UNIVERSAL, 0, DER_OID, oid_cn, sizeof(oid_cn));
    tlv(&attribute, DER_UNIVERSAL, 0, 12, common_name, strlen(common_name));
    sequence(&rdn, &attribute);
    wrap(&rdns, DER_UNIVERSAL, 1, DER_SET, &rdn);

    sequence(out, &rdns);
}

static void extension(struct buf *out,
                      const uint8_t *oid,
                      size_t oid_size,
                      struct buf *value)
{
    struct buf ext = { 0 };
    tlv(&ext, DER_UNIVERSAL, 0, DER_OID, oid, oid_size);
    boolean(&ext, 1);
    wrap(&ext, DER_UNIVERSAL, 0, DER_OCTET_STRING, value);
    sequence(out, &ext);
}

static void make_certificate(struct buf *out,
                             const char *issuer,
                             const char *subject,
                             const uint8_t public_key[X509_KEY_SIZE],
                             int ca,
                             int path_length,
                             int usage,
                             const uint8_t issuer_secret[SECRET_KEY_SIZE])
{
    static const uint8_t oid_basic_constraints[] = { 0x55, 0x1D, 0x13 };
    static const uint8_t oid_key_usage[] = { 0x55, 0x1D, 0x0F };
    struct buf tbs = { 0 }, field = { 0 }, value = { 0 }, exts = { 0 }, cert = { 0 };

    /* version v3 */
    integer(&field, 2);
    wrap(&tbs, DER_CONTEXT, 1, 0, &field);

    /* a random positive serial number */
    uint8_t serial[8];
    if(getentropy(serial, sizeof(serial)) != 0)
    {
        fprintf(stderr, "img4: no randomness\n");
        exit(1);
    }
    serial[0] = (serial[0] & 0x7F) | 0x40;
    tlv(&tbs, DER_UNIVERSAL, 0, DER_INTEGER, serial, sizeof(serial));

    algorithm(&tbs);
    name(&tbs, issuer);

    /* valid from 2026 on, with no end (RFC 5280 4.1.2.5) */
    tlv(&field, DER_UNIVERSAL, 0, 23, "260101000000Z", 13);
    tlv(&field, DER_UNIVERSAL, 0, 24, "99991231235959Z", 15);
    sequence(&tbs, &field);

    name(&tbs, subject);

    /* subjectPublicKeyInfo */
    uint8_t key_bits[X509_KEY_SIZE + 1] = { 0 };
    memcpy(key_bits + 1, public_key, X509_KEY_SIZE);
    algorithm(&field);
    tlv(&field, DER_UNIVERSAL, 0, DER_BIT_STRING, key_bits, sizeof(key_bits));
    sequence(&tbs, &field);

    /* basicConstraints, critical */
    if(ca)
    {
        boolean(&field, 1);
        if(path_length >= 0)
        {
            integer(&field, (uint64_t)path_length);
        }
    }
    sequence(&value, &field);
    extension(&exts, oid_basic_constraints, sizeof(oid_basic_constraints), &value);

    /* keyUsage, critical */
    uint8_t usage_bits[3] = { 0 };
    int highest = 0;
    for(int bit = 0; bit < 16; bit++)
    {
        if(usage & (1 << bit))
        {
            usage_bits[1 + bit / 8] |= 0x80 >> (bit % 8);
            highest = bit;
        }
    }
    usage_bits[0] = (uint8_t)(7 - highest % 8);
    tlv(&value, DER_UNIVERSAL, 0, DER_BIT_STRING, usage_bits, (size_t)(2 + highest / 8));
    extension(&exts, oid_key_usage, sizeof(oid_key_usage), &value);

    sequence(&field, &exts);
    wrap(&tbs, DER_CONTEXT, 1, 3, &field);

    struct buf tbs_element = { 0 };
    sequence(&tbs_element, &tbs);

    uint8_t signature[X509_SIGNATURE_SIZE + 1] = { 0 };
    if(PQCP_MLDSA_NATIVE_MLDSA87_signature( signature + 1, tbs_element.p, tbs_element.n, NULL, 0, issuer_secret) != 0)
    {
        fprintf(stderr, "img4: certificate signing failed\n");
        exit(1);
    }

    put(&cert, tbs_element.p, tbs_element.n);
    free(tbs_element.p);
    algorithm(&cert);
    tlv(&cert, DER_UNIVERSAL, 0, DER_BIT_STRING, signature, sizeof(signature));
    sequence(out, &cert);
}

static int new_key(uint8_t secret[SECRET_KEY_SIZE],
                   uint8_t public_key[X509_KEY_SIZE])
{
    if(PQCP_MLDSA_NATIVE_MLDSA87_keypair(public_key, secret) != 0)
    {
        fprintf(stderr, "img4: ML-DSA-87 key generation failed\n");
        return 1;
    }
    return 0;
}

static int init(const char *folder)
{
    static const char *files[] = { "root.key", "root.der", "ca.key", "ca.der", "signing.key", "signing.der" };
    char path[4096];
    struct stat st;

    if(mkdir(folder, 0700) != 0 && errno != EEXIST)
    {
        return fail("cannot create", folder);
    }
    for(size_t i = 0; i < sizeof(files) / sizeof(files[0]); i++)
    {
        path_in(path, sizeof(path), folder, files[i]);
        if(stat(path, &st) == 0)
        {
            fprintf(stderr, "img4: %s exists already, img4 init does not replace keys\n", path);
            return 1;
        }
    }

    uint8_t root_secret[SECRET_KEY_SIZE];
    uint8_t root_public[X509_KEY_SIZE];
    uint8_t ca_secret[SECRET_KEY_SIZE];
    uint8_t ca_public[X509_KEY_SIZE];
    uint8_t signing_secret[SECRET_KEY_SIZE];
    uint8_t signing_public[X509_KEY_SIZE];
    if(new_key(root_secret, root_public) || new_key(ca_secret, ca_public) || new_key(signing_secret, signing_public))
    {
        return 1;
    }

    struct buf root = { 0 }, ca = { 0 }, signing = { 0 };
    make_certificate(&root, "emexLabs Root CA", "emexLabs Root CA", root_public, 1, -1, X509_KEY_CERT_SIGN | (1 << 6), root_secret);
    make_certificate(&ca, "emexLabs Root CA", "emexLabs Secure Boot CA", ca_public, 1, 0, X509_KEY_CERT_SIGN, root_secret);
    make_certificate(&signing, "emexLabs Secure Boot CA", "emexLabs Secure Boot Signing", signing_public, 0, -1, X509_DIGITAL_SIGNATURE, ca_secret);

    int result = 0;
    path_in(path, sizeof(path), folder, "root.key");
    result |= write_file(path, root_secret, SECRET_KEY_SIZE, 1);
    path_in(path, sizeof(path), folder, "ca.key");
    result |= write_file(path, ca_secret, SECRET_KEY_SIZE, 1);
    path_in(path, sizeof(path), folder, "signing.key");
    result |= write_file(path, signing_secret, SECRET_KEY_SIZE, 1);
    path_in(path, sizeof(path), folder, "root.der");
    result |= write_file(path, root.p, root.n, 0);
    path_in(path, sizeof(path), folder, "ca.der");
    result |= write_file(path, ca.p, ca.n, 0);
    path_in(path, sizeof(path), folder, "signing.der");
    result |= write_file(path, signing.p, signing.n, 0);

    crypto_wipe(root_secret, sizeof(root_secret));
    crypto_wipe(ca_secret, sizeof(ca_secret));
    crypto_wipe(signing_secret, sizeof(signing_secret));
    free(root.p);
    free(ca.p);
    free(signing.p);

    if(result == 0)
    {
        printf("made the Image4 chain in %s (keep root.key and ca.key offline)\n", folder);
    }

    return result;
}

static void bytes_out(FILE *f,
                      const uint8_t *bytes,
                      size_t size)
{
    for(size_t i = 0; i < size; i++)
    {
        fprintf(f, "%s0x%02x,%s", i % 12 == 0 ? "    " : " ", bytes[i], i % 12 == 11 || i == size - 1 ? "\n" : "");
    }
}

static int rom(const char *folder,
               const char *header)
{
    struct cert_file root;
    if(read_cert(folder, "root.der", &root) != 0)
    {
        return 1;
    }
    if(x509_check(&root.cert, root.cert.public_key) != 0 || !root.cert.is_ca)
    {
        fprintf(stderr, "img4: %s/root.der is not a self-signed CA certificate\n", folder);
        return 1;
    }

    FILE *h = fopen(header, "w");
    if(h == NULL)
    {
        return fail("cannot create", header);
    }
    fprintf(h,
            "/*\n"
            " * img4_root.h - the root of the BootROM's Image4 chain\n"
            " *\n"
            " * Made by img4 rom from root.der. Only a chain this key signed can sign\n"
            " * what the BootROM boots.\n"
            " */\n"
            "\n"
            "#ifndef IMG4_ROOT_H\n"
            "#define IMG4_ROOT_H\n"
            "\n"
            "#include <libimg4pq/img4.h>\n"
            "#include <libimg4pq/der.h>\n"
            "\n"
            "/* ML-DSA-87 */\n"
            "static const uint8_t img4_root_public_key[2592] = {\n");
    bytes_out(h, root.cert.public_key, X509_KEY_SIZE);
    fprintf(h,
            "};\n"
            "\n"
            "/* its certificate's subject, the issuer of the first certificate of a chain */\n"
            "static const uint8_t img4_root_subject[%zu] = {\n", root.cert.subject_size);
    bytes_out(h, root.cert.subject, root.cert.subject_size);
    fprintf(h,
            "};\n"
            "\n"
            "/* (position independent code, as eBoot, sets a struct img4_root up from the arrays itself) */\n"
            "#define IMG4_ROM_ROOT { img4_root_public_key, img4_root_subject, sizeof(img4_root_subject) }\n"
            "\n"
            "#ifndef __PIE__\n"
            "static const struct img4_root img4_rom_root = IMG4_ROM_ROOT;\n"
            "#endif\n"
            "\n"
            "#endif /* IMG4_ROOT_H */\n");
    free(root.der);
    if(fclose(h) != 0)
    {
        return fail("cannot write", header);
    }
    return 0;
}

static int valid_type(const char *type)
{
    if(strlen(type) != 4)
    {
        return 0;
    }
    for(int i = 0; i < 4; i++)
    {
        if(type[i] < 0x21 || type[i] > 0x7E)
        {
            return 0;
        }
    }
    return 1;
}

static int verify_with(const char *folder,
                       const char *type,
                       const struct img4_device *device,
                       const uint8_t *file,
                       size_t size,
                       struct img4_image *image)
{
    struct cert_file root;
    if(read_cert(folder, "root.der", &root) != 0)
    {
        return 1;
    }
    struct img4_root key = { root.cert.public_key, root.cert.subject, root.cert.subject_size };
    int result = img4_verify(file, size, type, &key, device, image, false);
    free(root.der);
    return result;
}

/* shared IM4M tooling */
#define IMG4_TOOL_MAX_COMPONENTS 128

struct manifest_component {
    char type[5];
    uint8_t digest[IMG4_DIGEST_SIZE];
};

static int bundle_type_valid(const char *type)
{
    return valid_type(type) && strcmp(type, "MANP") != 0 && strcmp(type, "MANB") != 0;
}

static int make_im4p(const char *type,
                     const char *description,
                     const char *path,
                     const struct img4_kbag *kbags,
                     int kbag_count,
                     struct buf *im4p)
{
    if(!bundle_type_valid(type))
    {
        fprintf(stderr, "img4: invalid component type '%s'\n", type);
        return 1;
    }

    size_t size;
    uint8_t *payload = read_file(path, &size);
    if(payload == NULL)
    {
        return fail("cannot read", path);
    }

    struct buf fields = { 0 };
    ia5(&fields, "IM4P");
    ia5(&fields, type);
    ia5(&fields, description);
    tlv(&fields, DER_UNIVERSAL, 0, DER_OCTET_STRING, payload, size);
    free(payload);

    if(kbag_count > 0)
    {
        struct buf list = { 0 }, seq = { 0 };
        for(int i = 0; i < kbag_count; i++)
        {
            struct buf entry = { 0 };
            integer(&entry, kbags[i].type);
            tlv(&entry, DER_UNIVERSAL, 0, DER_OCTET_STRING, kbags[i].iv, kbags[i].iv_size);
            tlv(&entry, DER_UNIVERSAL, 0, DER_OCTET_STRING, kbags[i].key, kbags[i].key_size);
            sequence(&list, &entry);
        }
        sequence(&seq, &list);
        tlv(&fields, DER_UNIVERSAL, 0, DER_OCTET_STRING, seq.p, seq.n);
        free(seq.p);
    }
    sequence(im4p, &fields);
    return 0;
}

static int pack(const char *type,
                const char *description,
                const char *in,
                const char *out,
                const struct img4_kbag *kbags,
                int kbag_count)
{
    struct buf im4p = { 0 };
    int result = make_im4p(type, description, in, kbags, kbag_count, &im4p);
    if(result == 0)
    {
        result = write_file(out, im4p.p, im4p.n, 0);
    }
    free(im4p.p);
    return result;
}

static int measure_im4p(const struct buf *im4p,
                       struct manifest_component *component)
{
    struct der outer, e;
    struct der_list fields;
    if(der_read(im4p->p, im4p->n, &outer) != 0 || outer.element_size != im4p->n || outer.cls != DER_UNIVERSAL || !outer.constructed || outer.tag != DER_SEQUENCE)
    {
        return 1;
    }

    der_open(&outer, &fields);
    if(der_expect(&fields, DER_UNIVERSAL, 0, DER_IA5_STRING, &e) != 0 || !der_is(&e, "IM4P", 4) || der_expect(&fields, DER_UNIVERSAL, 0, DER_IA5_STRING, &e) != 0 || e.length != 4)
    {
        return 1;
    }

    memcpy(component->type, e.content, 4);
    component->type[4] = '\0';
    if(!bundle_type_valid(component->type))
    {
        return 1;
    }

    if(der_expect(&fields, DER_UNIVERSAL, 0, DER_IA5_STRING, &e) != 0 || der_expect(&fields, DER_UNIVERSAL, 0, DER_OCTET_STRING, &e) != 0)
    {
        return 1;
    }

    /* the existing firmware verifier checks the optional keybag contents */
    if(!der_end(&fields) && (der_expect(&fields, DER_UNIVERSAL, 0, DER_OCTET_STRING, &e) != 0 || !der_end(&fields)))
    {
        return 1;
    }

    mld_shake256(component->digest, sizeof(component->digest), im4p->p, im4p->n);
    return 0;
}

static int make_im4m(const char *folder,
                     const struct img4_device *device,
                     const struct manifest_component *components,
                     int count,
                     struct buf *im4m)
{
    if(count < 1 || count > IMG4_TOOL_MAX_COMPONENTS)
    {
        fprintf(stderr, "img4: expected 1 to %d components\n", IMG4_TOOL_MAX_COMPONENTS);
        return 1;
    }
    for(int i = 0; i < count; i++)
    {
        if(!bundle_type_valid(components[i].type))
        {
            return 1;
        }
        for(int j = 0; j < i; j++)
        {
            if(strcmp(components[i].type, components[j].type) == 0)
            {
                fprintf(stderr, "img4: duplicate component type '%s'\n", components[i].type);
                return 1;
            }
        }
    }

    int result = 1;
    uint8_t secret[SECRET_KEY_SIZE] = { 0 };
    struct cert_file ca = { 0 }, signing = { 0 };
    struct buf body = { 0 }, fields = { 0 }, chain = { 0 };
    struct buf *entries = NULL;
    uint8_t public_key[X509_KEY_SIZE];
    uint8_t signature[X509_SIGNATURE_SIZE];

    if(read_key(folder, "signing.key", secret) != 0 || read_cert(folder, "ca.der", &ca) != 0 || read_cert(folder, "signing.der", &signing) != 0)
    {
        goto done;
    }
    if(PQCP_MLDSA_NATIVE_MLDSA87_pk_from_sk(public_key, secret) != 0 || memcmp(public_key, signing.cert.public_key, X509_KEY_SIZE) != 0)
    {
        fprintf(stderr, "img4: signing.key does not match signing.der\n");
        goto done;
    }

    entries = calloc((size_t)count + 1, sizeof(*entries));
    if(entries == NULL)
    {
        fprintf(stderr, "img4: out of memory\n");
        goto done;
    }

    struct buf props[8] = { 0 }, manp = { 0 };
    property_integer(&props[0], "CHIP", device->chip);
    property_integer(&props[1], "BORD", device->board);
    property_integer(&props[2], "ECID", device->ecid);
    property_bytes(&props[3], "BNCH", device->nonce_hash, IMG4_NONCE_HASH_SIZE);
    property_integer(&props[4], "CEPO", device->epoch);
    property_bool(&props[5], "CPRO", 1);
    property_bool(&props[6], "CSEC", 1);
    property_integer(&props[7], "SDOM", 1);
    set(&manp, props, 8);
    property(&entries[0], "MANP", &manp);

    for(int i = 0; i < count; i++)
    {
        struct buf image = { 0 };
        property_bytes(&props[0], "DGST", components[i].digest, IMG4_DIGEST_SIZE);
        property_bool(&props[1], "EPRO", 1);
        property_bool(&props[2], "ESEC", 1);
        set(&image, props, 3);
        property(&entries[i + 1], components[i].type, &image);
    }

    struct buf manb_set = { 0 }, manb[1] = { 0 };
    set(&manb_set, entries, count + 1);
    property(&manb[0], "MANB", &manb_set);
    set(&body, manb, 1);

    if(PQCP_MLDSA_NATIVE_MLDSA87_signature(signature, body.p, body.n, NULL, 0, secret) != 0)
    {
        fprintf(stderr, "img4: manifest signing failed\n");
        goto done;
    }

    put(&chain, ca.der, ca.size);
    put(&chain, signing.der, signing.size);
    ia5(&fields, "IM4M");
    integer(&fields, 0);
    put(&fields, body.p, body.n);
    tlv(&fields, DER_UNIVERSAL, 0, DER_OCTET_STRING, signature, sizeof(signature));
    wrap(&fields, DER_UNIVERSAL, 1, DER_SEQUENCE, &chain);
    sequence(im4m, &fields);
    result = 0;

done:
    crypto_wipe(secret, sizeof(secret));
    free(ca.der);
    free(signing.der);
    free(entries);
    free(body.p);
    free(fields.p);
    free(chain.p);
    return result;
}

static void make_img4(const struct buf *im4p,
                      const struct buf *im4m,
                      struct buf *img4)
{
    struct buf fields = { 0 };
    ia5(&fields, "IMG4");
    put(&fields, im4p->p, im4p->n);
    tlv(&fields, DER_CONTEXT, 1, 0, im4m->p, im4m->n);
    sequence(img4, &fields);
}

/* authenticate with the existing firmware verifier */
static int check_bundle_image(const char *folder,
                              const struct img4_device *device,
                              const struct buf *im4p,
                              const struct buf *im4m,
                              const char *type,
                              struct buf *img4)
{
    make_img4(im4p, im4m, img4);
    struct img4_image image;
    int result = verify_with(folder, type, device, img4->p, img4->n, &image);
    if(result != IMG4_OK)
    {
        fprintf(stderr, "img4: %.4s: %s\n", type, result > 0 ? "cannot be checked" : img4_error(result));
        return 1;
    }
    return 0;
}

static int load_im4p(const char *path,
                     struct buf *im4p,
                     struct manifest_component *component)
{
    im4p->p = read_file(path, &im4p->n);
    if(im4p->p == NULL)
    {
        return fail("cannot read", path);
    }
    if(measure_im4p(im4p, component) != 0)
    {
        fprintf(stderr, "img4: invalid IM4P: %s\n", path);
        free(im4p->p);
        *im4p = (struct buf){ 0 };
        return 1;
    }
    return 0;
}

static int manifest(const char *folder,
                    const char *out,
                    int count,
                    char *const *paths,
                    const struct img4_device *device)
{
    if(count < 1 || count > IMG4_TOOL_MAX_COMPONENTS)
    {
        fprintf(stderr, "img4: expected 1 to %d components\n", IMG4_TOOL_MAX_COMPONENTS);
        return 1;
    }
    struct manifest_component components[IMG4_TOOL_MAX_COMPONENTS] = { 0 };
    struct buf im4m = { 0 };
    int result = 1;

    for(int i = 0; i < count; i++)
    {
        struct buf im4p = { 0 };
        if(load_im4p(paths[i], &im4p, &components[i]) != 0)
        {
            goto done;
        }
        free(im4p.p);
    }
    if(make_im4m(folder, device, components, count, &im4m) != 0)
    {
        goto done;
    }

    /* verify every resulting container before writing the shared manifest */
    for(int i = 0; i < count; i++)
    {
        struct buf im4p = { 0 }, img4 = { 0 };
        struct manifest_component current;
        if(load_im4p(paths[i], &im4p, &current) != 0)
        {
            goto done;
        }
        int rc = strcmp(current.type, components[i].type) != 0 || memcmp(current.digest, components[i].digest, IMG4_DIGEST_SIZE) != 0;
        if(rc)
        {
            fprintf(stderr, "img4: input changed during manifest generation: %s\n", paths[i]);
        }
        else
        {
            rc = check_bundle_image(folder, device, &im4p, &im4m, current.type, &img4);
        }
        free(im4p.p);
        free(img4.p);
        if(rc != 0)
        {
            goto done;
        }
    }
    result = write_file(out, im4m.p, im4m.n, 0);

done:
    free(im4m.p);
    return result;
}

static int stitch(const char *folder,
                  const char *payload_path,
                  const char *manifest_path,
                  const char *out,
                  const struct img4_device *device)
{
    struct buf im4p = { 0 }, im4m = { 0 }, img4 = { 0 };
    struct manifest_component component;
    int result = 1;
    if(load_im4p(payload_path, &im4p, &component) != 0)
    {
        goto done;
    }
    im4m.p = read_file(manifest_path, &im4m.n);
    if(im4m.p == NULL)
    {
        fail("cannot read", manifest_path);
        goto done;
    }
    if(check_bundle_image(folder, device, &im4p, &im4m, component.type, &img4) != 0)
    {
        goto done;
    }
    result = write_file(out, img4.p, img4.n, 0);

done:
    free(im4p.p);
    free(im4m.p);
    free(img4.p);
    return result;
}

/* backward compatible standalone signing */
static int sign(const char *folder,
                const char *type,
                const char *description,
                const char *in,
                const char *out,
                const struct img4_device *device,
                const struct img4_kbag *kbags,
                int kbag_count)
{
    struct buf im4p = { 0 }, im4m = { 0 }, img4 = { 0 };
    struct manifest_component component;
    int result = 1;
    if(make_im4p(type, description, in, kbags, kbag_count, &im4p) != 0 || measure_im4p(&im4p, &component) != 0 ||
       make_im4m(folder, device, &component, 1, &im4m) != 0 || check_bundle_image(folder, device, &im4p, &im4m, component.type, &img4) != 0)
    {
        goto done;
    }
    result = write_file(out, img4.p, img4.n, 0);

done:
    free(im4p.p);
    free(im4m.p);
    free(img4.p);
    return result;
}

static int verify(const char *folder,
                  const char *type,
                  const char *path,
                  const struct img4_device *device)
{
    size_t size;
    uint8_t *file = read_file(path, &size);
    if(file == NULL)
    {
        return fail("cannot read", path);
    }

    struct img4_image image;
    int result = verify_with(folder, type, device, file, size, &image);
    if(result > 0)
    {
        free(file);
        return 1;
    }
    if(result != IMG4_OK)
    {
        fprintf(stderr, "img4: %s %s\n", path, img4_error(result));
        free(file);
        return 1;
    }
    printf("%s is valid: %.4s '%.*s', %zu bytes", path, type, (int)image.description_size, (const char *)image.description, image.size);
    if(image.kbag_count > 0)
    {
        printf(", %d kbag(s)", image.kbag_count);
    }
    printf("\n");
    for(int i = 0; i < image.kbag_count; i++)
    {
        printf("  kbag[%d]: type=%llu iv=", i, (unsigned long long)image.kbags[i].type);
        for(size_t j = 0; j < image.kbags[i].iv_size; j++)
        {
            printf("%02x", image.kbags[i].iv[j]);
        }
        printf(" key=");
        for(size_t j = 0; j < image.kbags[i].key_size; j++)
        {
            printf("%02x", image.kbags[i].key[j]);
        }
        printf("\n");
    }
    free(file);
    return 0;
}

static int parse_ecid(const char *s,
                      uint64_t *out)
{
    if(s == NULL || *s == '\0')
    {
        return -1;
    }
    char *end = NULL;
    errno = 0;
    unsigned long long v = strtoull(s, &end, 0);
    if(errno != 0 || *end != '\0')
    {
        return -1;
    }
    *out = (uint64_t)v;
    return 0;
}

static int hex_nibble(char c)
{
    if(c >= '0' && c <= '9')
    {
        return c - '0';
    }
    if(c >= 'a' && c <= 'f')
    {
        return c - 'a' + 10;
    }
    if(c >= 'A' && c <= 'F')
    {
        return c - 'A' + 10;
    }
    return -1;
}

static int parse_hex(const char *s,
                     size_t len,
                     uint8_t *out,
                     size_t max_size,
                     size_t *out_size)
{
    if(len == 0 || (len % 2) != 0 || (len / 2) > max_size)
    {
        return -1;
    }
    for(size_t i = 0; i < len; i += 2)
    {
        int hi = hex_nibble(s[i]);
        int lo = hex_nibble(s[i + 1]);
        if(hi < 0 || lo < 0)
        {
            return -1;
        }
        out[i / 2] = (uint8_t)((hi << 4) | lo);
    }
    *out_size = len / 2;
    return 0;
}

static int parse_u64(const char *s,
                     uint64_t *out)
{
    if(s == NULL || *s == '\0')
    {
        return -1;
    }
    char *end = NULL;
    errno = 0;
    unsigned long long v = strtoull(s, &end, 0);
    if(errno != 0 || *end != '\0')
    {
        return -1;
    }
    *out = (uint64_t)v;
    return 0;
}

static int parse_kbag_arg(const char *s,
                          struct img4_kbag *out)
{
    if(s == NULL)
    {
        return -1;
    }
    const char *c1 = strchr(s, ':');
    if(c1 == NULL || c1 == s)
    {
        return -1;
    }
    const char *c2 = strchr(c1 + 1, ':');
    if(c2 == NULL || c2 == c1 + 1 || c2[1] == '\0')
    {
        return -1;
    }

    size_t type_len = (size_t)(c1 - s);
    if(type_len == 4 && strncmp(s, "prod", 4) == 0)
    {
        out->type = IMG4_KBAG_PROD;
    }
    else if(type_len == 3 && strncmp(s, "dev", 3) == 0)
    {
        out->type = IMG4_KBAG_DEV;
    }
    else
    {
        char type_buf[32];
        if(type_len >= sizeof(type_buf))
        {
            return -1;
        }
        memcpy(type_buf, s, type_len);
        type_buf[type_len] = '\0';
        if(parse_ecid(type_buf, &out->type) != 0)
        {
            return -1;
        }
    }

    size_t iv_len = (size_t)(c2 - (c1 + 1));
    size_t key_len = strlen(c2 + 1);
    if(parse_hex(c1 + 1, iv_len, out->iv, sizeof(out->iv), &out->iv_size) != 0 ||
       parse_hex(c2 + 1, key_len, out->key, sizeof(out->key), &out->key_size) != 0)
    {
        return -1;
    }
    return 0;
}


static int admin_signature(const char *folder,
                           const char *message_path,
                           const char *signature_path,
                           int sign_message)
{
    static const uint8_t context[] = "emexLabs-TSS-Admin-v1";
    struct cert_file cert = {0};
    uint8_t secret[SECRET_KEY_SIZE] = {0};
    uint8_t public_key[X509_KEY_SIZE];
    uint8_t signature[X509_SIGNATURE_SIZE];
    uint8_t *message = NULL, *input = NULL;
    size_t n = 0, input_size = 0;
    int rc = 1;
    struct stat st;
    if(stat(message_path, &st) || st.st_size <= 0 || st.st_size > 1024)
    {
        goto done;
    }
    message = read_file(message_path, &n);
    if(!message || !n || n > 1024 || read_cert(folder, "signing.der", &cert))
    {
        goto done;
    }
    if(sign_message)
    {
        if(read_key(folder, "signing.key", secret) || PQCP_MLDSA_NATIVE_MLDSA87_pk_from_sk(public_key, secret) || memcmp(public_key, cert.cert.public_key, sizeof(public_key)))
        {
            goto done;
        }
        if(PQCP_MLDSA_NATIVE_MLDSA87_signature(signature, message, n, context, sizeof(context)-1, secret))
        {
            goto done;
        }
        rc = write_file(signature_path, signature, sizeof(signature), 1);
    }
    else
    {
        if(stat(signature_path, &st) || st.st_size != sizeof(signature))
        {
            goto done;
        }
        input = read_file(signature_path, &input_size);
        if(input && input_size == sizeof(signature) && !PQCP_MLDSA_NATIVE_MLDSA87_verify(input, message, n, context, sizeof(context)-1, cert.cert.public_key))
        {
            rc = 0;
        }
    }
done:
    crypto_wipe(secret, sizeof(secret));
    free(cert.der);
    free(message);
    free(input);
    return rc;
}

#include "tss.h"
#include "remote.h"
#include "epsw.h"
#include "ota.h"

int main(int argc, char **argv)
{
    struct img4_device device = img4_this_device;
    struct img4_kbag kbags[IMG4_MAX_KBAGS] = { 0 };
    int kbag_count = 0;
    int argi = 1;

    uint64_t board = IMG4_BOARD;
    uint64_t chip = IMG4_CHIP;

    while(argi < argc && strncmp(argv[argi], "--", 2) == 0)
    {
        if(strcmp(argv[argi], "--board") == 0)
        {
            if(argi + 1 >= argc || parse_u64(argv[argi + 1], &board) != 0 || board > UINT16_MAX)
            {
                fprintf(stderr, "img4: invalid board '%s'\n", argi + 1 < argc ? argv[argi + 1] : "");
                return 2;
            }
            argi += 2;
        }
        else if(strcmp(argv[argi], "--chip") == 0)
        {
            if(argi + 1 >= argc || parse_u64(argv[argi + 1], &chip) != 0 || chip > UINT16_MAX)
            {
                fprintf(stderr, "img4: invalid chip '%s'\n", argi + 1 < argc ? argv[argi + 1] : "");
                return 2;
            }
            argi += 2;
        }
        else if(strcmp(argv[argi], "--ecid") == 0)
        {
            if(argi + 1 >= argc || parse_ecid(argv[argi + 1], &device.ecid) != 0)
            {
                fprintf(stderr, "img4: invalid ecid '%s'\n", argi + 1 < argc ? argv[argi + 1] : "");
                return 2;
            }
            argi += 2;
        }
        else if(strcmp(argv[argi], "--nonce") == 0)
        {
            uint8_t nonce[32];
            size_t nonce_size = 0;
            if(argi + 1 >= argc || parse_hex(argv[argi + 1], strlen(argv[argi + 1]), nonce, sizeof(nonce), &nonce_size) != 0 || nonce_size != sizeof(nonce))
            {
                fprintf(stderr, "img4: invalid ApNonce\n");
                return 2;
            }

            mld_shake256(device.nonce_hash, sizeof(device.nonce_hash), nonce, nonce_size);
            argi += 2;
        }
        else if(strcmp(argv[argi], "--kbag") == 0)
        {
            if(kbag_count >= IMG4_MAX_KBAGS)
            {
                fprintf(stderr, "img4: at most %d keybags are supported\n", IMG4_MAX_KBAGS);
                return 2;
            }
            if(argi + 1 >= argc || parse_kbag_arg(argv[argi + 1], &kbags[kbag_count]) != 0)
            {
                fprintf(stderr, "img4: invalid kbag '%s'\n", argi + 1 < argc ? argv[argi + 1] : "");
                return 2;
            }
            kbag_count++;
            argi += 2;
        }
        else
        {
            break;
        }
    }

    device.board = (uint16_t)board;
    device.chip = (uint16_t)chip;

    int rem = argc - argi;
    int result = 2;
    if(rem == 2 && strcmp(argv[argi], "init") == 0 && kbag_count == 0)
    {
        result = init(argv[argi + 1]);
    }
    else if(rem == 3 && strcmp(argv[argi], "rom") == 0 && kbag_count == 0)
    {
        result = rom(argv[argi + 1], argv[argi + 2]);
    }
    else if(rem == 5 && strcmp(argv[argi], "pack") == 0)
    {
        result = pack(argv[argi + 1], argv[argi + 2], argv[argi + 3], argv[argi + 4], kbags, kbag_count);
    }
    else if(rem >= 4 && strcmp(argv[argi], "manifest") == 0 && kbag_count == 0)
    {
        result = manifest(argv[argi + 1], argv[argi + 2], rem - 3, &argv[argi + 3], &device);
    }
    else if(rem == 5 && strcmp(argv[argi], "stitch") == 0 && kbag_count == 0)
    {
        result = stitch(argv[argi + 1], argv[argi + 2], argv[argi + 3], argv[argi + 4], &device);
    }
    else if(rem == 6 && strcmp(argv[argi], "sign") == 0)
    {
        result = sign(argv[argi + 1], argv[argi + 2], argv[argi + 3], argv[argi + 4], argv[argi + 5], &device, kbags, kbag_count);
    }
    else if(rem == 4 && strcmp(argv[argi], "verify") == 0 && kbag_count == 0)
    {
        result = verify(argv[argi + 1], argv[argi + 2], argv[argi + 3], &device);
    }
    else if(rem == 4 && !strcmp(argv[argi], "admin-sign"))
    {
        result = admin_signature(argv[argi + 1], argv[argi + 2], argv[argi + 3], 1);
    }
    else if(rem == 4 && !strcmp(argv[argi], "admin-verify"))
    {
        result = admin_signature(argv[argi + 1], argv[argi + 2], argv[argi + 3], 0);
    }
    else if(rem == 4 && strcmp(argv[argi], "register") == 0)
    {
        result = tss_register(argv[argi + 1], argv[argi + 2], argv[argi + 3]);
    }
    else if(rem == 3 && strcmp(argv[argi], "enable") == 0)
    {
        result = tss_set_enabled(argv[argi + 1], argv[argi + 2], 1);
    }
    else if(rem == 3 && strcmp(argv[argi], "disable") == 0)
    {
        result = tss_set_enabled(argv[argi + 1], argv[argi + 2], 0);
    }
    else if(rem == 4 && strcmp(argv[argi], "serve") == 0)
    {
        result = tss_serve(argv[argi + 1], argv[argi + 2], argv[argi + 3], 0);
    }
    else if(rem == 3 && !strcmp(argv[argi],"admin-init"))
    {
        result=admin_init_identity(argv[argi+1],argv[argi+2]);
    }
    else if(rem == 4 && !strcmp(argv[argi],"admin-trust"))
    {
        result=admin_trust(argv[argi+1],argv[argi+2],argv[argi+3]);
    }
    else if(rem == 5 && !strcmp(argv[argi],"admin-bind-server"))
    {
        result=admin_bind_server(argv[argi+1],argv[argi+2],argv[argi+3],argv[argi+4]);
    }
    else if(rem == 8 && !strcmp(argv[argi],"serve-secure"))
    {
        result=tss_serve_ex(argv[argi+1],argv[argi+2],argv[argi+3],1,argv[argi+4],argv[argi+5],argv[argi+6],argv[argi+7]);
    }
    else if(rem >= 5 && !strcmp(argv[argi],"remote"))
    {
        result=remote_run(rem-1,argv+argi+1);
    }
    else if(rem == 2 && !strcmp(argv[argi], "release-init"))
    {
        result = cat_init(argv[argi+1]);
    }
    else if(rem == 5 && !strcmp(argv[argi], "release-import"))
    {
        result = cat_import(argv[argi+1], argv[argi+2], argv[argi+3], argv[argi+4], tss_catalog_measure);
    }
    else if(rem == 4 && (!strcmp(argv[argi], "release-publish") || !strcmp(argv[argi], "release-unpublish")))
    {
        result = cat_publish(argv[argi+1], argv[argi+2], argv[argi+3], !strcmp(argv[argi], "release-publish"));
    }
    else if(rem == 3 && (!strcmp(argv[argi], "release-enable") || !strcmp(argv[argi], "release-disable")))
    {
        result = cat_enable(argv[argi+1], argv[argi+2], !strcmp(argv[argi], "release-enable"));
    }
    else if(rem == 2 && !strcmp(argv[argi], "release-list"))
    {
        result = cat_print(argv[argi+1]);
    }
    else if(rem == 4 && !strcmp(argv[argi], "serve-store"))
    {
        result = tss_serve(argv[argi+1], argv[argi+2], argv[argi+3], 1);
    }
    else if(rem == 12 && strcmp(argv[argi], "ota") == 0 && kbag_count == 0)
    {
        result = ota_create(argv[argi + 1], argv[argi + 2], argv[argi + 3], argv[argi + 4], argv[argi + 5], argv[argi + 6], argv[argi + 7], argv[argi + 8], argv[argi + 9], argv[argi + 10], argv[argi + 11]);
    }
    else if((rem == 10 || rem == 11) && strcmp(argv[argi], "epsw") == 0 && kbag_count == 0)
    {
        result = epsw_create(argv[argi + 1], argv[argi + 2], argv[argi + 3], argv[argi + 4], argv[argi + 5], argv[argi + 6], argv[argi + 7], argv[argi + 8], argv[argi + 9], rem == 11 ? argv[argi + 10] : NULL);
    }
    else
    {
        fprintf(stderr,
                "usage: img4 init <key folder>\n"
                "       img4 rom <key folder> <img4_root.h>\n"
                "       img4 [--board <value>] [--chip <value>] [--ecid <value>] [--kbag <prod|dev|n>:<iv_hex>:<key_hex>] sign <key folder> <type> <description> <payload> <out.img4>\n"
                "       img4 [--board <value>] [--chip <value>] [--ecid <value>] [--nonce <hex>] [--kbag <prod|dev|n>:<iv_hex>:<key_hex>] sign <key folder> <type> <description> <payload> <out.img4>\n"
                "       img4 [--board <value>] [--chip <value>] [--ecid <value>] [--nonce <hex>] manifest <key folder> <out.im4m> <payload.im4p>...\n"
                "       img4 [--board <value>] [--chip <value>] [--ecid <value>] [--nonce <hex>] stitch <key folder> <payload.im4p> <manifest.im4m> <out.img4>\n"
                "       img4 [--board <value>] [--chip <value>] [--ecid <value>] [--nonce <hex>] verify <key folder> <type> <file.img4>\n"
                "       img4 register <database> <build> <epsw>\n"
                "       img4 enable <database> <build>\n"
                "       img4 disable <database> <build>\n"
                "       img4 serve <keys> <database> <port>\n"
                "       img4 admin-init <offline-root-keys> <new-identity-dir>\n"
                "       img4 admin-trust <root-keys> <store> <public-grant-dir>\n"
                "       img4 admin-bind-server <offline-root-keys> <identity-dir> <tls-cert.pem> <audience>\n"
                "       img4 serve-secure <keys> <store> <port> <bind-ip> <tls-cert.pem> <tls-key.pem> <audience>\n"
                "       img4 remote <https-origin> <audience> <identity-dir> <action> [build] [file]\n"
                "       img4 release-init <store>\n"
                "       img4 release-import <store> <firmware|ota|rom> <build> <file>\n"
                "       img4 release-publish|release-unpublish <store> <kind> <build>\n"
                "       img4 release-enable|release-disable <store> <build>\n"
                "       img4 release-list <store>\n"
                "       img4 serve-store <keys> <store> <port>\n"
                "       img4 ota <root> <os> <product> <version> <build> <release type> <build-train> <device> <output> <update-kernel.im4p> <update-ramdisk.im4p>\n"
                "       img4 epsw <root> <os> <product> <version> <build> <release type> <build-train> <device> <output> [system.im4p]\n");
    }

    crypto_wipe(kbags, sizeof(kbags));
    return result;
}
