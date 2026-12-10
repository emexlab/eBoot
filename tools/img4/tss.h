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

#ifndef IMG4_TSS_H
#define IMG4_TSS_H

#include <microhttpd.h>
#include <plist/plist.h>
#include <zip.h>
#include <openssl/evp.h>
#include <signal.h>
#include <netinet/in.h>
#include <arpa/inet.h>

#define TSS_RESTORE_COUNT   10
#define TSS_OTA_COUNT       7
#define TSS_BOOT_COUNT      5
#define TSS_MAX_REQUEST     65536

struct tss_component {
    const char *name;
    const char *type;
    const char *path;
};

static const struct tss_component tss_restore_components[TSS_RESTORE_COUNT] = {
    /* installed shenanigans =3 */
    { "LLB",                "illb", NULL },
    { "eBoot",              "ebot", NULL },
    { "BootLogo",           "logo", NULL },
    { "KernelCache",        "krnl", NULL },
    { "System",             "syst", NULL },

    /* DFU shenanigans =3 */
    { "eBSS",               "ebss", NULL },
    { "eBEC",               "ebec", NULL },
    { "RestoreLogo",        "logo", NULL },
    { "RestoreRamDisk",     "rdsk", NULL },
    { "RestoreKernelCache", "rkrn", NULL }
};

static const struct tss_component tss_ota_components[TSS_OTA_COUNT] = {
    { "LLB",               "illb", "AssetData/boot/LLB.e642500.im4p" },
    { "eBoot",             "ebot", "AssetData/boot/eBoot.e642500.im4p" },
    { "BootLogo",          "logo", "AssetData/boot/EmexLogo.e642500.im4p" },
    { "KernelCache",       "krnl", "AssetData/boot/kernelcache.release.e642500.im4p" },
    { "System",            "syst", "AssetData/payloadv2/System.im4p" },
    { "UpdateKernelCache", "rkrn", "AssetData/UpdateBrain/kernelcache.update.e642500.im4p" },
    { "UpdateRamDisk",     "rdsk", "AssetData/UpdateBrain/UpdateRamDisk.e642500.im4p" }
};

struct tss_package {
    const char *name;
    const char *manifest_path;
    const char *record_suffix;
    const char *session_group;
    const char *binding_key;
    const struct tss_component *components;
    int count;
};

static const struct tss_package tss_epsw = {
    "EPSW",
    "BuildManifest.plist",
    ".plist",
    "Restore",
    "RestoreBootManifest",
    tss_restore_components,
    TSS_RESTORE_COUNT
};

static const struct tss_package tss_ota = {
    "OTA",
    "AssetData/BuildManifest.plist",
    "+ota.plist",
    "Update",
    "UpdateBootManifest",
    tss_ota_components,
    TSS_OTA_COUNT
};

static int tss_valid_build(const char *build)
{
    size_t n = strlen(build);
    if(n == 0 || n > 64 || build[0] == '.')
    {
        return 0;
    }
    return strspn(build, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._-") == n;
}

static int tss_path(char *out,
                    size_t size,
                    const char *db,
                    const char *build,
                    const char *suffix)
{
    if(!tss_valid_build(build))
    {
        return -1;
    }
    int n = snprintf(out, size, "%s/%s%s", db, build, suffix);
    return n >= 0 && (size_t)n < size ? 0 : -1;
}

static int tss_zip_count(zip_t *zip,
                         const char *path)
{
    zip_int64_t count = zip_get_num_entries(zip, 0);
    if(count < 0)
    {
        return -1;
    }
    int found = 0;
    for(zip_uint64_t i = 0; i < (zip_uint64_t)count; i++)
    {
        const char *name = zip_get_name(zip, i, 0);
        if(!name)
        {
            return -1;
        }
        if(!strcmp(name, path) && ++found > 1)
        {
            return 2;
        }
    }
    return found;
}

static int tss_string_is(plist_t dict,
                         const char *key,
                         const char *expected)
{
    plist_t node = plist_dict_get_item(dict, key);
    if(!node || plist_get_node_type(node) != PLIST_STRING)
    {
        return 0;
    }
    char *value = NULL;
    plist_get_string_val(node, &value);
    int equal = value && !strcmp(value, expected);
    free(value);
    return equal;
}

static int tss_uint_is(plist_t dict,
                       const char *key,
                       uint64_t expected)
{
    plist_t node = plist_dict_get_item(dict, key);
    uint64_t value = 0;
    if(!node || plist_get_node_type(node) != PLIST_UINT)
    {
        return 0;
    }
    plist_get_uint_val(node, &value);
    return value == expected;
}

static int tss_true(plist_t dict,
                    const char *key)
{
    plist_t node = plist_dict_get_item(dict, key);
    uint8_t value = 0;
    if(!node || plist_get_node_type(node) != PLIST_BOOLEAN)
    {
        return 0;
    }
    plist_get_bool_val(node, &value);
    return value == 1;
}

static int tss_transport_ok(plist_t entry,
                            const struct buf *im4p)
{
    plist_t node = plist_dict_get_item(entry, "SHA256");
    if(!tss_uint_is(entry, "Size", im4p->n) || !node || plist_get_node_type(node) != PLIST_DATA)
    {
        return 0;
    }
    char *expected = NULL;
    uint64_t size = 0;
    uint8_t digest[32];
    unsigned int length = 0;
    plist_get_data_val(node, &expected, &size);
    int ok = expected && size == sizeof(digest) && EVP_Digest(im4p->p, im4p->n, digest, &length, EVP_sha256(), NULL) == 1 && length == sizeof(digest) && !memcmp(expected, digest, sizeof(digest));
    free(expected);
    return ok;
}

static uint8_t *tss_zip_read(zip_t *zip,
                             const char *path,
                             size_t *size,
                             uint64_t limit)
{
    zip_stat_t st;
    zip_stat_init(&st);
    if(tss_zip_count(zip, path) != 1)
    {
        return NULL;
    }
    if(zip_stat(zip, path, 0, &st) != 0 || !(st.valid & ZIP_STAT_SIZE) || st.size == 0 || st.size > limit || st.size > SIZE_MAX)
    {
        return NULL;
    }

    zip_file_t *file = zip_fopen(zip, path, 0);
    if(!file)
    {
        return NULL;
    }

    uint8_t *data = malloc((size_t)st.size);
    if(!data)
    {
        zip_fclose(file);
        return NULL;
    }

    size_t offset = 0;

    while(offset < st.size)
    {
        size_t remaining = st.size - offset;
        size_t chunk = remaining > 1048576 ? 1048576 : remaining;

        zip_int64_t n = zip_fread(file, data + offset, chunk);
        if(n <= 0)
        {
            free(data);
            zip_fclose(file);
            return NULL;
        }

        offset += (size_t)n;
    }

    if(zip_fclose(file) != 0)
    {
        free(data);
        return NULL;
    }

    *size = offset;
    return data;
}

static int tss_register(const char *db,
                        const char *build,
                        const char *archive)
{
    if(!tss_valid_build(build))
    {
        return 1;
    }

    if(mkdir(db, 0700) && errno != EEXIST)
    {
        return 1;
    }

    int error;
    zip_t *zip = zip_open(archive, ZIP_RDONLY, &error);
    if(!zip)
    {
        return 1;
    }

    int result = 1;
    size_t size = 0;
    uint8_t *data = NULL;
    plist_t manifest = NULL;
    plist_t record = NULL;
    char *xml = NULL;
    uint32_t xml_size = 0;
    char output[4096];
    const struct tss_package *package = NULL;

    int restore_count = tss_zip_count(zip, tss_epsw.manifest_path);
    int ota_count = tss_zip_count(zip, tss_ota.manifest_path);
    if(restore_count == 1 && ota_count == 0)
    {
        package = &tss_epsw;
    }
    else if(restore_count == 0 && ota_count == 1)
    {
        package = &tss_ota;
    }
    else
    {
        goto done;
    }

    if(tss_path(output, sizeof(output), db, build, package->record_suffix))
    {
        goto done;
    }
    data = tss_zip_read(zip, package->manifest_path, &size, TSS_MAX_REQUEST);
    if(!data)
    {
        goto done;
    }
    plist_from_xml((const char *)data, (uint32_t)size, &manifest);
    free(data);
    data = NULL;
    if(!manifest || plist_get_node_type(manifest) != PLIST_DICT || !tss_string_is(manifest, "ProductBuildVersion", build))
    {
        goto done;
    }

    if(package == &tss_ota && (!tss_string_is(manifest, "PackageType", "OTA") ||
                               !tss_uint_is(manifest, "PackageVersion", 1) ||
                               !tss_uint_is(manifest, "ManifestVersion", 2) ||
                               !tss_string_is(manifest, "PathBase", "ArchiveRoot") ||
                               !tss_string_is(manifest, "UpdateType", "Full") ||
                               !tss_string_is(manifest, "OperatingSystem", "linux") ||
                               !tss_true(manifest, "PreserveData") ||
                               !tss_true(manifest, "SystemImageIncluded") ||
                               !tss_true(manifest, "UpdateEnvironmentIncluded") ||
                               !tss_true(manifest, "RequiresPersonalization")))
    {
        goto done;
    }

    plist_t entries = plist_dict_get_item(manifest, "Manifest");
    if(!entries || plist_get_node_type(entries) != PLIST_DICT || plist_dict_get_size(entries) != (uint32_t)package->count)
    {
        goto done;
    }

    record = plist_new_dict();
    plist_dict_set_item(record, "BuildVersion", plist_new_string(build));
    if(package == &tss_ota)
    {
        plist_dict_set_item(record, "PackageType", plist_new_string("OTA"));
    }
    plist_t approved = plist_new_dict();
    plist_dict_set_item(record, "Manifest", approved);

    for(int i = 0; i < package->count; i++)
    {
        const struct tss_component *spec = &package->components[i];
        plist_t entry = plist_dict_get_item(entries, spec->name);
        const char *expected_group = i < TSS_BOOT_COUNT ? "Boot" : package->session_group;
        if(!entry || plist_get_node_type(entry) != PLIST_DICT || !tss_string_is(entry, "ManifestGroup", expected_group))
        {
            goto done;
        }
        if(package == &tss_ota && (!tss_string_is(entry, "Path", spec->path) || !tss_string_is(entry, "Type", spec->type)))
        {
            goto done;
        }

        char *path = NULL;
        plist_get_string_val(plist_dict_get_item(entry, "Path"), &path);
        if(!path)
        {
            goto done;
        }

        struct buf im4p = {0};
        struct manifest_component component = {0};
        im4p.p = tss_zip_read(zip, path, &im4p.n, 3ULL * 1024 * 1024 * 1024);
        free(path);
        if(!im4p.p)
        {
            goto done;
        }

        int rc = measure_im4p(&im4p, &component);
        if(package == &tss_ota && !tss_transport_ok(entry, &im4p))
        {
            rc = 1;
        }
        free(im4p.p);
        if(rc || strcmp(component.type, spec->type))
        {
            goto done;
        }
        plist_dict_set_item(approved, spec->name, plist_new_data((const char *)component.digest, IMG4_DIGEST_SIZE));
        printf("Measured %.4s (%s)\n", component.type, spec->name);
    }

    plist_to_xml(record, &xml, &xml_size);
    if(!xml || !xml_size)
    {
        goto done;
    }

    result = write_file(output, xml, xml_size, 1);
    if(!result)
    {
        printf("Registered %s %s\n", package->name, build);
    }

done:
    if(result)
    {
        fprintf(stderr, "TSS: registration failed for %s\n", archive);
    }
    free(data);
    free(xml);
    plist_free(manifest);
    plist_free(record);
    zip_discard(zip);

    return result;
}

static int tss_set_enabled(const char *db,
                           const char *build,
                           int enabled)
{
    char record[4096];
    char ota_record[4096];
    char disabled[4096];

    if(tss_path(record, sizeof(record), db, build, tss_epsw.record_suffix) ||
       tss_path(ota_record, sizeof(ota_record), db, build, tss_ota.record_suffix) ||
       tss_path(disabled, sizeof(disabled), db, build, ".disabled"))
    {
        return 1;
    }

    if(access(record, R_OK) != 0 && access(ota_record, R_OK) != 0)
    {
        fprintf(stderr, "img4: unknown firmware build\n");
        return 1;
    }

    if(enabled)
    {
        if(unlink(disabled) && errno != ENOENT)
        {
            return 1;
        }
    }
    else
    {
        int fd = open(disabled, O_WRONLY | O_CREAT, 0600);
        if(fd < 0)
        {
            return 1;
        }

        close(fd);
    }

    printf("%s: signing %s\n", build, enabled ? "enabled" : "disabled");
    return 0;
}

static int tss_digest(plist_t node,
                      uint8_t digest[IMG4_DIGEST_SIZE])
{
    if(!node || plist_get_node_type(node) != PLIST_DATA)
    {
        return -1;
    }

    char *data = NULL;
    uint64_t size = 0;

    plist_get_data_val(node, &data, &size);

    int rc = -1;

    if(data && size == IMG4_DIGEST_SIZE)
    {
        memcpy(digest, data, IMG4_DIGEST_SIZE);
        rc = 0;
    }

    free(data);
    return rc;
}

static plist_t tss_sign_request(const char *keys,
                                const char *db,
                                plist_t request)
{
    char *build = NULL;
    char *nonce = NULL;
    uint64_t nonce_size = 0;
    uint64_t ecid = 0;

    plist_t record = NULL;
    plist_t response = NULL;

    struct buf boot = {0};
    struct buf session = {0};
    struct buf bman = {0};
    struct manifest_component components[TSS_RESTORE_COUNT + 1] = {0};
    const struct tss_package *package = &tss_epsw;
    if(!request || plist_get_node_type(request) != PLIST_DICT)
    {
        goto done;
    }

    if(plist_dict_get_item(request, "PackageType"))
    {
        if(tss_string_is(request, "PackageType", "OTA"))
        {
            package = &tss_ota;
        }
        else if(!tss_string_is(request, "PackageType", "EPSW"))
        {
            goto done;
        }
    }
    plist_t ecid_node = plist_dict_get_item(request, "ApECID");
    plist_t nonce_node = plist_dict_get_item(request, "ApNonce");
    if(!ecid_node || !nonce_node || plist_get_node_type(ecid_node) != PLIST_UINT || plist_get_node_type(nonce_node) != PLIST_DATA)
    {
        goto done;
    }

    plist_get_uint_val(ecid_node, &ecid);
    plist_get_data_val(nonce_node, &nonce, &nonce_size);
    plist_get_string_val(plist_dict_get_item(request, "BuildVersion"), &build);

    if(!ecid || !nonce || nonce_size != 32 || !build || !tss_valid_build(build))
    {
        goto done;
    }

    uint8_t empty_nonce[32] = {0};
    if(!memcmp(nonce, empty_nonce, sizeof(empty_nonce)))
    {
        goto done;
    }

    char path[4096];
    char disabled[4096];
    if(tss_path(path, sizeof(path), db, build, package->record_suffix) ||
       tss_path(disabled, sizeof(disabled), db, build, ".disabled"))
    {
        goto done;
    }

    struct stat st;
    if(lstat(disabled, &st) == 0 || errno != ENOENT)
    {
        fprintf(stderr, "TSS: build %s is disabled\n", build);
        goto done;
    }

    if(stat(path, &st) != 0 || !S_ISREG(st.st_mode) ||
       st.st_size <= 0 || st.st_size > TSS_MAX_REQUEST)
    {
        goto done;
    }

    size_t record_size = 0;

    uint8_t *record_data = read_file(path, &record_size);
    if(!record_data)
    {
        goto done;
    }

    if(record_size <= TSS_MAX_REQUEST)
    {
        plist_from_xml((const char *)record_data, (uint32_t)record_size, &record);
    }

    free(record_data);
    if(!record || plist_get_node_type(record) != PLIST_DICT ||
       !tss_string_is(record, "BuildVersion", build) ||
       (package == &tss_ota && !tss_string_is(record, "PackageType", "OTA")))
    {
        goto done;
    }

    plist_t approved = plist_dict_get_item(record, "Manifest");
    plist_t requested = plist_dict_get_item(request, "Manifest");

    if(!approved || !requested ||
       plist_get_node_type(approved) != PLIST_DICT ||
       plist_get_node_type(requested) != PLIST_DICT ||
       plist_dict_get_size(approved) != (uint32_t)package->count ||
       plist_dict_get_size(requested) != (uint32_t)package->count)
    {
        goto done;
    }
    for(int i = 0; i < package->count; i++)
    {
        uint8_t supplied[IMG4_DIGEST_SIZE];
        memcpy(components[i].type, package->components[i].type, 5);
        if(tss_digest(plist_dict_get_item(approved, package->components[i].name), components[i].digest) ||
           tss_digest(plist_dict_get_item(requested, package->components[i].name), supplied))
        {
            goto done;
        }

        if(memcmp(supplied, components[i].digest, IMG4_DIGEST_SIZE))
        {
            fprintf(stderr, "TSS: digest mismatch: %s\n", package->components[i].name);
            goto done;
        }
    }

    struct img4_device device = img4_this_device;
    device.ecid = ecid;

    mld_shake256(device.nonce_hash, sizeof(device.nonce_hash), (const uint8_t *)nonce, nonce_size);
    if(make_im4m(keys, &device, components, TSS_BOOT_COUNT, &boot))
    {
        goto done;
    }

    uint8_t digest[IMG4_DIGEST_SIZE];
    mld_shake256(digest, sizeof(digest), boot.p, boot.n);

    struct buf fields = {0};

    ia5(&fields, "IM4P");
    ia5(&fields, "bman");
    ia5(&fields, "Authorized Installed Boot Manifest");

    tlv(&fields, DER_UNIVERSAL, 0, DER_OCTET_STRING, digest, sizeof(digest));

    sequence(&bman, &fields);
    if(measure_im4p(&bman, &components[package->count]))
    {
        goto done;
    }
    if(make_im4m(keys, &device, &components[TSS_BOOT_COUNT], package->count - TSS_BOOT_COUNT + 1, &session))
    {
        goto done;
    }

    response = plist_new_dict();

    plist_dict_set_item(response, "Status", plist_new_uint(0));
    plist_dict_set_item(response, "BootManifest", plist_new_data((const char *)boot.p, boot.n));
    plist_dict_set_item(response, "ApImg4Ticket", plist_new_data((const char *)session.p, session.n));
    plist_dict_set_item(response, package->binding_key, plist_new_data((const char *)bman.p, bman.n));
    if(package == &tss_ota)
    {
        plist_dict_set_item(response, "PackageType", plist_new_string("OTA"));
    }
    printf("TSS: authorized %s build %s\n", package->name, build);
done:
    free(build);
    free(nonce);
    free(boot.p);
    free(session.p);
    free(bman.p);
    plist_free(record);

    return response;
}

struct tss_server {
    const char *keys;
    const char *database;
};

struct tss_request {
    char data[TSS_MAX_REQUEST];
    size_t size;
    int oversized;
};

static enum MHD_Result tss_reply(struct MHD_Connection *connection,
                                 unsigned int status,
                                 const char *type,
                                 const void *data,
                                 size_t size)
{
    struct MHD_Response *response = MHD_create_response_from_buffer(size, (void *)data, MHD_RESPMEM_MUST_COPY);
    if(!response)
    {
        return MHD_NO;
    }

    MHD_add_response_header(response, "Content-Type", type);
    MHD_add_response_header(response, "Cache-Control", "no-store");
    enum MHD_Result rc = MHD_queue_response(connection, status, response);
    MHD_destroy_response(response);

    return rc;
}

static enum MHD_Result tss_http(void *cls,
                                struct MHD_Connection *connection,
                                const char *url,
                                const char *method,
                                const char *version,
                                const char *upload_data,
                                size_t *upload_data_size,
                                void **con_cls)
{
    struct tss_server *server = cls;

    if(!strcmp(method, "GET") && !strcmp(url, "/health"))
    {
        return tss_reply(connection, 200, "text/plain", "OK\n", 3);
    }
    if(strcmp(method, "POST") || strcmp(url, "/tss/controller"))
    {
        return tss_reply(connection, 404, "text/plain", "Not found\n", 10);
    }
    const char *action = MHD_lookup_connection_value(connection, MHD_GET_ARGUMENT_KIND, "action");
    if(!action || strcmp(action, "2"))
    {
        return tss_reply(connection, 400, "text/plain", "Bad action\n", 11);
    }

    struct tss_request *request = *con_cls;

    if(!request)
    {
        request = calloc(1, sizeof(*request));

        if(!request)
        {
            return MHD_NO;
        }

        *con_cls = request;
        return MHD_YES;
    }

    if(*upload_data_size)
    {
        if(*upload_data_size >
           sizeof(request->data) - request->size)
        {
            request->oversized = 1;
        }

        if(!request->oversized)
        {
            memcpy(request->data + request->size, upload_data, *upload_data_size);
            request->size += *upload_data_size;
        }

        *upload_data_size = 0;
        return MHD_YES;
    }

    if(request->oversized)
    {
        return tss_reply(connection, 413, "text/plain", "Request too large\n", 18);
    }

    plist_t input = NULL;

    plist_from_xml(request->data, (uint32_t)request->size, &input);
    plist_t output = tss_sign_request(server->keys, server->database, input);
    plist_free(input);

    unsigned int status = 200;

    if(!output)
    {
        status = 403;
        output = plist_new_dict();

        plist_dict_set_item(output, "Status", plist_new_uint(94));
        plist_dict_set_item(output, "Message", plist_new_string("Firmware is not eligible for signing"));
    }

    char *xml = NULL;
    uint32_t size = 0;

    plist_to_xml(output, &xml, &size);
    plist_free(output);

    if(!xml)
    {
        return MHD_NO;
    }

    enum MHD_Result rc = tss_reply(connection, status, "application/xml", xml, size);
    free(xml);
    return rc;
}

static void tss_completed(void *cls,
                          struct MHD_Connection *connection,
                          void **con_cls,
                          enum MHD_RequestTerminationCode code)
{
    free(*con_cls);
    *con_cls = NULL;
}

static volatile sig_atomic_t tss_running = 1;

static void tss_stop(int signal)
{
    tss_running = 0;
}

static int tss_serve(const char *keys,
                     const char *database,
                     const char *port_string)
{
    char *end = NULL;

    errno = 0;
    unsigned long port = strtoul(port_string, &end, 10);

    if(errno || end == port_string || *end || port == 0 || port > 65535)
    {
        return 1;
    }

    struct tss_server server = {
        .keys = keys,
        .database = database
    };

    struct sockaddr_in address = {0};

    address.sin_family = AF_INET;
    address.sin_port = htons((uint16_t)port);
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);

    struct MHD_Daemon *daemon = MHD_start_daemon(MHD_USE_INTERNAL_POLLING_THREAD, (uint16_t)port, NULL, NULL, tss_http, &server, MHD_OPTION_SOCK_ADDR, &address, MHD_OPTION_NOTIFY_COMPLETED, tss_completed, NULL, MHD_OPTION_CONNECTION_LIMIT, (unsigned int)32, MHD_OPTION_CONNECTION_TIMEOUT, (unsigned int)10, MHD_OPTION_END);
    if(!daemon)
    {
        fprintf(stderr, "img4: cannot start TSS\n");
        return 1;
    }

    signal(SIGINT, tss_stop);
    signal(SIGTERM, tss_stop);
    printf("IMG4 TSS listening on 127.0.0.1:%lu\n", port);

    fflush(stdout);

    while(tss_running)
    {
        sleep(1);
    }

    MHD_stop_daemon(daemon);
    return 0;
}

#endif /* IMG4_TSS_H */
