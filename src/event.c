#include "event.h"
#include "bar_manager.h"
#include "custom_events.h"
#include "hotload.h"

extern struct bar_manager g_bar_manager;
extern int g_connection;
extern int g_space_management_mode;

static void event_distributed_notification(void* context) {
  bar_manager_handle_notification(&g_bar_manager, context);
}

static void event_application_front_switched(void* context) {
  bar_manager_handle_front_app_switch(&g_bar_manager, context);
}

static void event_space_changed(void* context) {
  bar_manager_handle_space_change(&g_bar_manager, false);
}

static void event_display_changed(void* context) {
  bar_manager_handle_display_change(&g_bar_manager);
}

static void event_display_added(void* context) {
  uint32_t did = (uint32_t)(intptr_t)context;
  bar_manager_display_added(&g_bar_manager, did);
}

static void event_display_removed(void* context) {
  uint32_t did = (uint32_t)(intptr_t)context;
  bar_manager_display_removed(&g_bar_manager, did);
}

static void event_display_moved(void* context) {
  uint32_t did = (uint32_t)(intptr_t)context;
  bar_manager_display_moved(&g_bar_manager, did);
}

static void event_display_resized(void* context) {
  uint32_t did = (uint32_t)(intptr_t)context;
  bar_manager_display_resized(&g_bar_manager, did);
}

static void event_menu_bar_hidden_changed(void* context) {
  bar_manager_resize(&g_bar_manager);
  g_bar_manager.bar_needs_update = true;
  bar_manager_refresh(&g_bar_manager, false);
}

static void event_system_woke(void* context) {
  bar_manager_handle_system_woke(&g_bar_manager);
}

static void event_system_will_sleep(void* context) {
  bar_manager_handle_system_will_sleep(&g_bar_manager);
}

static void event_shell_refresh(void* context) {
  bar_manager_update(&g_bar_manager, false);
}

static void event_animator_refresh(void* context) {
  bar_manager_animator_refresh(&g_bar_manager, (uint64_t)context);
}

static void event_mach_message(void* context) {
  handle_message_mach(context);
}

static void event_mouse_up(void* context) {
  CGPoint point = CGEventGetLocation(context);
  uint32_t wid = get_wid_from_cg_event(context);
  CGEventType type = CGEventGetType(context);
  uint32_t mouse_button_code = CGEventGetIntegerValueField(context, kCGMouseEventButtonNumber);
  uint32_t modifier_keys = CGEventGetFlags(context);

  struct window* window = NULL;
  struct bar_item* bar_item = bar_manager_get_item_by_wid(&g_bar_manager,
                                                          wid,
                                                          &window        );

  if (!bar_item || bar_item->type == BAR_COMPONENT_GROUP) {
    bar_item = bar_manager_get_item_by_point(&g_bar_manager, point, &window);
  }

  struct bar* bar = bar_manager_get_bar_by_wid(&g_bar_manager, wid);
  struct popup* popup = bar_manager_get_popup_by_wid(&g_bar_manager, wid);
  if (!bar_item && !popup && !bar) return;

  CGPoint point_in_window_coords = CGPointZero;
  if (bar_item && window) {
    point_in_window_coords.x = point.x - window->origin.x;
    point_in_window_coords.y = point.y - window->origin.y;
  }

  bar_item_on_click(bar_item,
                    type,
                    mouse_button_code,
                    modifier_keys,
                    point_in_window_coords);

  if (bar_item && bar_item->needs_update)
    bar_manager_refresh(&g_bar_manager, false);
}

static void event_mouse_dragged(void* context) {
  CGPoint point = CGEventGetLocation(context);
  uint32_t wid = get_wid_from_cg_event(context);

  struct window* window = NULL;
  struct bar_item* bar_item = bar_manager_get_item_by_wid(&g_bar_manager,
                                                          wid,
                                                          &window        );

  if (!bar_item || !bar_item->has_slider) return;

  CGPoint point_in_window_coords = CGPointZero;
  if (bar_item && window) {
    point_in_window_coords.x = point.x - window->origin.x;
    point_in_window_coords.y = point.y - window->origin.y;
  }

  bar_item_on_drag(bar_item, point_in_window_coords);

  if (bar_item->needs_update)
    bar_manager_refresh(&g_bar_manager, false);
}

static void event_mouse_entered(void* context) {
  uint32_t wid = get_wid_from_cg_event(context);

  struct bar* bar = bar_manager_get_bar_by_wid(&g_bar_manager, wid);
  if (bar) {
    // Handle global mouse entered event
    if (!bar->mouse_over
        && !bar_manager_mouse_over_any_popup(&g_bar_manager)) {
      bar->mouse_over = true;
      bar_manager_handle_mouse_entered_global(&g_bar_manager);
    }
    return;
  }

  struct popup* popup = bar_manager_get_popup_by_wid(&g_bar_manager, wid);
  if (popup) {
    // Handle global mouse entered event
    if (!popup->mouse_over
        && !bar_manager_mouse_over_any_bar(&g_bar_manager)) {
      popup->mouse_over = true;
      bar_manager_handle_mouse_entered_global(&g_bar_manager);
    }
    return;
  }

  struct bar_item* bar_item = bar_manager_get_item_by_wid(&g_bar_manager,
                                                          wid,
                                                          NULL          );

  // Item windows sit above the bar and popup windows, so the pointer can
  // reach an item without the bar or popup window seeing a crossing. Resolve
  // the global state here too, against the bar or popup under the pointer.
  if (bar_item
      && !bar_manager_mouse_over_any_bar(&g_bar_manager)
      && !bar_manager_mouse_over_any_popup(&g_bar_manager)) {
    CGPoint point = CGEventGetLocation(context);
    struct bar* bar_target = bar_manager_get_bar_by_point(&g_bar_manager,
                                                          point          );
    struct popup* popup_target = bar_target
                                 ? NULL
                                 : bar_manager_get_popup_by_point(&g_bar_manager,
                                                                  point          );
    if (bar_target) bar_target->mouse_over = true;
    if (popup_target) popup_target->mouse_over = true;
    if (bar_target || popup_target)
      bar_manager_handle_mouse_entered_global(&g_bar_manager);
  }

  bar_manager_handle_mouse_entered(&g_bar_manager, bar_item);
}

static void event_mouse_exited(void* context) {
  uint32_t wid = get_wid_from_cg_event(context);

  struct bar* bar = NULL,* bar_target = NULL;
  struct popup* popup,* popup_target = NULL;
  struct window* origin_window = NULL;
  bool over_target = false;

  CGPoint point = CGEventGetLocation(context);
  if ((bar = bar_manager_get_bar_by_wid(&g_bar_manager, wid))) {
    origin_window = &bar->window;
    popup_target = bar_manager_get_popup_by_point(&g_bar_manager,
                                                  point          );
    over_target = (popup_target != NULL);
  }
  else if ((popup = bar_manager_get_popup_by_wid(&g_bar_manager, wid))) {
    origin_window = &popup->window;
    bar_target = bar_manager_get_bar_by_point(&g_bar_manager, point);
    over_target = (bar_target != NULL);
  }

  if (bar || popup) {
    // Handle global mouse exited event
    CGRect frame = origin_window->frame;
    frame.origin = origin_window->origin;
    frame = CGRectInset(frame, 1, 1);

    bool over_origin = CGRectContainsPoint(frame, point);

    if (!over_origin && !over_target) {
      if (bar) bar->mouse_over = false;
      else if (popup) popup->mouse_over = false;
      bar_manager_handle_mouse_exited_global(&g_bar_manager);
    } else if (!over_origin && over_target) {
      if (bar) {
        bar->mouse_over = false;
        if (popup_target) popup_target->mouse_over = true;
      }
      else {
        if (bar_target) bar_target->mouse_over = true;
        if (popup) {
          popup->mouse_over = false;
          bool has_complex_mask
                  = popup->host->update_mask & (UPDATE_MOUSE_EXITED
                                                | UPDATE_EXITED_GLOBAL);
          if (has_complex_mask
              && bar_manager_get_item_by_point(&g_bar_manager, point, NULL)
                  != popup->host) {
            bar_manager_handle_mouse_exited(&g_bar_manager, popup->host);
          }
        }
      }
    }
    return;
  }

  struct window* window = NULL;
  struct bar_item* bar_item = bar_manager_get_item_by_wid(&g_bar_manager,
                                                          wid,
                                                          &window        );

  if (bar_item
      && bar_item->update_mask & UPDATE_EXITED_GLOBAL
      && bar_manager_get_popup_by_point(&g_bar_manager, point)
         == &bar_item->popup) {
    return;
  }
  if (bar_item) bar_manager_handle_mouse_exited(&g_bar_manager, bar_item);

  // Leaving through an item window (a bar item or a popup row): the bar and
  // popup windows saw no crossing, so fire the global exit here once the
  // pointer is outside every bar and popup.
  if (bar_item
      && (bar_manager_mouse_over_any_bar(&g_bar_manager)
          || bar_manager_mouse_over_any_popup(&g_bar_manager))
      && !bar_manager_get_bar_by_point(&g_bar_manager, point)
      && !bar_manager_get_popup_by_point(&g_bar_manager, point)) {
    bar_manager_clear_mouse_over(&g_bar_manager);
    bar_manager_handle_mouse_exited_global(&g_bar_manager);
  }
}

#define SCROLL_TIMEOUT 150000000
static struct scroll_info {
  uint64_t timestamp;
  int delta_y;
  CGPoint point;
  uint32_t wid;
  uint32_t modifier;
} g_scroll_info[2];

static void event_deliver_scroll(struct scroll_info* scroll, bool continuous) {
  uint32_t wid = scroll->wid;
  int scroll_delta = scroll->delta_y;
  uint32_t modifier_keys = scroll->modifier;
  scroll->delta_y = 0;
  struct bar_item* bar_item = bar_manager_get_item_by_wid(&g_bar_manager,
                                                          wid,
                                                          NULL           );

  if (!bar_item || bar_item->type == BAR_COMPONENT_GROUP) {
    bar_item = bar_manager_get_item_by_point(&g_bar_manager, scroll->point, NULL);
  }

  if (!bar_item) {
    struct bar* bar = bar_manager_get_bar_by_wid(&g_bar_manager, wid);
    if (bar) {
      // Handle global mouse scrolled event
      if (bar->mouse_over
          && !bar_manager_mouse_over_any_popup(&g_bar_manager)) {
        bar_manager_handle_mouse_scrolled_global(&g_bar_manager,
                                                 scroll_delta,
                                                 bar->adid,
                                                 modifier_keys,
                                                 continuous              );
      }

      return;
    }

    struct popup* popup = bar_manager_get_popup_by_wid(&g_bar_manager, wid);
    if (popup) {
      // Handle global mouse scrolled event
      if (popup->mouse_over
          && !bar_manager_mouse_over_any_bar(&g_bar_manager)) {
        bar_manager_handle_mouse_scrolled_global(&g_bar_manager,
                                                 scroll_delta,
                                                 popup->adid,
                                                 modifier_keys,
                                                 continuous              );
      }

      return;
    }
  }

  bar_item_on_scroll(bar_item, scroll_delta, modifier_keys, continuous);

  if (bar_item && bar_item->needs_update)
    bar_manager_refresh(&g_bar_manager, false);
}

static void event_mouse_scrolled(void* context) {
  int scroll_delta = CGEventGetIntegerValueField(context,
                       kCGScrollWheelEventDeltaAxis1);
  // Continuous means pixel-based scrolling, not necessarily trackpad hardware.
  bool continuous = CGEventGetIntegerValueField(context,
                      kCGScrollWheelEventIsContinuous) != 0;
  uint64_t event_time = clock_gettime_nsec_np(CLOCK_MONOTONIC_RAW_APPROX);
  struct scroll_info* other = &g_scroll_info[!continuous];

  // A mode that stops producing events must not strand an eligible batch.
  if (other->timestamp + 2*SCROLL_TIMEOUT < event_time) {
    other->delta_y = 0;
  } else if (other->delta_y
             && other->timestamp + SCROLL_TIMEOUT <= event_time) {
    event_deliver_scroll(other, !continuous);
    other->timestamp = clock_gettime_nsec_np(CLOCK_MONOTONIC_RAW_APPROX);
  }

  struct scroll_info* current = &g_scroll_info[continuous];
  if (current->timestamp + 2*SCROLL_TIMEOUT < event_time)
    current->delta_y = 0;

  // Another mode may flush this batch after the pointer has moved.
  current->point = CGEventGetLocation(context);
  current->wid = get_wid_from_cg_event(context);
  current->modifier = CGEventGetFlags(context);
  current->delta_y += scroll_delta;
  if (current->timestamp + SCROLL_TIMEOUT > event_time) return;

  current->timestamp = clock_gettime_nsec_np(CLOCK_MONOTONIC_RAW_APPROX);
  event_deliver_scroll(current, continuous);
}


static void event_volume_changed(void* context) {
  bar_manager_handle_volume_change(&g_bar_manager, *(float*)context);
}

static void event_wifi_changed(void* context) {
  bar_manager_handle_wifi_change(&g_bar_manager, (char*)context);
}

static void event_brightness_changed(void* context) {
  bar_manager_handle_brightness_change(&g_bar_manager, *(float*)context);
}

static void event_power_source_changed(void* context) {
  bar_manager_handle_power_source_change(&g_bar_manager, (char*)context);
}

static void event_media_changed(void* context) {
  bar_manager_handle_media_change(&g_bar_manager, (char*)context);
}

static void event_cover_changed(void* context) {
  bar_manager_handle_media_cover_change(&g_bar_manager, (CGImageRef)context);
}

static void event_space_windows_changed(void* context) {
  bar_manager_handle_space_windows_change(&g_bar_manager, (char*)context);
}

static void event_hotload(void* context) {
  bar_manager_destroy(&g_bar_manager);
  bar_manager_init(&g_bar_manager);
  bar_manager_begin(&g_bar_manager);
  exec_config_file();
}

typedef void callback_type(void*);
static callback_type* event_handler[] = {
  [APPLICATION_FRONT_SWITCHED] = event_application_front_switched,
  [SPACE_CHANGED]              = event_space_changed,
  [DISPLAY_ADDED]              = event_display_added,
  [DISPLAY_REMOVED]            = event_display_removed,
  [DISPLAY_MOVED]              = event_display_moved,
  [DISPLAY_RESIZED]            = event_display_resized,
  [DISPLAY_CHANGED]            = event_display_changed,
  [MOUSE_UP]                   = event_mouse_up,
  [MOUSE_DRAGGED]              = event_mouse_dragged,
  [MOUSE_ENTERED]              = event_mouse_entered,
  [MOUSE_EXITED]               = event_mouse_exited,
  [MOUSE_SCROLLED]             = event_mouse_scrolled,
  [VOLUME_CHANGED]             = event_volume_changed,
  [WIFI_CHANGED]               = event_wifi_changed,
  [BRIGHTNESS_CHANGED]         = event_brightness_changed,
  [POWER_SOURCE_CHANGED]       = event_power_source_changed,
  [MEDIA_CHANGED]              = event_media_changed,
  [COVER_CHANGED]              = event_cover_changed,
  [DISTRIBUTED_NOTIFICATION]   = event_distributed_notification,
  [MENU_BAR_HIDDEN_CHANGED]    = event_menu_bar_hidden_changed,
  [SYSTEM_WOKE]                = event_system_woke,
  [SYSTEM_WILL_SLEEP]          = event_system_will_sleep,
  [SHELL_REFRESH]              = event_shell_refresh,
  [ANIMATOR_REFRESH]           = event_animator_refresh,
  [MACH_MESSAGE]               = event_mach_message,
  [HOTLOAD]                    = event_hotload,
  [SPACE_WINDOWS_CHANGED]      = event_space_windows_changed,
};


void event_execute(struct event* event) {
  if (g_space_management_mode != 1) {
    bar_manager_poll_active_display(&g_bar_manager);
  }
  event_handler[event->type](event->context);
  windows_unfreeze();
}

void event_post(struct event* event) {
  if (event->type == EVENT_TYPE_UNKNOWN) return;

  if (pthread_main_np() == 0) {
    dispatch_sync(dispatch_get_main_queue(), ^{ event_execute(event); });
  } else event_execute(event); 
}
