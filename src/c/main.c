#include <pebble.h>
#include "render.h"
#include "health_watch.h"
enum {
  PREF_KEY = 10,
  WX_KEY,
  MAP_KEY,
  HORIZON_KEY,
  RAIN_KEY,
  HORIZON_V2_KEY,
  PREF_HEALTH_KEY,
  HORIZON_V3_KEY,
  RIDGE_STYLE_KEY,
  COMPLICATIONS_KEY,
  SHARE_HEALTH_KEY,
  SYNC_THEME_KEY
};
static Window *window;
static Layer *display;
static AppTimer *home_timer, *lock_timer, *animation, *ridge_timer;
static Face face = {.prefs = DEFAULT_PREFS, .rain = -1,
                    .complications = DEFAULT_COMPLICATIONS, .comp_health = EMPTY_COMP_HEALTH};
static time_t requested;
static bool share_health;
static bool reconnect_pending;
static bool theme_write_pending;

static void animate(void *unused) {
  animation = NULL;
  if (++face.frame < 16)
    animation = app_timer_register(165, animate, NULL);
  layer_mark_dirty(display);
}
static void burst(void) {
  if (animation)
    app_timer_cancel(animation);
  animation = NULL;
  face.frame = 0;
  if (face.prefs.animate &&
      (face.page == SCOUT || (face.page == RIDGE && face.wx.at && time(NULL) - face.wx.at < 7200)))
    animation = app_timer_register(165, animate, NULL);
}
// Clear the success badge even if animation is off and no minute tick occurs.
static void clear_ridge_notice(void *unused) {
  ridge_timer = NULL;
  face.ridge_notice = false;
  if (face.page == RIDGE)
    layer_mark_dirty(display);
}
static void cancel_ridge_notice(void) {
  if (ridge_timer)
    app_timer_cancel(ridge_timer);
  ridge_timer = NULL;
  face.ridge_notice = false;
}
static bool bridge_metrics_visible(void) {
  if (face.page == SYSTEM) return true;
  if (face.page == COMPLICATIONS)
    for (int i=0;i<COMP_SLOTS;i++)
      if ((face.complications[i]>=COMP_PHONE && face.complications[i]<=COMP_DISK) ||
          (face.complications[i]>=COMP_OMA_CAL && face.complications[i]<COMP_COUNT))
        return true;
  return false;
}
static bool has_native_favorites(void) {
  uint8_t pages[PAGES];
  int count = positions(face.prefs.order, pages);
  for (int i = 0; i < count; i++)
    if (pages[i] == COMPLICATIONS)
      for (int j = 0; j < COMP_SLOTS; j++)
        if (face.complications[j] >= COMP_NATIVE_1 && face.complications[j] <= COMP_NATIVE_5)
          return true;
  return false;
}
static void phone_request(bool weather, bool view, uint8_t favorite) {
  weather = weather && face.prefs.live;
  view = view && face.prefs.follow;
  if (!face.connected) return;
  if (favorite && !has_native_favorites()) favorite = 0;
  if (!weather && !view && !favorite && !reconnect_pending) return;
  DictionaryIterator *out;
  if (app_message_outbox_begin(&out) == APP_MSG_OK) {
    if (reconnect_pending) dict_write_uint8(out, MESSAGE_KEY_Reconnect, 1);
    if (favorite) dict_write_uint8(out, MESSAGE_KEY_FavRefresh, favorite);
    if (weather) dict_write_uint8(out, MESSAGE_KEY_Refresh, 1);
    if (view) {
      dict_write_uint8(out, MESSAGE_KEY_BridgeView, bridge_metrics_visible());
      dict_write_uint8(out, MESSAGE_KEY_WatchPower, (uint8_t)face.battery);
      dict_write_uint8(out, MESSAGE_KEY_WatchCharging, (uint8_t)face.charging);
      dict_write_uint8(out, MESSAGE_KEY_WatchPage, (uint8_t)face.page);
      if (share_health) {
        time_t now = time(NULL);
        time_t today = time_start_of_today();
        if (today <= now &&
            (health_service_metric_accessible(HealthMetricStepCount, today, now) &
             HealthServiceAccessibilityMaskAvailable)) {
          HealthValue steps = health_service_sum_today(HealthMetricStepCount);
          if (steps >= 0) dict_write_int32(out, MESSAGE_KEY_WatchSteps, (int32_t)steps);
        }
        if (health_service_metric_accessible(HealthMetricHeartRateBPM, now, now) &
            HealthServiceAccessibilityMaskAvailable) {
          HealthValue bpm = health_service_peek_current_value(HealthMetricHeartRateBPM);
          if (bpm > 0 && bpm <= 255) dict_write_uint8(out, MESSAGE_KEY_WatchBpm, (uint8_t)bpm);
        }
      }
    }
    if (app_message_outbox_send() == APP_MSG_OK) {
      reconnect_pending = false;
      if (weather) requested = time(NULL);
    }
  }
}
static void paint(Layer *layer, GContext *ctx) {
  time_t now = time(NULL);
  struct tm t = *localtime(&now);
  face.hour = t.tm_hour;
  face.minute = t.tm_min;
  face.now = now;
  face.weekday = t.tm_wday;
  face.day = t.tm_mday;
  face.format24 = clock_is_24h_style();
  face.event_hour = -1;
  time_t event = now < face.wx.rise  ? face.wx.rise
                 : now < face.wx.set ? face.wx.set
                                     : face.wx.tomorrow;
  if (event > now && event - now < 90000) {
    struct tm e = *localtime(&event);
    face.event_hour = e.tm_hour;
    face.event_min = e.tm_min;
  }
  face.heap = heap_bytes_free() / 1024;
  face.steps = -1;
  if (face.page == 1 &&
      (health_service_metric_accessible(HealthMetricStepCount, time_start_of_today(), now) &
       HealthServiceAccessibilityMaskAvailable))
    face.steps = health_service_sum_today(HealthMetricStepCount);
  if (face.page == HEALTH)
    health_read(&face.health, now);
  if (face.page == COMPLICATIONS)
    complication_health_read(&face.comp_health, complication_health_mask(face.complications), now);
  GBitmap *fb = graphics_capture_frame_buffer(ctx);
  if (!fb)
    return;
  GRect b = gbitmap_get_bounds(fb);
  if (b.size.w >= 200 && b.size.h >= 228 && gbitmap_get_format(fb) == GBitmapFormat8Bit)
    draw_face(gbitmap_get_data(fb), gbitmap_get_bytes_per_row(fb), &face);
  graphics_release_frame_buffer(ctx, fb);
}
static void go_home(void *unused) {
  home_timer = NULL;
  face.page = face.prefs.home;
  if (face.page == COMPLICATIONS) face.rotation_step++;
  phone_request(false, true, face.page == COMPLICATIONS ? 2 : 0);
  burst();
  layer_mark_dirty(display);
}
static void unlock(void *unused) { lock_timer = NULL; }
static void cancel_home(void) {
  if (home_timer) {
    app_timer_cancel(home_timer);
    home_timer = NULL;
  }
}
static void tap(AccelAxisType axis, int32_t direction) {
  if (lock_timer || !face.prefs.shake || face.prefs.order < 10)
    return;
  lock_timer = app_timer_register(1250, unlock, NULL);
  cancel_home();
  uint8_t pages[PAGES];
  int count = positions(face.prefs.order, pages);
  for (int i = 0; i < count; i++)
    if (pages[i] == face.page) {
      face.page = pages[(i + 1) % count];
      break;
    }
  if (face.page == COMPLICATIONS) face.rotation_step++;
  phone_request(false, true, face.page == COMPLICATIONS ? 2 : 0);
  burst();
  if (face.page != face.prefs.home && face.prefs.delay)
    home_timer = app_timer_register(1000 * face.prefs.delay, go_home, NULL);
  layer_mark_dirty(display);
}
static void motion(void) {
  if (face.prefs.shake && face.prefs.order >= 10)
    accel_tap_service_subscribe(tap);
  else
    accel_tap_service_unsubscribe();
}
static void battery(BatteryChargeState s) {
  face.battery = s.charge_percent;
  face.charging = s.is_charging;
  layer_mark_dirty(display);
}
static void connect(bool online) {
  if (online == face.connected) return;
  reconnect_pending = online;
  face.connected = online;
  if (reconnect_pending)
    phone_request(true, true, 2);
  layer_mark_dirty(display);
}
static void outbox_failed(DictionaryIterator *it, AppMessageResult reason, void *ctx) {
  // If the link was not ready, piggyback on the next request or minute tick.
  if (face.connected && dict_find(it, MESSAGE_KEY_Reconnect))
    reconnect_pending = true;
}
static void tick(struct tm *t, TimeUnits units) {
  time_t n = time(NULL);
  burst();
  bool wx_due = n < requested || n - requested >= 1800 ||
      ((face.status >= 2 || !face.wx.at) && n - requested >= 600);
  if (face.page == COMPLICATIONS) face.rotation_step++;
  phone_request(wx_due, true, face.page == COMPLICATIONS ? 1 : 0);
  layer_mark_dirty(display);
}
static int number(DictionaryIterator *it, uint32_t key, int fallback) {
  Tuple *v = dict_find(it, key);
  if (!v || (v->type != TUPLE_INT && v->type != TUPLE_UINT))
    return fallback;
  if (v->length == 1)
    return v->type == TUPLE_INT ? v->value->int8 : v->value->uint8;
  if (v->length == 2)
    return v->type == TUPLE_INT ? v->value->int16 : v->value->uint16;
  return v->length == 4 ? v->value->int32 : fallback;
}
#define GET(name, d) number(it, MESSAGE_KEY_##name, d)
// Native data is ephemeral. Accept only bounded, terminated printable text.
static bool favorite_text(DictionaryIterator *it, uint32_t key, char *out, size_t size) {
  Tuple *t = dict_find(it, key);
  if (!t || t->type != TUPLE_CSTRING || !t->length || t->length > size)
    return false;
  const char *s = t->value->cstring;
  if (s[t->length-1] != '\0' || strlen(s) != (size_t)t->length-1)
    return false;
  for (int i = 0; i < t->length-1; i++)
    if (s[i] < 32 || s[i] > 126)
      return false;
  memset(out, 0, size);
  memcpy(out, s, t->length);
  return true;
}
// Independently age each metric; a failed CPU sample does not erase a good one.
static void receive_metric(DictionaryIterator *it, uint32_t key, uint32_t age_key,
                           int *value, int32_t *at, int32_t sync_at) {
  int reading = number(it, key, -1);
  int stamp = number(it, age_key, sync_at);
  time_t now = time(NULL);
  if (reading>=0 && reading<=100 && stamp>0 && stamp<=now+30 &&
      (stamp>=*at || *at>now+30)) {
    *value=reading;
    *at=stamp;
  }
}
static void inbox(DictionaryIterator *it, void *ctx) {
  Settings s = face.prefs;
  s.theme = GET(Theme, s.theme);
  s.home = GET(Home, s.home);
  s.shake = GET(Shake, s.shake);
  s.colon = GET(Colon, s.colon);
  s.delay = GET(Delay, s.delay);
  s.metric = GET(Units, s.metric);
  s.live = GET(Live, s.live);
  s.order = GET(Order, s.order);
  s.animate = GET(Animate, s.animate);
  s.local = GET(Local, s.local);
  s.follow = GET(AutoTheme, s.follow);
  Tuple *note = dict_find(it, MESSAGE_KEY_Note);
  if (note && note->type == TUPLE_CSTRING && note->length <= sizeof s.note) {
    memset(s.note, 0, sizeof s.note);
    memcpy(s.note, note->value->cstring, note->length);
  }
  if (!settings_valid(&s))
    return;
  int health_choice = GET(ShareHealth, -1);
  if (!s.follow || health_choice == 0 || health_choice == 1) {
    bool next = s.follow && health_choice == 1;
    if (next != share_health) {
      share_health = next;
      persist_write_bool(SHARE_HEALTH_KEY, share_health);
    }
  }
  int style = GET(RidgeStyle, face.ridge_style);
  if ((style == RIDGE_LAYERED || style == RIDGE_CLASSIC) && style != face.ridge_style) {
    face.ridge_style = style;
    persist_write_int(RIDGE_STYLE_KEY, style);
  }
  int selected[COMP_SLOTS] = {GET(Comp1, face.complications[0]), GET(Comp2, face.complications[1]),
                              GET(Comp3, face.complications[2])};
  bool slots_ok = true, slots_changed = false;
  for (int i = 0; i < COMP_SLOTS; i++) {
    slots_ok &= selected[i] >= 0 && selected[i] < COMP_COUNT;
    slots_changed |= selected[i] != face.complications[i];
  }
  if (slots_ok && slots_changed) {
    for (int i = 0; i < COMP_SLOTS; i++)
      face.complications[i] = selected[i];
    persist_write_data(COMPLICATIONS_KEY, face.complications, sizeof face.complications);
    complication_health_forget(&face.comp_health);
    memset(face.native, 0, sizeof face.native);
    memset(face.native_state, FAV_WAIT, sizeof face.native_state);
  }
  bool prefs_changed = memcmp(&s, &face.prefs, sizeof s) != 0;
  if (prefs_changed) {
    bool changed = s.shake != face.prefs.shake || (s.order < 10) != (face.prefs.order < 10);
    face.prefs = s;
    uint8_t enabled[PAGES];
    int n = positions(s.order, enabled);
    bool health_enabled = false, comp_enabled = false;
    for (int i = 0; i < n; i++) {
      health_enabled |= enabled[i] == HEALTH;
      comp_enabled |= enabled[i] == COMPLICATIONS;
    }
    if (!comp_enabled) {
      complication_health_forget(&face.comp_health);
      memset(face.native, 0, sizeof face.native);
      memset(face.native_state, FAV_WAIT, sizeof face.native_state);
    }
    if (!health_enabled)
      health_forget(&face.health);
    persist_write_data(PREF_HEALTH_KEY, &s, sizeof s);
    cancel_home();
    go_home(NULL);
    if (changed)
      motion();
    if (!s.follow) {
      memset(&face.synced_theme, 0, sizeof face.synced_theme);
      theme_write_pending = false;
      if (persist_exists(SYNC_THEME_KEY))
        persist_delete(SYNC_THEME_KEY);
      face.sync_at = 0;
      face.phone_charging = false;
      memset(face.sync_note, 0, sizeof face.sync_note);
      memset(face.oma, 0, sizeof face.oma);
      memset(face.catalog, 0, sizeof face.catalog);
      face.cpu_at=face.ram_at=face.storage_at=face.phone_at=0;
    }
    if (!s.live || !s.local) {
      memset(&face.ridge, 0, sizeof face.ridge);
      persist_delete(HORIZON_KEY);
      persist_delete(HORIZON_V2_KEY);
      memset(&face.layers, 0, sizeof face.layers);
      persist_delete(HORIZON_V3_KEY);
      cancel_ridge_notice();
    }
    if (!s.live) {
      face.rain = -1;
      persist_delete(RAIN_KEY);
      memset(&face.wx, 0, sizeof face.wx);
      memset(&face.topo, 0, sizeof face.topo);
      persist_delete(WX_KEY);
      persist_delete(MAP_KEY);
      face.status = 0;
    }
  }
  // Ignore unknown or no-longer-selected favourites. No persistent storage.
  int favorite = GET(FavIndex, -1);
  if (favorite >= 0 && favorite < NATIVE_COUNT) {
    bool chosen = false;
    uint8_t enabled[PAGES];
    int n = positions(s.order, enabled);
    bool active = false;
    for (int i = 0; i < n; ++i) active |= enabled[i] == COMPLICATIONS;
    for (int i = 0; i < COMP_SLOTS; i++)
      chosen |= face.complications[i] == COMP_NATIVE_1 + favorite;
    if (active && chosen) {
      NativeReading reading = {.until = GET(FavUntil, 0)};
      if (favorite_text(it, MESSAGE_KEY_FavLabel, reading.label, sizeof reading.label) &&
          favorite_text(it, MESSAGE_KEY_FavValue, reading.value, sizeof reading.value)) {
        int state = GET(FavState, reading.until > 0 ? FAV_READY : FAV_WAIT);
        if (state >= 0 && state < FAV_STATE_COUNT) {
          face.native[favorite] = reading;
          face.native_state[favorite] = state;
        }
      } else {
        memset(&face.native[favorite], 0, sizeof face.native[favorite]);
        face.native_state[favorite] = FAV_WAIT;
      }
    }
  }
  if (s.follow && dict_find(it, MESSAGE_KEY_SyncAt)) {
    face.sync_at = GET(SyncAt, 0);
    if (face.sync_at > 0) {
      receive_metric(it,MESSAGE_KEY_PhonePower,MESSAGE_KEY_PhoneAt,&face.phone,&face.phone_at,face.sync_at);
      receive_metric(it,MESSAGE_KEY_Storage,MESSAGE_KEY_StorageAt,&face.storage,&face.storage_at,face.sync_at);
      receive_metric(it,MESSAGE_KEY_Cpu,MESSAGE_KEY_CpuAt,&face.cpu,&face.cpu_at,face.sync_at);
      receive_metric(it,MESSAGE_KEY_Ram,MESSAGE_KEY_RamAt,&face.ram,&face.ram_at,face.sync_at);
      face.phone_charging = GET(PhoneCharging, 0) == 1;
      Tuple *pal = dict_find(it, MESSAGE_KEY_SyncPalette);
      const uint8_t *colors = pal && pal->type == TUPLE_BYTE_ARRAY && pal->length == PALETTE_BYTES
          ? pal->value->data : NULL;
      SyncedTheme theme;
      if (synced_theme_from_packet(&theme, GET(SyncTheme, -1), colors) &&
          memcmp(&face.synced_theme, &theme, sizeof theme) != 0) {
        face.synced_theme = theme;
        theme_write_pending = true;
      }
      if (theme_write_pending)
        theme_write_pending = persist_write_data(SYNC_THEME_KEY, &face.synced_theme,
                                                sizeof face.synced_theme) != sizeof face.synced_theme;
      Tuple *snote = dict_find(it, MESSAGE_KEY_SyncNote);
      if (snote && snote->type == TUPLE_CSTRING && snote->length <= sizeof face.sync_note) {
        memset(face.sync_note, 0, sizeof face.sync_note);
        memcpy(face.sync_note, snote->value->cstring, snote->length);
      }
    } else {
      face.phone_charging = false;
      memset(face.sync_note, 0, sizeof face.sync_note);
      face.cpu_at=face.ram_at=face.storage_at=face.phone_at=0;
    }
  }
  Tuple *catalog = dict_find(it, MESSAGE_KEY_OmaCatalog);
  if (s.follow && catalog && catalog->type == TUPLE_BYTE_ARRAY)
    catalog_receive(&face, catalog->value->data, catalog->length);
  int oma = GET(OmaIndex, -1);
  if (s.follow && oma >= 0 && oma < OMA_COUNT) {
    NativeReading reading = {.until = GET(OmaUntil, 0)};
    if (favorite_text(it, MESSAGE_KEY_OmaLabel, reading.label, sizeof reading.label) &&
        favorite_text(it, MESSAGE_KEY_OmaValue, reading.value, sizeof reading.value)) {
      face.oma[oma] = reading;
    } else {
      memset(&face.oma[oma], 0, sizeof face.oma[oma]);
    }
  }
  if (!prefs_changed && ((slots_ok && slots_changed) || health_choice == 0 || health_choice == 1))
    phone_request(false, true, face.page == COMPLICATIONS ? 2 : 0);
  bool new_scene = false;
  if (s.live) {
    face.status = GET(Status, face.status);
    if (GET(Weather, 0)) {
      Weather w = {GET(At, 0),       GET(Rise, 0),     GET(Set, 0),
                   GET(NextRise, 0), GET(Temp, -9999), GET(Weather, 0) - 1};
      if (w.at > 0 && w.celsius >= -1000 && w.celsius <= 800 && w.code >= 0 && w.code <= 99) {
        face.wx = w;
        new_scene = true;
        face.rain = GET(Rain, -1);
        persist_write_int(RAIN_KEY, face.rain);
        persist_write_data(WX_KEY, &face.wx, sizeof face.wx);
      }
    }
    Tuple *g = dict_find(it, MESSAGE_KEY_Grid);
    int stamp = GET(GridAt, 0);
    if (g && g->type == TUPLE_BYTE_ARRAY && g->length == sizeof face.topo.m && stamp > 0) {
      memcpy(face.topo.m, g->value->data, sizeof face.topo.m);
      face.topo.at = stamp;
      persist_write_data(MAP_KEY, &face.topo, sizeof face.topo);
    }
    Tuple *ridge = dict_find(it, MESSAGE_KEY_Ridge);
    Tuple *layers = dict_find(it, MESSAGE_KEY_RidgeLayers);
    int stamp2 = GET(RidgeAt, 0);
    bool ridge_received = false;
    if (s.local && stamp2 > 0) {
      // Keep the verified classic cache and the new tracks independently.
      if (ridge && ridge->type == TUPLE_BYTE_ARRAY && ridge->length == sizeof face.ridge.y &&
          horizon_valid(ridge->value->data)) {
        memcpy(face.ridge.y, ridge->value->data, sizeof face.ridge.y);
        face.ridge.at = stamp2;
        persist_write_data(HORIZON_V2_KEY, &face.ridge, sizeof face.ridge);
        ridge_received = true;
      }
      if (layers && layers->type == TUPLE_BYTE_ARRAY && layers->length == sizeof face.layers.y &&
          layered_horizon_valid(layers->value->data)) {
        memcpy(face.layers.y, layers->value->data, sizeof face.layers.y);
        face.layers.at = stamp2;
        persist_write_data(HORIZON_V3_KEY, &face.layers, sizeof face.layers);
        ridge_received = true;
      }
    }
    if (ridge_received) {
      cancel_ridge_notice();
      face.ridge_notice = true;
      ridge_timer = app_timer_register(5000, clear_ridge_notice, NULL);
      if (!ridge_timer)
        face.ridge_notice = false;
      new_scene = true;
    }
    if (dict_find(it, MESSAGE_KEY_Status))
      requested = time(NULL);
  }
  if (new_scene && face.page == RIDGE)
    burst();
  layer_mark_dirty(display);
}
static void init(void) {
  Settings s = DEFAULT_PREFS;
  if (persist_read_data(PREF_HEALTH_KEY, &s, sizeof s) == sizeof s && settings_valid(&s)) {
    face.prefs = s;
  } else {
    uint8_t previous[46];
    int bytes = persist_read_data(PREF_KEY, previous, sizeof previous);
    if (settings_import_legacy(&s, previous, bytes))
      face.prefs = s;
  }
  SyncedTheme theme;
  if (face.prefs.follow && persist_read_data(SYNC_THEME_KEY, &theme, sizeof theme) == sizeof theme &&
      synced_theme_valid(&theme))
    face.synced_theme = theme;
  share_health = face.prefs.follow && persist_exists(SHARE_HEALTH_KEY) &&
                 persist_read_bool(SHARE_HEALTH_KEY);
  uint8_t slots[COMP_SLOTS];
  if (persist_read_data(COMPLICATIONS_KEY, slots, sizeof slots) == sizeof slots &&
      complications_valid(slots))
    memcpy(face.complications, slots, sizeof slots);
  if (persist_exists(RIDGE_STYLE_KEY) && persist_read_int(RIDGE_STYLE_KEY) == RIDGE_CLASSIC)
    face.ridge_style = RIDGE_CLASSIC;
  if (face.prefs.live) {
    // The original cached tracks used different scale and offsets. Force a
    // fresh horizon with the new projection, leaving the weather and Topo intact.
    if (persist_exists(HORIZON_KEY))
      persist_delete(HORIZON_KEY);
    if (face.prefs.local &&
        (persist_read_data(HORIZON_V2_KEY, &face.ridge, sizeof face.ridge) != sizeof face.ridge ||
         !horizon_valid(face.ridge.y)))
      memset(&face.ridge, 0, sizeof face.ridge);
    if (face.prefs.local && (persist_read_data(HORIZON_V3_KEY, &face.layers, sizeof face.layers) !=
                                 sizeof face.layers ||
                             !layered_horizon_valid(face.layers.y)))
      memset(&face.layers, 0, sizeof face.layers);
    if (persist_exists(RAIN_KEY))
      face.rain = persist_read_int(RAIN_KEY);
    persist_read_data(WX_KEY, &face.wx, sizeof face.wx);
    persist_read_data(MAP_KEY, &face.topo, sizeof face.topo);
  }
  face.page = face.prefs.home;
  requested = time(NULL) - 1500;
  window = window_create();
  window_set_background_color(window, GColorBlack);
  Layer *root = window_get_root_layer(window);
  display = layer_create(layer_get_bounds(root));
  layer_set_update_proc(display, paint);
  layer_add_child(root, display);
  battery(battery_state_service_peek());
  face.connected = connection_service_peek_pebble_app_connection();
  app_message_register_inbox_received(inbox);
  app_message_register_outbox_failed(outbox_failed);
  app_message_open(1024, 192);
  connection_service_subscribe((ConnectionHandlers){.pebble_app_connection_handler = connect});
  battery_state_service_subscribe(battery);
  tick_timer_service_subscribe(MINUTE_UNIT, tick);
  if (face.prefs.shake)
    motion();
  window_stack_push(window, false);
  burst();
}
static void deinit(void) {
  if (animation)
    app_timer_cancel(animation);
  cancel_home();
  cancel_ridge_notice();
  if (lock_timer)
    app_timer_cancel(lock_timer);
  if (face.prefs.shake)
    accel_tap_service_unsubscribe();
  app_message_deregister_callbacks();
  tick_timer_service_unsubscribe();
  connection_service_unsubscribe();
  battery_state_service_unsubscribe();
  layer_destroy(display);
  window_destroy(window);
}
int main(void) {
  init();
  app_event_loop();
  deinit();
}
