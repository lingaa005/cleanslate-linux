#ifndef WIPER_LOGIC_H
#define WIPER_LOGIC_H

#include <glib.h>

// Progress callback function pointer type
typedef void (*WipeProgressCallback)(double fraction, const char *status, gpointer user_data);

typedef struct {
    gchar *id;
    gchar *name;
    gchar *type;
    gchar *size;
} DeviceInfo;

// Function declarations remain the same
GList* list_physical_devices();
void free_device_list(GList *list);
void secure_wipe_devices(GList *device_paths, WipeProgressCallback callback, gpointer user_data);

#endif // WIPER_LOGIC_H
