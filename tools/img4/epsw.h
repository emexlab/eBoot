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

#ifndef IMG4_EPSW_H
#define IMG4_EPSW_H

#include <limits.h>
#include <inttypes.h>
#include <openssl/evp.h>
#include <plist/plist.h>
#include <zip.h>

struct epsw_component {
    const char *name;
    const char *source;
    const char *path;
    const char *type;
    const char *group;
};

static int epsw_add_source(zip_t *archive,
                           const char *path,
                           zip_source_t *source)
{
    if(!source)
    {
        return -1;
    }

    zip_int64_t index = zip_file_add(archive, path, source, ZIP_FL_ENC_UTF_8);
    if(index < 0)
    {
        zip_source_free(source);
        return -1;
    }

    return zip_set_file_compression(archive, index, ZIP_CM_STORE, 0);
}

static int epsw_add_plist(zip_t *archive,
                          const char *path,
                          plist_t plist)
{
    char *xml = NULL;
    uint32_t size = 0;
    plist_to_xml(plist, &xml, &size);
    if(!xml || !size)
    {
        free(xml);
        return -1;
    }

    zip_source_t *source = zip_source_buffer(archive, xml, size, 1);
    if(!source)
    {
        free(xml);
        return -1;
    }

    return epsw_add_source(archive, path, source);
}

static int epsw_add_component(zip_t *archive,
                              plist_t manifest,
                              const struct epsw_component *component,
                              const char *output)
{
    int result = -1;

    FILE *input = NULL;
    FILE *snapshot = NULL;

    EVP_MD_CTX *ctx = NULL;

    uint8_t digest[32];
    unsigned int digest_size = 0;
    uint64_t size = 0;

    uint8_t buffer[65536];

    struct stat input_stat;
    struct stat output_stat;

    input = fopen(component->source, "rb");
    if(!input || fstat(fileno(input), &input_stat) != 0 || !S_ISREG(input_stat.st_mode))
    {
        goto cleanup;
    }

    if(stat(output, &output_stat) == 0 && input_stat.st_dev == output_stat.st_dev && input_stat.st_ino == output_stat.st_ino)
    {
        fprintf(stderr, "epsw: output overlaps input\n");
        goto cleanup;
    }

    snapshot = tmpfile();
    ctx = EVP_MD_CTX_new();

    if(!snapshot || !ctx)
    {
        goto cleanup;
    }

    if(EVP_DigestInit_ex(ctx, EVP_sha256(), NULL) != 1)
    {
        goto cleanup;
    }

    size_t count;
    while((count = fread(buffer, 1, sizeof(buffer), input)) > 0)
    {
        if(EVP_DigestUpdate(ctx, buffer, count) != 1 || fwrite(buffer, 1, count, snapshot) != count || size > INT64_MAX - count)
        {
            goto cleanup;
        }

        size += count;
    }

    if(ferror(input) || !size)
    {
        goto cleanup;
    }

    if(EVP_DigestFinal_ex(ctx, digest, &digest_size) != 1 || digest_size != sizeof(digest))
    {
        goto cleanup;
    }

    if(fflush(snapshot) != 0 || fseeko(snapshot, 0, SEEK_SET) != 0)
    {
        goto cleanup;
    }

    zip_source_t *source = zip_source_filep(archive, snapshot, 0, (zip_int64_t)size);
    if(!source)
    {
        goto cleanup;
    }

    snapshot = NULL;

    if(epsw_add_source(archive, component->path, source))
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
        fprintf(stderr, "epsw: cannot archive %s\n", component->source);
    }

    return result;
}

static plist_t epsw_metadata(const char *os,
                             const char *product,
                             const char *version,
                             const char *build,
                             const char *release_type,
                             const char *build_train,
                             const char *device,
                             int system)
{
    plist_t metadata = plist_new_dict();
    plist_t devices = plist_new_array();

    plist_array_append_item(devices, plist_new_string(device));

    plist_dict_set_item(metadata, "ManifestVersion", plist_new_uint(2));
    plist_dict_set_item(metadata, "ProductName", plist_new_string(product));
    plist_dict_set_item(metadata, "ProductVersion", plist_new_string(version));
    plist_dict_set_item(metadata, "ProductBuildVersion", plist_new_string(build));
    plist_dict_set_item(metadata, "BuildTrain", plist_new_string(build_train));
    plist_dict_set_item(metadata, "ReleaseType", plist_new_string(release_type));
    plist_dict_set_item(metadata, "SupportedProductTypes", devices);
    plist_dict_set_item(metadata, "SystemImageIncluded", plist_new_bool(system));
    plist_dict_set_item(metadata, "OperatingSystem", plist_new_string(os));
    plist_dict_set_item(metadata, "RequiresPersonalization", plist_new_bool(1));

    return metadata;
}

static void epsw_add_partition(plist_t partitions,
                               const char *name,
                               uint64_t size)
{
    plist_t partition = plist_new_dict();
    plist_dict_set_item(partition, "Name", plist_new_string(name));
    plist_dict_set_item(partition, "Size", plist_new_uint(size));
    plist_dict_set_item(partition, "Filesystem", plist_new_string("ext4"));
    plist_array_append_item(partitions, partition);
}

static int epsw_join(char *out,
                     size_t capacity,
                     const char *root,
                     const char *path)
{
    int length = snprintf(out, capacity, "%s/%s", root, path);
    return length < 0 || (size_t)length >= capacity ? -1 : 0;
}

static int epsw_create(const char *root,
                       const char *os,
                       const char *product,
                       const char *version,
                       const char *build,
                       const char *release_type,
                       const char *build_train,
                       const char *device,
                       const char *output,
                       const char *system_override)
{
    if(!release_type)
    {
        fprintf(stderr, "epsw: missing release type\n");
        return 1;
    }

    if(!build_train || !*build_train)
    {
        fprintf(stderr, "epsw: missing build train\n");
        return 1;
    }

    if(strcmp(release_type, "Internal") == 0 ||
       strcmp(release_type, "internal") == 0)
    {
        release_type = "Internal";
    }
    else if(strcmp(release_type, "Release") == 0 ||
            strcmp(release_type, "release") == 0)
    {
        release_type = "Release";
    }
    else
    {
        fprintf(stderr, "epsw: invalid release type '%s'\n", release_type);
        return 1;
    }

    int linux_os = strcmp(os, "linux") == 0;

    if(!linux_os && strcmp(os, "snu") != 0)
    {
        fprintf(stderr, "epsw: invalid operating system\n");
        return 1;
    }

    if(!linux_os && system_override)
    {
        fprintf(stderr, "epsw: System override requires Linux\n");
        return 1;
    }

    char recovery[PATH_MAX];
    char firmware[PATH_MAX];

    char ebss[PATH_MAX];
    char ebec[PATH_MAX];
    char llb[PATH_MAX];
    char eboot[PATH_MAX];
    char boot_logo[PATH_MAX];
    char restore_logo[PATH_MAX];
    char ramdisk[PATH_MAX];
    char restore_kernel[PATH_MAX];
    char kernel[PATH_MAX];
    char system[PATH_MAX];

    if(epsw_join(recovery, sizeof(recovery), root, "linux/Build/im4p") ||
       epsw_join(firmware, sizeof(firmware), root, linux_os ? "linux/Build/im4p" : "eBoot/Build/im4p") ||
       epsw_join(ebss, sizeof(ebss), recovery, "ebss.im4p") ||
       epsw_join(ebec, sizeof(ebec), recovery, "ebec.im4p") ||
       epsw_join(llb, sizeof(llb), firmware, "llb.im4p") ||
       epsw_join(eboot, sizeof(eboot), firmware, "eboot.im4p") ||
       epsw_join(boot_logo, sizeof(boot_logo), firmware, "emexlogo.im4p") ||
       epsw_join(restore_logo, sizeof(restore_logo), recovery, "emexlogo.im4p") ||
       epsw_join(ramdisk, sizeof(ramdisk), recovery, "ramdisk.im4p") ||
       epsw_join(restore_kernel, sizeof(restore_kernel), recovery, "linux.im4p") ||
       epsw_join(system, sizeof(system), firmware, "System.im4p"))
    {
        fprintf(stderr, "epsw: path too long\n");
        return 1;
    }

    if(epsw_join(kernel, sizeof(kernel), linux_os ? firmware : root, linux_os ? "kernelcache.im4p" : "Build/kernelcache.im4p"))
    {
        return 1;
    }

    const struct epsw_component components[] = {
        { "eBSS", ebss, "Firmware/dfu/eBSS.e642500.im4p", "ebss", "Restore" },
        { "eBEC", ebec, "Firmware/dfu/eBEC.e642500.im4p", "ebec", "Restore" },

        { "LLB", llb, "Firmware/all_flash/LLB.e642500.im4p", "illb", "Boot" },
        { "eBoot", eboot, "Firmware/all_flash/eBoot.e642500.im4p", "ebot", "Boot" },

        { "BootLogo", boot_logo, "Firmware/all_flash/EmexLogo.e642500.im4p", "logo", "Boot" },
        { "RestoreLogo", restore_logo, "Restore/EmexLogo.e642500.im4p", "logo", "Restore" },

        { "RestoreRamDisk", ramdisk, "Restore/RestoreRamDisk.e642500.im4p", "rdsk", "Restore" },
        { "RestoreKernelCache", restore_kernel, "Restore/kernelcache.restore.e642500.im4p", "rkrn", "Restore" },

        { "KernelCache", kernel, "kernelcache.release.e642500.im4p", "krnl", "Boot" },
        { "System", system_override ? system_override : system, "System.im4p", "syst", "Boot" }
    };

    size_t count = linux_os ? 10 : 9;

    char temporary[PATH_MAX];

    int length = snprintf(temporary, sizeof(temporary), "%s.XXXXXX", output);
    if(length < 0 || (size_t)length >= sizeof(temporary))
    {
        return 1;
    }

    int fd = mkstemp(temporary);
    if(fd < 0)
    {
        perror("epsw: mkstemp");
        return 1;
    }

    close(fd);

    int zip_error = 0;

    zip_t *archive = zip_open(temporary, ZIP_CREATE | ZIP_TRUNCATE, &zip_error);
    if(!archive)
    {
        unlink(temporary);
        return 1;
    }

    int result = 1;

    plist_t manifest = epsw_metadata(os, product, version, build, release_type, build_train, device, linux_os);
    plist_t restore = plist_copy(manifest);
    plist_t entries = plist_new_dict();
    plist_t partitions = plist_new_array();

    plist_dict_set_item(manifest, "Manifest", entries);
    plist_dict_set_item(restore, "PartitionTable", plist_new_string("GPT"));

    epsw_add_partition(partitions, "Firmware", 64ULL * 1024 * 1024);
    epsw_add_partition(partitions, "System", 2ULL * 1024 * 1024 * 1024);
    epsw_add_partition(partitions, "Data", 0);

    plist_dict_set_item(restore, "Partitions", partitions);

    for(size_t i = 0; i < count; i++)
    {
        if(epsw_add_component(archive, entries, &components[i], output))
        {
            goto cleanup;
        }
    }

    if(epsw_add_plist(archive, "BuildManifest.plist", manifest) ||
       epsw_add_plist(archive, "Restore.plist", restore))
    {
        goto cleanup;
    }

    if(zip_close(archive) != 0)
    {
        fprintf(stderr, "epsw: %s\n", zip_strerror(archive));
        goto cleanup;
    }

    archive = NULL;

    if(rename(temporary, output) != 0)
    {
        perror("epsw: rename");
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
    plist_free(restore);

    return result;
}

#endif /* IMG4_EPSW_H */
