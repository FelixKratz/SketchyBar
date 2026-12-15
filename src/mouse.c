#include <Carbon/Carbon.h>
#include "mouse.h"

static const EventTypeSpec mouse_events [] = {
    { kEventClassMouse, kEventMouseUp },
    { kEventClassMouse, kEventMouseDragged },
    { kEventClassMouse, kEventMouseEntered },
    { kEventClassMouse, kEventMouseExited },
    { kEventClassMouse, kEventMouseWheelMoved },
    { kEventClassMouse, kEventMouseScroll }
};

static int carbon_event_translation[] = {
  [kEventMouseUp] = MOUSE_UP,
  [kEventMouseDragged] = MOUSE_DRAGGED,
  [kEventMouseEntered] = MOUSE_ENTERED,
  [kEventMouseExited]  = MOUSE_EXITED,
  [kEventMouseWheelMoved] = MOUSE_SCROLLED,
  [kEventMouseScroll] = MOUSE_SCROLLED
};

static pascal OSStatus mouse_handler(EventHandlerCallRef next, EventRef e, void *data) {
  enum event_type event_type = carbon_event_translation[GetEventKind(e)];

  CGEventRef cg_event = CopyEventCGEvent(e);
  struct event event = { (void *) cg_event, event_type };
  event_post(&event);
  CFRelease(cg_event);

  return CallNextEventHandler(next, e);
}

void mouse_begin(void) {
  InstallEventHandler(GetEventDispatcherTarget(),
                      NewEventHandlerUPP(mouse_handler),
                      GetEventTypeCount(mouse_events),
                      mouse_events, 0, 0);
}

void mouse_scroll_env_vars(struct env_vars* env_vars, int delta, uint32_t modifier, bool continuous) {
  char info[256];
  char delta_str[32];
  char* name = get_modifier_description(modifier);
  snprintf(info, sizeof(info), "{\n"
                               "\t\"delta\": %d,\n"
                               "\t\"modifier\": \"%s\",\n"
                               "\t\"modfier_code\": %u,\n"
                               "\t\"continuous\": %s\n"
                               "}\n",
           delta, name, modifier, continuous ? "true" : "false");
  snprintf(delta_str, sizeof(delta_str), "%d", delta);

  env_vars_init(env_vars);
  env_vars_set(env_vars, string_copy("INFO"), string_copy(info));
  env_vars_set(env_vars, string_copy("SCROLL_DELTA"), string_copy(delta_str));
  env_vars_set(env_vars, string_copy("MODIFIER"), string_copy(name));
}
