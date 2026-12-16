#include "custom_events.h"

static Boolean event_key_equal(const void* a, const void* b) {
  return strcmp(a, b) == 0;
}

static CFHashCode event_key_hash(const void* key) {
  CFHashCode hash = 5381;
  for (const unsigned char* p = key; *p; p++) hash = hash * 33 + *p;
  return hash;
}

static void custom_event_destroy(struct custom_event* custom_event) {
  CFRelease(custom_event->subscribers);
  if (custom_event->name) free(custom_event->name);
  if (custom_event->notification) free(custom_event->notification);
  free(custom_event);
}

void custom_events_init(struct custom_events* custom_events) {
  // Both indexes borrow the event's strings, avoiding allocations on lookup.
  CFDictionaryKeyCallBacks keys = { .equal = event_key_equal, .hash = event_key_hash };
  custom_events->by_name = CFDictionaryCreateMutable(NULL, 0, &keys, NULL);
  custom_events->by_notification = CFDictionaryCreateMutable(NULL, 0, &keys, NULL);
  custom_events->count = 0;
  custom_events->events = NULL;

  // System Events
  custom_events_append(custom_events, string_copy(COMMAND_SUBSCRIBE_FRONT_APP_SWITCHED), NULL);
  custom_events_append(custom_events, string_copy(COMMAND_SUBSCRIBE_SPACE_CHANGE), NULL);
  custom_events_append(custom_events, string_copy(COMMAND_SUBSCRIBE_DISPLAY_CHANGE), NULL);
  custom_events_append(custom_events, string_copy(COMMAND_SUBSCRIBE_SYSTEM_WOKE), NULL);
  custom_events_append(custom_events, string_copy(COMMAND_SUBSCRIBE_MOUSE_ENTERED), NULL);
  custom_events_append(custom_events, string_copy(COMMAND_SUBSCRIBE_MOUSE_EXITED), NULL);
  custom_events_append(custom_events, string_copy(COMMAND_SUBSCRIBE_MOUSE_CLICKED), NULL);
  custom_events_append(custom_events, string_copy(COMMAND_SUBSCRIBE_MOUSE_SCROLLED), NULL);
  custom_events_append(custom_events, string_copy(COMMAND_SUBSCRIBE_SYSTEM_WILL_SLEEP), NULL);
  custom_events_append(custom_events, string_copy(COMMAND_SUBSCRIBE_MOUSE_ENTERED_GLOBAL), NULL);
  custom_events_append(custom_events, string_copy(COMMAND_SUBSCRIBE_MOUSE_EXITED_GLOBAL), NULL);
  custom_events_append(custom_events, string_copy(COMMAND_SUBSCRIBE_MOUSE_SCROLLED_GLOBAL), NULL);
  custom_events_append(custom_events, string_copy(COMMAND_SUBSCRIBE_VOLUME_CHANGE), NULL);
  custom_events_append(custom_events, string_copy(COMMAND_SUBSCRIBE_BRIGHTNESS_CHANGE), NULL);
  custom_events_append(custom_events, string_copy(COMMAND_SUBSCRIBE_POWER_SOURCE_CHANGE), NULL);
  custom_events_append(custom_events, string_copy(COMMAND_SUBSCRIBE_WIFI_CHANGE), NULL);
  custom_events_append(custom_events, string_copy(COMMAND_SUBSCRIBE_MEDIA_CHANGE), NULL);
  custom_events_append(custom_events, string_copy(COMMAND_SUBSCRIBE_SPACE_WINDOWS_CHANGE), NULL);
}

void custom_events_append(struct custom_events* custom_events, char* name, char* notification) {
  if (custom_events_get(custom_events, name)) {
    free(name);
    free(notification);
    return;
  }

  struct custom_event* event = malloc(sizeof(*event));
  event->name = name;
  event->notification = notification;
  event->flag = custom_events->count < 64 ? 1ULL << custom_events->count : 0;
  event->subscribers = CFArrayCreateMutable(NULL, 0, NULL);

  custom_events->events = realloc(custom_events->events,
                                  sizeof(event) * (custom_events->count + 1));
  custom_events->events[custom_events->count++] = event;
  CFDictionaryAddValue(custom_events->by_name, name, event);
  if (notification) {
    CFDictionaryAddValue(custom_events->by_notification, notification, name);
    workspace_create_custom_observer(&g_workspace_context, notification);
  }
}

struct custom_event* custom_events_get(struct custom_events* custom_events, const char* name) {
  return (struct custom_event*)CFDictionaryGetValue(custom_events->by_name, name);
}

char* custom_events_get_name_for_notification(struct custom_events* custom_events, char* notification) {
  return (char*)CFDictionaryGetValue(custom_events->by_notification, notification);
}

void custom_events_destroy(struct custom_events* custom_events) {
  CFRelease(custom_events->by_name);
  CFRelease(custom_events->by_notification);
  for (int i = 0; i < custom_events->count; i++) {
    custom_event_destroy(custom_events->events[i]);
  }
  free(custom_events->events);
}

void custom_events_serialize(struct custom_events* custom_events, FILE* rsp) {
  fprintf(rsp, "{\n");
  for (int i = 0; i < custom_events->count; i++) {
    char* escaped_name = escape_string(custom_events->events[i]->name);
    char* escaped_notification = escape_string(custom_events->events[i]->notification);
    fprintf(rsp, "\t\"%s\": {\n"
                 "\t\t\"bit\": %llu,\n"
                 "\t\t\"notification\": \"%s\"\n",
                 escaped_name ? escaped_name : "(null)",
                 custom_events->events[i]->flag,
                 escaped_notification ? escaped_notification : "(null)");
    free(escaped_name);
    free(escaped_notification);
    if (i < custom_events->count - 1) fprintf(rsp, "\t},\n");
  }
  fprintf(rsp, "\t}\n}\n");
}
