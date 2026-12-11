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

#ifndef IMG4_WIRE_H
#define IMG4_WIRE_H

#include <json-c/json.h>
#include <time.h>

static char *wire_plist_string(plist_t p,
                               const char *key)
{
    char *s = NULL;
    plist_t n = plist_dict_get_item(p, key);
    if(n && plist_get_node_type(n) == PLIST_STRING)
    {
        plist_get_string_val(n, &s);
    }

    return s;
}

static int wire_part(const char *s)
{
    return s && strlen(s) <= 64 && s[0] && strchr("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789", s[0]) && strspn(s, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789.-") == strlen(s);
}

static int wire_validate_upload(const char *file,
                                const char *kind,
                                const char *build)
{
    if(!strcmp(kind, "rom"))
    {
        return 0;
    }

    int ze = 0;
    zip_t *z = zip_open(file, ZIP_RDONLY, &ze);
    if(!z)
    {
        return 1;
    }

    size_t n = 0;
    uint8_t *meta = tss_zip_read(z, !strcmp(kind, "ota") ? tss_ota.manifest_path : tss_epsw.manifest_path, &n, TSS_MAX_REQUEST);
    zip_discard(z);
    if(!meta)
    {
        return 1;
    }

    plist_t p = NULL;
    plist_from_xml((const char *)meta, (uint32_t)n, &p);
    free(meta);
    if(!p || plist_get_node_type(p) != PLIST_DICT || !tss_string_is(p, "ProductBuildVersion", build))
    {
        plist_free(p);
        return 1;
    }

    char *product = wire_plist_string(p, "ProductName");
    char *version = wire_plist_string(p, "ProductVersion");
    int rc = !wire_part(product) || !wire_part(version);
    free(product);
    free(version);
    plist_free(p);
    return rc;
}

static const char *wire_s(struct json_object *p,
                          const char *key)
{
    struct json_object *v = NULL;
    return json_object_object_get_ex(p, key, &v) && json_object_is_type(v, json_type_string) ? json_object_get_string(v) : NULL;
}

static int wire_b(struct json_object *p,
                  const char *key)
{
    struct json_object *v = NULL;
    return json_object_object_get_ex(p, key, &v) && json_object_is_type(v, json_type_boolean) && json_object_get_boolean(v);
}

static struct json_object *wire_row(const char *root,
                                    const char *kind,
                                    const char *build,
                                    const char *hash,
                                    int enabled)
{
    uint64_t size = 0;
    char original[128], filename[256], url[300], when[64];
    struct stat st;
    int fd = cat_asset(root, kind, build, &size, original);
    if(fd < 0)
    {
        return NULL;
    }

    if(fstat(fd, &st))
    {
        close(fd);
        return NULL;
    }

    struct tm tm;
    char date[32];
    if(!gmtime_r(&st.st_mtime, &tm) || !strftime(date, sizeof(date), "%Y-%m-%dT%H:%M:%S", &tm))
    {
        close(fd);
        return NULL;
    }

#ifdef __APPLE__
    long us = st.st_mtimespec.tv_nsec / 1000;
#else
    long us = st.st_mtim.tv_nsec / 1000;
#endif
    if(us)
    {
        snprintf(when, sizeof(when), "%s.%06ld+00:00", date, us);
    }
    else
    {
        snprintf(when, sizeof(when), "%s+00:00", date);
    }

    plist_t manifest = NULL;
    char *product_name = NULL, *version = NULL, *product = NULL;
    struct json_object *row = NULL, *products = json_object_new_array();
    if(!products)
    {
        close(fd);
        return NULL;
    }

    if(strcmp(kind, "rom"))
    {
        int ze = 0;
        zip_t *z = zip_fdopen(fd, ZIP_RDONLY, &ze);
        if(!z)
        {
            goto out;
        }

        fd = -1;
        size_t n = 0;
        uint8_t *meta = tss_zip_read(z, !strcmp(kind, "ota") ? tss_ota.manifest_path : tss_epsw.manifest_path, &n, TSS_MAX_REQUEST);
        zip_discard(z);
        if(!meta)
        {
            goto out;
        }

        plist_from_xml((const char *)meta, (uint32_t)n, &manifest);
        free(meta);
        if(!manifest || !tss_string_is(manifest, "ProductBuildVersion", build))
        {
            goto out;
        }

        product_name = wire_plist_string(manifest, "ProductName");
        version = wire_plist_string(manifest, "ProductVersion");
        plist_t list = plist_dict_get_item(manifest, "SupportedProductTypes");
        if(list && plist_get_node_type(list) == PLIST_ARRAY)
        {
            uint32_t count = plist_array_get_size(list);
            if(count > 256)
            {
                goto out;
            }

            for(uint32_t i = 0; i < count; i++)
            {
                plist_t n = plist_array_get_item(list, i);
                char *s = NULL;
                if(n && plist_get_node_type(n) == PLIST_STRING)
                {
                    plist_get_string_val(n, &s);
                }

                if(s)
                {
                    json_object_array_add(products, json_object_new_string(s));
                    free(s);
                }
            }
        }

        product = wire_plist_string(manifest, "ProductType");
        if(product)
        {
            int seen = 0;
            for(size_t i = 0; i < json_object_array_length(products); i++)
            {
                if(!strcmp(product, json_object_get_string(json_object_array_get_idx(products, i))))
                {
                    seen = 1;
                }
            }

            if(!seen)
            {
                json_object_array_add(products, json_object_new_string(product));
            }
        }
    }
    else
    {
        close(fd);
        fd = -1;
    }

    if(wire_part(product_name) && wire_part(version))
    {
        snprintf(filename, sizeof(filename), "%s_%s_%s_%s", product_name, version, build, !strcmp(kind, "ota") ? "OTA.zip" : "Restore.epsw");
    }
    else if(!strcmp(kind, "rom"))
    {
        snprintf(filename, sizeof(filename), "%s.bin", build);
    }
    else
    {
        snprintf(filename, sizeof(filename), "%s.%s", build, !strcmp(kind, "ota") ? "zip" : "epsw");
    }

    snprintf(url, sizeof(url), "/%s/%s", !strcmp(kind, "rom") ? "roms" : kind, filename);
    row = json_object_new_object();
    if(!row)
    {
        goto out;
    }

#define WSET(k, v) json_object_object_add(row, k, v)
    WSET("build", json_object_new_string(build));
    WSET("version", version ? json_object_new_string(version) : NULL);
    WSET("product", json_object_array_length(products) == 1 ? json_object_get(json_object_array_get_idx(products, 0)) : NULL);
    WSET("products", products);
    products = NULL;
    WSET("size", json_object_new_int64((int64_t)size));
    WSET("sha256", json_object_new_string(hash));
    WSET("filename", json_object_new_string(filename));
    WSET("url", json_object_new_string(url));
    WSET("published_at", json_object_new_string(when));
    WSET("signed", json_object_new_boolean(enabled && strcmp(kind, "rom")));
#undef WSET

out:
    if(fd >= 0)
    {
        close(fd);
    }

    if(products)
    {
        json_object_put(products);
    }

    plist_free(manifest);
    free(product_name);
    free(version);
    free(product);
    return row;
}

static int wire_compare(const void *a,
                        const void *b)
{
    struct json_object *x = *(struct json_object *const *)a;
    struct json_object *y = *(struct json_object *const *)b;
    int r = strcmp(wire_s(y, "published_at"), wire_s(x, "published_at"));
    return r ? r : strcmp(wire_s(y, "build"), wire_s(x, "build"));
}

static struct json_object *wire_rows(const char *root,
                                     const char *kind)
{
    sqlite3 *db = cat_open(root, 0, 0);
    sqlite3_stmt *q = NULL;
    struct json_object *rows = NULL;
    int step, count = 0;

    if(!db)
    {
        return NULL;
    }

    if(sqlite3_prepare_v2(db, "SELECT build,sha256,COALESCE(enabled,0) FROM release LEFT JOIN policy USING(build) WHERE kind=? AND published=1 LIMIT 10001", -1, &q, NULL) != SQLITE_OK)
    {
        goto fail;
    }

    sqlite3_bind_text(q, 1, kind, -1, SQLITE_TRANSIENT);
    rows = json_object_new_array();
    if(!rows)
    {
        goto fail;
    }

    while((step = sqlite3_step(q)) == SQLITE_ROW)
    {
        if(++count > 10000)
        {
            goto fail;
        }

        const char *b = (const char *)sqlite3_column_text(q, 0);
        const char *h = (const char *)sqlite3_column_text(q, 1);
        if(!b || !cat_id(b) || !cat_hash_valid(h))
        {
            goto fail;
        }

        struct json_object *r = wire_row(root, kind, b, h, sqlite3_column_int(q, 2));
        if(r)
        {
            json_object_array_add(rows, r);
        }
    }

    if(step != SQLITE_DONE)
    {
        goto fail;
    }

    json_object_array_sort(rows, wire_compare);
    sqlite3_finalize(q);
    sqlite3_close(db);
    return rows;

fail:
    if(rows)
    {
        json_object_put(rows);
    }

    sqlite3_finalize(q);
    sqlite3_close(db);
    return NULL;
}

static enum MHD_Result wire_reply(struct MHD_Connection *c,
                                  unsigned status,
                                  struct json_object *obj)
{
    if(!obj)
    {
        return MHD_NO;
    }

    const char *s = json_object_to_json_string_ext(obj, JSON_C_TO_STRING_PLAIN);
    enum MHD_Result rc = tss_reply(c, status, "application/json", s, strlen(s));
    json_object_put(obj);
    return rc;
}

static enum MHD_Result wire_error(struct MHD_Connection *c,
                                  unsigned status,
                                  const char *msg)
{
    struct json_object *o = json_object_new_object();
    if(!o)
    {
        return MHD_NO;
    }

    json_object_object_add(o, "error", json_object_new_string(msg));
    return wire_reply(c, status, o);
}

static enum MHD_Result wire_catalog(struct MHD_Connection *c,
                                    const char *root,
                                    const char *kind,
                                    const char *suffix)
{
    if(*suffix && (*suffix != '/' || (!cat_id(suffix + 1) && strcmp(suffix, "/catalog.plist"))))
    {
        return wire_error(c, 404, "unknown endpoint");
    }

    struct json_object *rows = wire_rows(root, kind);
    if(!rows)
    {
        return wire_error(c, 503, "unavailable");
    }

    enum MHD_Result rc;
    if(!*suffix)
    {
        struct json_object *o = json_object_new_object();
        json_object_object_add(o, "builds", rows);
        return wire_reply(c, 200, o);
    }

    if(!strcmp(suffix, "/catalog.plist") && !strcmp(kind, "ota"))
    {
        plist_t doc = plist_new_dict(), builds = plist_new_array();
        plist_dict_set_item(doc, "builds", builds);
        for(size_t i = 0; i < json_object_array_length(rows); i++)
        {
            struct json_object *r = json_object_array_get_idx(rows, i), *v = NULL;
            plist_t p = plist_new_dict(), ps = plist_new_array();
            const char *fields[] = {"build", "version", "filename", "url", "sha256", "published_at"};
            for(size_t j = 0; j < sizeof(fields) / sizeof(fields[0]); j++)
            {
                const char *s = wire_s(r, fields[j]);
                if(s)
                {
                    plist_dict_set_item(p, fields[j], plist_new_string(s));
                }
            }

            json_object_object_get_ex(r, "size", &v);
            plist_dict_set_item(p, "size", plist_new_uint((uint64_t)json_object_get_int64(v)));
            plist_dict_set_item(p, "signed", plist_new_bool(wire_b(r, "signed")));
            json_object_object_get_ex(r, "products", &v);
            for(size_t j = 0; j < json_object_array_length(v); j++)
            {
                plist_array_append_item(ps, plist_new_string(json_object_get_string(json_object_array_get_idx(v, j))));
            }

            plist_dict_set_item(p, "products", ps);
            plist_array_append_item(builds, p);
        }

        char *xml = NULL;
        uint32_t n = 0;
        plist_to_xml(doc, &xml, &n);
        plist_free(doc);
        json_object_put(rows);
        if(!xml)
        {
            return MHD_NO;
        }

        rc = tss_reply(c, 200, "application/xml", xml, n);
        free(xml);
        return rc;
    }

    struct json_object *chosen = NULL;
    for(size_t i = 0; i < json_object_array_length(rows); i++)
    {
        struct json_object *r = json_object_array_get_idx(rows, i);
        if(!strcmp(suffix, "/latest") ? (!strcmp(kind, "rom") || wire_b(r, "signed")) : !strcmp(suffix + 1, wire_s(r, "build")))
        {
            chosen = json_object_get(r);
            break;
        }
    }

    json_object_put(rows);
    return chosen ? wire_reply(c, 200, chosen) : wire_error(c, 404, "no matching firmware");
}

/* Compatibility downloads use catalog lookup, never a path from the request. */
static int wire_asset(const char *root,
                      const char *kind,
                      const char *name,
                      uint64_t *size,
                      char filename[256])
{
    if(!name || !*name || strlen(name) > 255 || strspn(name, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789._-") != strlen(name))
    {
        return -1;
    }

    struct json_object *rows = wire_rows(root, kind);
    if(!rows)
    {
        return -1;
    }

    int fd = -1;
    size_t matches = 0;
    for(size_t i = 0; i < json_object_array_length(rows); i++)
    {
        struct json_object *r = json_object_array_get_idx(rows, i);
        const char *b = wire_s(r, "build"), *n = wire_s(r, "filename");
        char legacy[80];
        snprintf(legacy, sizeof(legacy), "%s.%s", b, !strcmp(kind, "firmware") ? "epsw" : !strcmp(kind, "ota") ? "zip" : "bin");
        if(!strcmp(name, n) || !strcmp(name, legacy))
        {
            if(++matches == 1)
            {
                fd = cat_asset(root, kind, b, size, filename);
                if(fd >= 0)
                {
                    snprintf(filename, 256, "%s", n);
                }
            }
        }
    }

    if(matches != 1 && fd >= 0)
    {
        close(fd);
        fd = -1;
    }

    json_object_put(rows);
    return fd;
}

#endif /* IMG4_WIRE_H */
