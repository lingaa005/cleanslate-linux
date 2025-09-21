#include <gtk/gtk.h>
#include "wiper_logic.h"

// --- Custom GObject for Device Information ---
// This is the modern, correct way to store data for GTK4 list models.

#define DEVICE_INFO_TYPE (device_info_object_get_type())
G_DECLARE_FINAL_TYPE(DeviceInfoObject, device_info_object, DEVICE, INFO_OBJECT, GObject)

struct _DeviceInfoObject {
    GObject parent_instance;
    char *id;
    char *name;
    char *type;
    char *size;
};

G_DEFINE_TYPE(DeviceInfoObject, device_info_object, G_TYPE_OBJECT)

static void device_info_object_finalize(GObject *object) {
    DeviceInfoObject *self = DEVICE_INFO_OBJECT(object);
    g_free(self->id);
    g_free(self->name);
    g_free(self->type);
    g_free(self->size);
    G_OBJECT_CLASS(device_info_object_parent_class)->finalize(object);
}

static void device_info_object_class_init(DeviceInfoObjectClass *klass) {
    G_OBJECT_CLASS(klass)->finalize = device_info_object_finalize;
}

static void device_info_object_init(DeviceInfoObject *self) {}

DeviceInfoObject* device_info_object_new(DeviceInfo *dev_info) {
    DeviceInfoObject* self = g_object_new(DEVICE_INFO_TYPE, NULL);
    self->id = g_strdup(dev_info->id);
    self->name = g_strdup(dev_info->name);
    self->type = g_strdup(dev_info->type);
    self->size = g_strdup(dev_info->size);
    return self;
}

// --- End of Custom GObject Definition ---


typedef struct {
    GtkStack *stack;
    GtkProgressBar *progress_bar;
    GtkLabel *status_label;
    GListStore *list_store;
    GtkColumnView *column_view;
    GList *selected_devices;
} AppWidgets;


typedef struct {
    double fraction;
    char *status;
    AppWidgets *widgets;
} ProgressData;

static gboolean switch_to_device_view(gpointer user_data) {
    AppWidgets *widgets = user_data;
    gtk_stack_set_visible_child_name(widgets->stack, "devices");
    return G_SOURCE_REMOVE;
}

static gboolean update_progress_in_main_thread(gpointer user_data) {
    ProgressData *data = user_data;
    gtk_progress_bar_set_fraction(data->widgets->progress_bar, data->fraction);
    gtk_label_set_text(data->widgets->status_label, data->status);
    
    if (data->fraction >= 1.0 || data->fraction < 0) {
        g_timeout_add_seconds(3, switch_to_device_view, data->widgets);
    }

    g_free(data->status);
    g_free(data);
    return G_SOURCE_REMOVE;
}

void on_wipe_progress(double fraction, const char *status, gpointer user_data) {
    ProgressData *data = g_new(ProgressData, 1);
    data->fraction = fraction;
    data->status = g_strdup(status);
    data->widgets = user_data;
    g_idle_add(update_progress_in_main_thread, data);
}

static gpointer wipe_thread_func(gpointer data) {
    AppWidgets *widgets = data;
    secure_wipe_devices(widgets->selected_devices, on_wipe_progress, widgets);
    g_list_free_full(widgets->selected_devices, g_free);
    widgets->selected_devices = NULL;
    return NULL;
}

static void on_refresh_button_clicked(GtkButton *button, gpointer user_data) {
    AppWidgets *widgets = user_data;
    g_list_store_remove_all(widgets->list_store);
    
    GList *devices = list_physical_devices();
    for (GList *l = devices; l != NULL; l = l->next) {
        DeviceInfo *dev_info = l->data;
        DeviceInfoObject *dev_obj = device_info_object_new(dev_info);
        g_list_store_append(widgets->list_store, dev_obj);
        g_object_unref(dev_obj);
    }
    free_device_list(devices);
}

static void on_wipe_button_clicked(GtkButton *button, gpointer user_data) {
    AppWidgets *widgets = user_data;
    widgets->selected_devices = NULL;
    
    GtkSelectionModel *selection = gtk_column_view_get_model(widgets->column_view);
    GtkBitset *selected_indices = gtk_selection_model_get_selection(selection);

    if (gtk_bitset_is_empty(selected_indices)) {
        g_print("No devices selected!\n");
        return;
    }
    
    guint n_items = g_list_model_get_n_items(G_LIST_MODEL(widgets->list_store));
    for (guint i = 0; i < n_items; i++) {
        if (gtk_bitset_contains(selected_indices, i)) {
            DeviceInfoObject *dev = g_list_model_get_item(G_LIST_MODEL(widgets->list_store), i);
            widgets->selected_devices = g_list_append(widgets->selected_devices, g_strdup(dev->id));
            g_object_unref(dev);
        }
    }
    
    gtk_stack_set_visible_child_name(widgets->stack, "wiping");
    g_thread_new("wipe_thread", wipe_thread_func, widgets);
    gtk_bitset_unref(selected_indices);
}

static void setup_label(GtkListItemFactory *factory, GtkListItem *list_item) {
    GtkWidget *label = gtk_label_new("");
    gtk_list_item_set_child(list_item, label);
}

static void bind_data(GtkSignalListItemFactory *self, GtkListItem *list_item) {
    GtkLabel *label = GTK_LABEL(gtk_list_item_get_child(list_item));
    DeviceInfoObject *dev = gtk_list_item_get_item(list_item);
    
    const char* property_name = g_object_get_data(G_OBJECT(self), "property");
    
    if (g_strcmp0(property_name, "name") == 0) gtk_label_set_text(label, dev->name);
    else if (g_strcmp0(property_name, "type") == 0) gtk_label_set_text(label, dev->type);
    else if (g_strcmp0(property_name, "size") == 0) gtk_label_set_text(label, dev->size);
}

static GtkColumnViewColumn* create_column(const char* title, const char* property_name) {
    GtkListItemFactory *factory = gtk_signal_list_item_factory_new();
    g_object_set_data(G_OBJECT(factory), "property", (gpointer)property_name);
    g_signal_connect(factory, "setup", G_CALLBACK(setup_label), NULL);
    g_signal_connect(factory, "bind", G_CALLBACK(bind_data), NULL);
    
    GtkColumnViewColumn *col = gtk_column_view_column_new(title, factory);
    return col;
}

static void on_activate(GtkApplication *app, gpointer user_data) {
    GtkBuilder *builder = gtk_builder_new_from_file("resources/main.ui");
    GtkWidget *window = GTK_WIDGET(gtk_builder_get_object(builder, "main_window"));
    gtk_window_set_application(GTK_WINDOW(window), app);

    GtkCssProvider *provider = gtk_css_provider_new();
    gtk_css_provider_load_from_path(provider, "resources/style.css");
    gtk_style_context_add_provider_for_display(gdk_display_get_default(), GTK_STYLE_PROVIDER(provider), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);

    AppWidgets *widgets = g_new(AppWidgets, 1);
    widgets->stack = GTK_STACK(gtk_builder_get_object(builder, "stack"));
    widgets->progress_bar = GTK_PROGRESS_BAR(gtk_builder_get_object(builder, "wiping_progress_bar"));
    widgets->status_label = GTK_LABEL(gtk_builder_get_object(builder, "wiping_status_label"));
    
    GtkScrolledWindow *sw = GTK_SCROLLED_WINDOW(gtk_builder_get_object(builder, "scrolled_window"));
    widgets->column_view = GTK_COLUMN_VIEW(gtk_column_view_new(NULL));
    gtk_scrolled_window_set_child(sw, GTK_WIDGET(widgets->column_view));

    gtk_column_view_append_column(widgets->column_view, create_column("Name", "name"));
    gtk_column_view_append_column(widgets->column_view, create_column("Type", "type"));
    gtk_column_view_append_column(widgets->column_view, create_column("Size", "size"));
    
    widgets->list_store = g_list_store_new(DEVICE_INFO_TYPE);
    GtkSelectionModel *selection_model = GTK_SELECTION_MODEL(gtk_multi_selection_new(G_LIST_MODEL(widgets->list_store)));
    gtk_column_view_set_model(widgets->column_view, selection_model);

    GObject *refresh_button = gtk_builder_get_object(builder, "refresh_button");
    g_signal_connect(refresh_button, "clicked", G_CALLBACK(on_refresh_button_clicked), widgets);
    
    GObject *wipe_button = gtk_builder_get_object(builder, "wipe_button");
    g_signal_connect(wipe_button, "clicked", G_CALLBACK(on_wipe_button_clicked), widgets);

    g_object_unref(builder);
    gtk_widget_show(window);
    on_refresh_button_clicked(NULL, widgets);
}

int main(int argc, char **argv) {
    GtkApplication *app = gtk_application_new("com.example.cleanslategtk", G_APPLICATION_DEFAULT_FLAGS);
    g_signal_connect(app, "activate", G_CALLBACK(on_activate), NULL);
    int status = g_application_run(G_APPLICATION(app), argc, argv);
    g_object_unref(app);
    return status;
}
