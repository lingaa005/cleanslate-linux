#define _GNU_SOURCE
#include "wiper_logic.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <linux/fs.h>
#include <errno.h>

GList* list_physical_devices() {
    GList *list = NULL;
    FILE *fp = fopen("/proc/partitions", "r");
    if (!fp) return NULL;

    char *line = NULL;
    size_t len = 0;
    getline(&line, &len, fp); // Skip header
    getline(&line, &len, fp); // Skip header

    while (getline(&line, &len, fp) != -1) {
        long long blocks;
        char name[64];
        sscanf(line, " %*d %*d %lld %s", &blocks, name);

        if (isdigit(name[strlen(name) - 1])) continue;

        DeviceInfo *dev = g_new(DeviceInfo, 1);
        char dev_path[128];
        snprintf(dev_path, sizeof(dev_path), "/dev/%s", name);
        dev->id = g_strdup(dev_path);
        dev->name = g_strdup(name);
        
        unsigned long long size_bytes = blocks * 1024ULL;
        dev->size = g_strdup_printf("%.2f GB", size_bytes / (1024.0 * 1024.0 * 1024.0));
        
        if (strstr(name, "sd")) dev->type = g_strdup("HDD/SSD");
        else if (strstr(name, "nvme")) dev->type = g_strdup("NVMe SSD");
        else dev->type = g_strdup("USB/Other");

        list = g_list_append(list, dev);
    }
    fclose(fp);
    if (line) free(line);
    return list;
}

void free_device_list(GList *list) {
    g_list_free_full(list, g_free);
}

void secure_wipe_devices(GList *device_paths, WipeProgressCallback callback, gpointer user_data) {
    const size_t buf_size = 4 * 1024 * 1024;
    char *buffer = calloc(1, buf_size);

    for (GList *l = device_paths; l != NULL; l = l->next) {
        const char *path = l->data;
        int fd = open(path, O_WRONLY);
        if (fd < 0) {
            callback(-1.0, g_strdup_printf("Error opening %s", path), user_data);
            continue;
        }

        unsigned long long size = 0;
        ioctl(fd, BLKGETSIZE64, &size);
        
        unsigned long long written = 0;
        while (written < size) {
            ssize_t res = write(fd, buffer, buf_size);
            if (res < 0) {
                callback(-1.0, g_strdup_printf("Write failed on %s", path), user_data);
                break;
            }
            written += res;
            callback((double)written / size, g_strdup_printf("Wiping %s...", path), user_data);
        }
        close(fd);
    }
    free(buffer);
    callback(1.0, "All wiping tasks complete!", user_data);
}
