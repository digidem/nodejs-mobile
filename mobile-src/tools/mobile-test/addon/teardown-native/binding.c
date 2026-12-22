// Teardown gate fixture: holds the kinds of native state a real app's addons
// have open (an env clean-up hook, an async clean-up hook closing a UDP handle
// as udx-native does, threadpool work in flight, and a native thread feeding a
// threadsafe function) so that process.exit() has to tear them all down.
// Each step appends a line to a marker file the gate script checks afterwards.
#define NAPI_VERSION 8
#include <node_api.h>
#include <uv.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK_NAPI(call)                                                     \
  do {                                                                       \
    if ((call) != napi_ok) {                                                 \
      napi_throw_error(env, NULL, "napi call failed: " #call);               \
      return NULL;                                                           \
    }                                                                        \
  } while (0)

typedef struct {
  char marker[1024];
  uv_udp_t udp;
  napi_async_cleanup_hook_handle async_hook;
  napi_async_work work;
  napi_threadsafe_function tsfn;
  uv_thread_t thread;
  int thread_started;
} state_t;

static void mark(state_t* s, const char* line) {
  FILE* f = fopen(s->marker, "a");
  if (f == NULL) return;
  fprintf(f, "%s\n", line);
  fclose(f);
}

static void on_env_cleanup(void* arg) {
  mark((state_t*)arg, "env-cleanup");
}

static void on_udp_closed(uv_handle_t* handle) {
  state_t* s = (state_t*)handle->data;
  mark(s, "async-cleanup");
  napi_remove_async_cleanup_hook(s->async_hook);
}

static void on_async_cleanup(napi_async_cleanup_hook_handle handle, void* arg) {
  state_t* s = (state_t*)arg;
  uv_close((uv_handle_t*)&s->udp, on_udp_closed);
}

static void on_alloc(uv_handle_t* h, size_t size, uv_buf_t* buf) {
  static char slab[2048];
  buf->base = slab;
  buf->len = sizeof(slab);
}

static void on_recv(uv_udp_t* h, ssize_t n, const uv_buf_t* buf,
                    const struct sockaddr* addr, unsigned flags) {}

static void work_execute(napi_env env, void* arg) {
  uv_sleep(500);
}

static void work_complete(napi_env env, napi_status status, void* arg) {
  state_t* s = (state_t*)arg;
  char line[64];
  snprintf(line, sizeof(line), "work-complete status=%d", (int)status);
  mark(s, line);
  napi_delete_async_work(env, s->work);
}

static void tsfn_call_js(napi_env env, napi_value js_cb, void* ctx, void* data) {}

static void tsfn_finalize(napi_env env, void* data, void* hint) {
  state_t* s = (state_t*)data;
  if (s->thread_started) uv_thread_join(&s->thread);
  mark(s, "tsfn-finalized");
}

static void thread_main(void* arg) {
  state_t* s = (state_t*)arg;
  for (;;) {
    // After napi_closing the tsfn must not be touched again, not even released.
    if (napi_call_threadsafe_function(s->tsfn, NULL, napi_tsfn_nonblocking) ==
        napi_closing) {
      return;
    }
    uv_sleep(5);
  }
}

// start(markerPath): open everything; the caller then exits with it all live.
static napi_value start(napi_env env, napi_callback_info info) {
  size_t argc = 1;
  napi_value argv[1];
  CHECK_NAPI(napi_get_cb_info(env, info, &argc, argv, NULL, NULL));

  // Leaked deliberately: the hooks and the tsfn finalizer use it until the
  // environment is gone, and the process outlives it on mobile anyway.
  state_t* s = calloc(1, sizeof(state_t));
  size_t len;
  CHECK_NAPI(napi_get_value_string_utf8(env, argv[0], s->marker,
                                        sizeof(s->marker), &len));
  mark(s, "started");

  CHECK_NAPI(napi_add_env_cleanup_hook(env, on_env_cleanup, s));

  uv_loop_t* loop;
  CHECK_NAPI(napi_get_uv_event_loop(env, &loop));
  struct sockaddr_in addr;
  uv_ip4_addr("127.0.0.1", 0, &addr);
  s->udp.data = s;
  if (uv_udp_init(loop, &s->udp) != 0 ||
      uv_udp_bind(&s->udp, (const struct sockaddr*)&addr, 0) != 0 ||
      uv_udp_recv_start(&s->udp, on_alloc, on_recv) != 0) {
    napi_throw_error(env, NULL, "udp setup failed");
    return NULL;
  }
  CHECK_NAPI(
      napi_add_async_cleanup_hook(env, on_async_cleanup, s, &s->async_hook));

  napi_value name;
  CHECK_NAPI(napi_create_string_utf8(env, "teardown", NAPI_AUTO_LENGTH, &name));
  CHECK_NAPI(napi_create_async_work(env, NULL, name, work_execute,
                                    work_complete, s, &s->work));
  CHECK_NAPI(napi_queue_async_work(env, s->work));

  CHECK_NAPI(napi_create_threadsafe_function(env, NULL, NULL, name, 0, 1, s,
                                             tsfn_finalize, s, tsfn_call_js,
                                             &s->tsfn));
  if (uv_thread_create(&s->thread, thread_main, s) != 0) {
    napi_throw_error(env, NULL, "thread create failed");
    return NULL;
  }
  s->thread_started = 1;
  return NULL;
}

NAPI_MODULE_INIT() {
  napi_value fn;
  if (napi_create_function(env, "start", NAPI_AUTO_LENGTH, start, NULL, &fn) !=
      napi_ok) {
    return NULL;
  }
  napi_set_named_property(env, exports, "start", fn);
  return exports;
}
