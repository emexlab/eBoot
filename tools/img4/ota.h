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

#ifndef IMG4_OTA_H
#define IMG4_OTA_H

#include "epsw.h"

static int ota_der_element(FILE *f,
                           int tag,
                           off_t limit,
                           off_t *end)
{
    off_t pos = ftello(f);
    if(pos < 0 || pos > limit || limit - pos < 2 || fgetc(f) != tag)
    {
        return -1;
    }

    int first = fgetc(f);
    if(first == EOF)
    {
        return -1;
    }
    uint64_t len = (unsigned int)first;
    if(first & 0x80)
    {
        unsigned int n = (unsigned int)first & 0x7f;
        if(!n || n > 8 || (uint64_t)(limit - pos - 2) < n)
        {
            return -1;
        }
        len = 0;
        for(unsigned int i = 0; i < n; i++)
        {
            int byte = fgetc(f);
            if(byte == EOF || (!i && !byte))
            {
                return -1;
            }
            len = (len << 8) | (unsigned int)byte;
        }
        if(len < 128)
        {
            return -1;
        }
    }

    pos = ftello(f);
    if(pos < 0 || pos > limit || len > (uint64_t)(limit - pos))
    {
        return -1;
    }
    *end = pos + (off_t)len;
    return 0;
}

static int ota_check_im4p(FILE *f,
                          off_t size,
                          const char *type)
{
    off_t outer, end, pos;
    char value[4];

    if(strlen(type) != 4 || fseeko(f, 0, SEEK_SET) ||
       ota_der_element(f, 0x30, size, &outer) || outer != size ||
       ota_der_element(f, 0x16, outer, &end) || (pos = ftello(f)) < 0 || end - pos != 4 ||
       fread(value, 1, 4, f) != 4 || memcmp(value, "IM4P", 4) ||
       ota_der_element(f, 0x16, outer, &end) || (pos = ftello(f)) < 0 || end - pos != 4 ||
       fread(value, 1, 4, f) != 4 || memcmp(value, type, 4) ||
       ota_der_element(f, 0x16, outer, &end) || fseeko(f, end, SEEK_SET) ||
       ota_der_element(f, 0x04, outer, &end) || (pos = ftello(f)) < 0 || end <= pos || fseeko(f, end, SEEK_SET))
    {
        return -1;
    }

    if(end != outer && (ota_der_element(f, 0x04, outer, &end) || end != outer))
    {
        return -1;
    }
    return fseeko(f, 0, SEEK_SET) ? -1 : 0;
}

static int ota_add_component(zip_t *archive,
                             plist_t manifest,
                             const struct epsw_component *component,
                             const char *output)
{
    FILE *input = NULL, *snapshot = NULL;
    EVP_MD_CTX *ctx = NULL;
    struct stat input_stat, output_stat;
    uint8_t digest[32], buffer[65536];
    unsigned int digest_size = 0;
    uint64_t size = 0;
    size_t count;
    int result = -1;

    input = fopen(component->source, "rb");
    if(!input || fstat(fileno(input), &input_stat) || !S_ISREG(input_stat.st_mode) || input_stat.st_size <= 0)
    {
        goto cleanup;
    }
    if(stat(output, &output_stat) == 0 && input_stat.st_dev == output_stat.st_dev && input_stat.st_ino == output_stat.st_ino)
    {
        fprintf(stderr, "ota: output overlaps input\n");
        goto cleanup;
    }

    snapshot = tmpfile();
    ctx = EVP_MD_CTX_new();
    if(!snapshot || !ctx || EVP_DigestInit_ex(ctx, EVP_sha256(), NULL) != 1)
    {
        goto cleanup;
    }
    while((count = fread(buffer, 1, sizeof(buffer), input)) > 0)
    {
        if(size > (uint64_t)INT64_MAX - count || EVP_DigestUpdate(ctx, buffer, count) != 1 || fwrite(buffer, 1, count, snapshot) != count)
        {
            goto cleanup;
        }
        size += count;
    }
    if(ferror(input) || size != (uint64_t)input_stat.st_size || EVP_DigestFinal_ex(ctx, digest, &digest_size) != 1 || digest_size != sizeof(digest) || fflush(snapshot))
    {
        goto cleanup;
    }

    off_t length = ftello(snapshot);
    if(length < 0 || (uint64_t)length != size || ota_check_im4p(snapshot, length, component->type))
    {
        fprintf(stderr, "ota: invalid %.4s IM4P: %s\n", component->type, component->source);
        goto cleanup;
    }

    zip_source_t *source = zip_source_filep(archive, snapshot, 0, (zip_int64_t)size);
    if(!source)
    {
        goto cleanup;
    }

    snapshot = NULL;
    zip_int64_t index = zip_file_add(archive, component->path, source, ZIP_FL_ENC_UTF_8);
    if(index < 0)
    {
        zip_source_free(source);
        goto cleanup;
    }

    if(zip_set_file_compression(archive, (zip_uint64_t)index, ZIP_CM_DEFLATE, 6))
    {
        goto cleanup;
    }

    plist_t entry = plist_new_dict();
    plist_dict_set_item(entry, "Path", plist_new_string(component->path));
    plist_dict_set_item(entry, "Size", plist_new_uint(size));
    plist_dict_set_item(entry, "SHA256", plist_new_data((const char *)digest, sizeof(digest)));
    plist_dict_set_item(entry, "Type", plist_new_string(component->type));
    plist_dict_set_item(entry, "ManifestGroup", plist_new_string(component->group));
    plist_dict_set_item(manifest, component->name, entry);
    printf("  %s (%" PRIu64 " bytes)\n", component->path, size);
    result = 0;

cleanup:
    if(input)
    {
        fclose(input);
    }
    if(snapshot)
    {
        fclose(snapshot);
    }
    EVP_MD_CTX_free(ctx);
    if(result)
    {
        fprintf(stderr, "ota: cannot archive %s\n", component->source);
    }
    return result;
}

static int ota_create(const char *root,
                      const char *os,
                      const char *product,
                      const char *version,
                      const char *build,
                      const char *release_type,
                      const char *build_train,
                      const char *device,
                      const char *output,
                      const char *update_kernel,
                      const char *update_ramdisk)
{
    if(strcmp(os, "linux") || !*root || !*product || !*version ||
       !*build || !*build_train || !*device || !*output ||
       (!update_kernel || !*update_kernel || !update_ramdisk || !*update_ramdisk))
    {
        fprintf(stderr, "ota: Linux build metadata and a complete UpdateBrain pair required\n");
        return 1;
    }
    if(!strcmp(release_type, "Internal") || !strcmp(release_type, "internal"))
    {
        release_type = "Internal";
    }
    else if(!strcmp(release_type, "Release") || !strcmp(release_type, "release"))
    {
        release_type = "Release";
    }
    else
    {
        fprintf(stderr, "ota: invalid release type '%s'\n", release_type);
        return 1;
    }

    char firmware[PATH_MAX], llb[PATH_MAX], eboot[PATH_MAX], logo[PATH_MAX];
    char kernel[PATH_MAX], system[PATH_MAX];
    if(epsw_join(firmware, sizeof(firmware), root, "linux/Build/im4p") ||
       epsw_join(llb, sizeof(llb), firmware, "llb.im4p") ||
       epsw_join(eboot, sizeof(eboot), firmware, "eboot.im4p") ||
       epsw_join(logo, sizeof(logo), firmware, "emexlogo.im4p") ||
       epsw_join(kernel, sizeof(kernel), firmware, "kernelcache.im4p") ||
       epsw_join(system, sizeof(system), firmware, "System.im4p"))
    {
        fprintf(stderr, "ota: path too long\n");
        return 1;
    }

    const struct epsw_component components[] = {
        { "LLB", llb, "AssetData/boot/LLB.e642500.im4p", "illb", "Boot" },
        { "eBoot", eboot, "AssetData/boot/eBoot.e642500.im4p", "ebot", "Boot" },
        { "BootLogo", logo, "AssetData/boot/EmexLogo.e642500.im4p", "logo", "Boot" },
        { "KernelCache", kernel, "AssetData/boot/kernelcache.release.e642500.im4p", "krnl", "Boot" },
        { "System", system, "AssetData/payloadv2/System.im4p", "syst", "Boot" },
        { "UpdateKernelCache", update_kernel, "AssetData/UpdateBrain/kernelcache.update.e642500.im4p", "rkrn", "Update" },
        { "UpdateRamDisk", update_ramdisk, "AssetData/UpdateBrain/UpdateRamDisk.e642500.im4p", "rdsk", "Update" },
    };
    const size_t count = sizeof(components) / sizeof(components[0]);

    char temporary[PATH_MAX];
    int length = snprintf(temporary, sizeof(temporary), "%s.XXXXXX", output);
    if(length < 0 || (size_t)length >= sizeof(temporary))
    {
        return 1;
    }
    int fd = mkstemp(temporary);
    if(fd < 0)
    {
        perror("ota: mkstemp");
        return 1;
    }
    close(fd);

    int zip_error = 0;
    zip_t *archive = zip_open(temporary, ZIP_CREATE | ZIP_TRUNCATE, &zip_error);
    if(!archive)
    {
        fprintf(stderr, "ota: zip_open failed (%d)\n", zip_error);
        unlink(temporary);
        return 1;
    }
    int result = 1;
    plist_t manifest = epsw_metadata(os, product, version, build, release_type, build_train, device, 1);
    plist_dict_set_item(manifest, "PackageType", plist_new_string("OTA"));
    plist_dict_set_item(manifest, "PackageVersion", plist_new_uint(1));
    plist_dict_set_item(manifest, "UpdateType", plist_new_string("Full"));
    plist_dict_set_item(manifest, "PreserveData", plist_new_bool(1));
    plist_dict_set_item(manifest, "UpdateEnvironmentIncluded", plist_new_bool(1));
    plist_dict_set_item(manifest, "PathBase", plist_new_string("ArchiveRoot"));

    plist_t info = plist_new_dict();
    plist_t devices = plist_new_array();
    plist_array_append_item(devices, plist_new_string(device));
    plist_dict_set_item(info, "AssetType", plist_new_string("com.emexlabs.MobileAsset.ShiraSoftwareUpdate"));
    plist_dict_set_item(info, "OSVersion", plist_new_string(version));
    plist_dict_set_item(info, "Build", plist_new_string(build));
    plist_dict_set_item(info, "ReleaseType", plist_new_string(release_type));
    plist_dict_set_item(info, "SupportedDevices", devices);
    plist_dict_set_item(info, "UpdateType", plist_new_string("Full"));

    plist_t update = plist_new_dict();
    plist_dict_set_item(update, "PackageVersion", plist_new_uint(1));
    plist_dict_set_item(update, "UpdateType", plist_new_string("Full"));
    plist_dict_set_item(update, "RequiresPersonalization", plist_new_bool(1));
    plist_dict_set_item(update, "PreserveData", plist_new_bool(1));
    plist_dict_set_item(update, "RequiresReboot", plist_new_bool(1));
    plist_dict_set_item(update, "SystemImageIncluded", plist_new_bool(1));
    plist_dict_set_item(update, "UpdateBrainIncluded", plist_new_bool(1));
    plist_dict_set_item(update, "BuildManifest", plist_new_string("BuildManifest.plist"));

    plist_t metadata = plist_new_dict();
    plist_dict_set_item(metadata, "PackageFormat", plist_new_string("ShiraOTA"));
    plist_dict_set_item(metadata, "PackageVersion", plist_new_uint(1));
    plist_dict_set_item(metadata, "BuildManifest", plist_new_string("AssetData/BuildManifest.plist"));
    plist_dict_set_item(metadata, "ComponentCount", plist_new_uint(count));
    plist_dict_set_item(metadata, "DigestAlgorithm", plist_new_string("SHA256"));

    plist_t entries = plist_new_dict();
    plist_dict_set_item(manifest, "Manifest", entries);

    for(size_t i = 0; i < count; i++)
    {
        if(ota_add_component(archive, entries, &components[i], output))
        {
            goto cleanup;
        }
    }
    if(epsw_add_plist(archive, "Info.plist", info) ||
       epsw_add_plist(archive, "META-INF/com.emexlabs.ZipMetadata.plist", metadata) ||
       epsw_add_plist(archive, "AssetData/Info.plist", update) ||
       epsw_add_plist(archive, "AssetData/BuildManifest.plist", manifest))
    {
        goto cleanup;
    }

    if(zip_close(archive))
    {
        fprintf(stderr, "ota: %s\n", zip_strerror(archive));
        goto cleanup;
    }
    archive = NULL;
    if(rename(temporary, output))
    {
        perror("ota: rename");
        goto cleanup;
    }
    printf("Created %s\n", output);
    result = 0;

cleanup:
    if(archive)
    {
        zip_discard(archive);
    }
    if(result)
    {
        unlink(temporary);
    }
    plist_free(manifest);
    plist_free(update);
    plist_free(info);
    plist_free(metadata);
    return result;
}

#endif /* IMG4_OTA_H */
