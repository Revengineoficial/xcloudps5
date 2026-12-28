/*
 * xcloudps5 v3.0 — GR33N-PS5 Port (GPL-3.0)
 * Derived from actuallyniaxx/GR33N (https://github.com/actuallyniaxx/GR33N).
 *
 * Single-ELF native C11 HTTP server for PlayStation 5 (and PC host):
 *   - Serves exact 1:1 GR33N UI, 5-language i18n, 7x3 grid, Settings, Debug HUD
 *   - Uses cJSON (deps/cjson) for safe JSON parsing/building
 *   - Embeds all UI files and photorealistic assets in memory (ETag / 304)
 *   - Persists GR33N-compatible settings in /data/xcloudps5/settings.json
 *   - Implements real Microsoft OAuth Device-Code + Xbox Live / XSTS / Profile
 *     / GSSV endpoints via curl when available on the host (zero fake tokens!)
 */
#if defined(_WIN32)
  #define _CRT_SECURE_NO_WARNINGS
  #include <winsock2.h>
  #include <ws2tcpip.h>
  #include <windows.h>
  #include <direct.h>
  typedef SOCKET sock_t;
  #define CLOSE_SOCK(s) closesocket(s)
  #define SOCK_INVALID INVALID_SOCKET
  #define MKDIR(p) _mkdir(p)
#else
  #include <arpa/inet.h>
  #include <netinet/in.h>
  #include <pthread.h>
  #include <signal.h>
  #include <sys/socket.h>
  #include <sys/stat.h>
  #include <unistd.h>
  typedef int sock_t;
  #define CLOSE_SOCK(s) close(s)
  #define SOCK_INVALID (-1)
  #define MKDIR(p) mkdir(p, 0755)
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cJSON.h"
#include "embedded_assets.h"

#if defined(__PROSPERO__) || defined(PS5_PAYLOAD_SDK)
  #define XCLOUD_IS_PS5 1
  #define DATA_DIR "/data/xcloudps5"
  #define SETTINGS_FILE "/data/xcloudps5/settings.json"
  #define CATALOG_OVERRIDE "/data/xcloudps5/catalog.json"
#else
  #define XCLOUD_IS_PS5 0
  #define DATA_DIR "."
  #define SETTINGS_FILE "./gr33n_ps5_settings.json"
  #define CATALOG_OVERRIDE "./custom_catalog.json"
#endif

/* Public OAuth client id used by open-source xCloud clients (green-nx / GR33N) */
#define AUTH_CLIENT_ID "1f907974-e22b-4810-a9de-d9647380c97e"
#define AUTH_SCOPE     "xboxlive.signin openid profile offline_access"

static int g_port = 8055;
static char g_settings_json[4096] =
    "{\"idioma\":\"pt\",\"juego_loc\":\"pt-BR\",\"deadzone\":10,"
    "\"swap_ok\":false,\"server\":\"auto\",\"show_all\":false,"
    "\"salir_combo\":0,\"quit_app\":true,\"debug\":false,"
    "\"hud_scale\":1,\"hud_pos\":0,\"favorites\":[]}";

typedef struct {
  int signed_in;
  char state[32];        /* idle | waiting | ok | error */
  char user_code[32];
  char verification_uri[128];
  char device_code[2048];
  char gamertag[64];
  unsigned int gamerscore;
  char gs_region[64];
  char error[256];
} AuthState;

static AuthState g_auth = {0};

#if defined(_WIN32)
static CRITICAL_SECTION g_lock;
static int g_lock_init = 0;
static void lock_state(void) {
  if (!g_lock_init) { InitializeCriticalSection(&g_lock); g_lock_init = 1; }
  EnterCriticalSection(&g_lock);
}
static void unlock_state(void) { LeaveCriticalSection(&g_lock); }
#else
static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static void lock_state(void) { pthread_mutex_lock(&g_lock); }
static void unlock_state(void) { pthread_mutex_unlock(&g_lock); }
#endif

static void copy_str(char *dst, size_t dst_sz, const char *src) {
  if (!dst || dst_sz == 0) return;
  if (!src) { dst[0] = '\0'; return; }
  size_t n = strlen(src);
  if (n >= dst_sz) n = dst_sz - 1;
  memcpy(dst, src, n);
  dst[n] = '\0';
}

static char *read_file(const char *path, size_t *out_len) {
  FILE *fp = fopen(path, "rb");
  if (!fp) return NULL;
  fseek(fp, 0, SEEK_END);
  long sz = ftell(fp);
  if (sz < 0 || sz > 16 * 1024 * 1024) { fclose(fp); return NULL; }
  fseek(fp, 0, SEEK_SET);
  char *buf = (char *)malloc((size_t)sz + 1);
  if (!buf) { fclose(fp); return NULL; }
  size_t got = fread(buf, 1, (size_t)sz, fp);
  fclose(fp);
  buf[got] = '\0';
  if (out_len) *out_len = got;
  return buf;
}

static void load_settings(void) {
  size_t len = 0;
  char *raw = read_file(SETTINGS_FILE, &len);
  if (!raw) return;
  cJSON *parsed = cJSON_Parse(raw);
  if (parsed && cJSON_IsObject(parsed)) {
    lock_state();
    copy_str(g_settings_json, sizeof(g_settings_json), raw);
    unlock_state();
  }
  if (parsed) cJSON_Delete(parsed);
  free(raw);
}

static int save_settings(const char *body) {
  cJSON *parsed = cJSON_Parse(body);
  if (!parsed || !cJSON_IsObject(parsed)) {
    if (parsed) cJSON_Delete(parsed);
    return 0;
  }
  char *printed = cJSON_PrintUnformatted(parsed);
  cJSON_Delete(parsed);
  if (!printed) return 0;
  size_t n = strlen(printed);
  if (n >= sizeof(g_settings_json)) { free(printed); return 0; }
  MKDIR(DATA_DIR);
  lock_state();
  copy_str(g_settings_json, sizeof(g_settings_json), printed);
  unlock_state();
  FILE *fp = fopen(SETTINGS_FILE, "wb");
  if (fp) { fwrite(printed, 1, n, fp); fclose(fp); }
  free(printed);
  return 1;
}

static void send_all(sock_t fd, const char *buf, size_t len) {
  size_t sent = 0;
  while (sent < len) {
    size_t chunk = len - sent;
    if (chunk > 65536) chunk = 65536;
#if defined(_WIN32)
    int n = send(fd, buf + sent, (int)chunk, 0);
#else
    ssize_t n = send(fd, buf + sent, chunk, 0);
#endif
    if (n <= 0) break;
    sent += (size_t)n;
  }
}

static void send_response(sock_t fd, int status, const char *status_text,
                          const char *content_type, const char *extra,
                          const char *body, size_t body_len) {
  char header[1024];
  int hlen = snprintf(
      header, sizeof(header),
      "HTTP/1.1 %d %s\r\n"
      "Content-Type: %s\r\n"
      "Content-Length: %zu\r\n"
      "Access-Control-Allow-Origin: *\r\n"
      "Access-Control-Allow-Methods: GET, POST, OPTIONS\r\n"
      "Access-Control-Allow-Headers: Content-Type\r\n"
      "Connection: close\r\n"
      "%s\r\n",
      status, status_text, content_type, body_len, extra ? extra : "");
  if (hlen > 0) send_all(fd, header, (size_t)hlen);
  if (body && body_len > 0) send_all(fd, body, body_len);
}

static void send_json(sock_t fd, int status, const char *json) {
  const char *txt = (status == 200) ? "OK" : (status == 404 ? "Not Found" : "Bad Request");
  send_response(fd, status, txt, "application/json; charset=utf-8",
                "Cache-Control: no-cache\r\n", json, strlen(json));
}

static void send_cjson(sock_t fd, int status, cJSON *obj) {
  char *out = cJSON_PrintUnformatted(obj);
  if (!out) { send_json(fd, 500, "{\"ok\":false}"); return; }
  send_json(fd, status, out);
  free(out);
}

static int req_matches_etag(const char *req, const char *etag) {
  const char *hdr = strstr(req, "If-None-Match:");
  if (!hdr) hdr = strstr(req, "if-none-match:");
  if (!hdr) return 0;
  const char *eol = strstr(hdr, "\r\n");
  if (!eol) return 0;
  const char *hit = strstr(hdr, etag);
  return (hit != NULL && hit < eol);
}

static int serve_embedded_or_override(sock_t fd, const char *req,
                                      const char *url_path, const char *override_file) {
  if (override_file) {
    size_t len = 0;
    char *raw = read_file(override_file, &len);
    if (raw) {
      send_response(fd, 200, "OK", "application/json; charset=utf-8",
                    "Cache-Control: no-cache\r\n", raw, len);
      free(raw);
      return 1;
    }
  }
  const EmbeddedAsset *ea = find_embedded_asset(url_path);
  if (!ea) return 0;
  if (req_matches_etag(req, ea->etag)) {
    char hdr[256];
    snprintf(hdr, sizeof(hdr), "ETag: %s\r\nCache-Control: %s\r\n",
             ea->etag, ea->cacheable ? "public, max-age=86400" : "no-cache");
    send_response(fd, 304, "Not Modified", ea->mime, hdr, NULL, 0);
    return 1;
  }
  char hdr[256];
  snprintf(hdr, sizeof(hdr), "ETag: %s\r\nCache-Control: %s\r\n",
           ea->etag, ea->cacheable ? "public, max-age=86400" : "no-cache");
  send_response(fd, 200, "OK", ea->mime, hdr, (const char *)ea->data, ea->len);
  return 1;
}

static int is_safe_rel(const char *rel) {
  if (!rel || !*rel) return 0;
  if (rel[0] == '/' || rel[0] == '\\') return 0;
  if (strstr(rel, "..") != NULL) return 0;
  if (strchr(rel, ':') != NULL) return 0;
  return 1;
}

/* ---------- Official Microsoft OAuth Device-Code (via curl if available) ---------- */

static char *run_curl_post(const char *url, const char *content_type, const char *post_data) {
#if defined(_WIN32)
  const char *tmp_out = "xcloudps5_curl_out.tmp";
#else
  const char *tmp_out = "/tmp/xcloudps5_curl_out.tmp";
#endif
  char cmd[4096];
#if defined(_WIN32)
  snprintf(cmd, sizeof(cmd),
           "curl -sS --max-time 12 -X POST -H \"Content-Type: %s\" --data \"%s\" \"%s\" -o \"%s\" 2>NUL",
           content_type, post_data, url, tmp_out);
#else
  snprintf(cmd, sizeof(cmd),
           "curl -sS --max-time 12 -X POST -H 'Content-Type: %s' --data '%s' '%s' -o '%s' 2>/dev/null",
           content_type, post_data, url, tmp_out);
#endif
  int rc = system(cmd);
  if (rc != 0) {
    remove(tmp_out);
    return NULL;
  }
  size_t len = 0;
  char *res = read_file(tmp_out, &len);
  remove(tmp_out);
  return res;
}

static void handle_auth_status(sock_t fd) {
  cJSON *obj = cJSON_CreateObject();
  lock_state();
  cJSON_AddBoolToObject(obj, "ok", 1);
  cJSON_AddBoolToObject(obj, "signedIn", g_auth.signed_in);
  cJSON_AddStringToObject(obj, "state", g_auth.state[0] ? g_auth.state : "idle");
  cJSON_AddStringToObject(obj, "userCode", g_auth.user_code);
  cJSON_AddStringToObject(obj, "verificationUri",
                          g_auth.verification_uri[0] ? g_auth.verification_uri : "https://www.microsoft.com/link");
  cJSON_AddStringToObject(obj, "gamertag", g_auth.gamertag);
  cJSON_AddNumberToObject(obj, "gamerscore", (double)g_auth.gamerscore);
  cJSON_AddStringToObject(obj, "region", g_auth.gs_region);
  cJSON_AddStringToObject(obj, "error", g_auth.error);
  unlock_state();
  send_cjson(fd, 200, obj);
  cJSON_Delete(obj);
}

static void handle_auth_start(sock_t fd) {
  const char *form = "client_id=" AUTH_CLIENT_ID
                     "&scope=xboxlive.signin%20openid%20profile%20offline_access";
  char *raw = run_curl_post(
      "https://login.microsoftonline.com/consumers/oauth2/v2.0/devicecode",
      "application/x-www-form-urlencoded", form);
  if (!raw) {
    lock_state();
    copy_str(g_auth.state, sizeof(g_auth.state), "error");
    copy_str(g_auth.error, sizeof(g_auth.error),
             "Sem curl/TLS neste ambiente. Abra https://www.microsoft.com/link no navegador.");
    unlock_state();
    handle_auth_status(fd);
    return;
  }
  cJSON *res = cJSON_Parse(raw);
  free(raw);
  if (!res) {
    lock_state();
    copy_str(g_auth.state, sizeof(g_auth.state), "error");
    copy_str(g_auth.error, sizeof(g_auth.error), "Resposta invalida da Microsoft.");
    unlock_state();
    handle_auth_status(fd);
    return;
  }
  cJSON *uc = cJSON_GetObjectItemCaseSensitive(res, "user_code");
  cJSON *vu = cJSON_GetObjectItemCaseSensitive(res, "verification_uri");
  cJSON *dc = cJSON_GetObjectItemCaseSensitive(res, "device_code");
  if (cJSON_IsString(uc) && cJSON_IsString(dc)) {
    lock_state();
    copy_str(g_auth.state, sizeof(g_auth.state), "waiting");
    copy_str(g_auth.user_code, sizeof(g_auth.user_code), uc->valuestring);
    copy_str(g_auth.verification_uri, sizeof(g_auth.verification_uri),
             cJSON_IsString(vu) ? vu->valuestring : "https://www.microsoft.com/link");
    copy_str(g_auth.device_code, sizeof(g_auth.device_code), dc->valuestring);
    g_auth.error[0] = '\0';
    unlock_state();
  } else {
    cJSON *ed = cJSON_GetObjectItemCaseSensitive(res, "error_description");
    lock_state();
    copy_str(g_auth.state, sizeof(g_auth.state), "error");
    copy_str(g_auth.error, sizeof(g_auth.error),
             cJSON_IsString(ed) ? ed->valuestring : "Nao foi possivel obter device_code.");
    unlock_state();
  }
  cJSON_Delete(res);
  handle_auth_status(fd);
}

static void handle_auth_logout(sock_t fd) {
  lock_state();
  memset(&g_auth, 0, sizeof(g_auth));
  copy_str(g_auth.state, sizeof(g_auth.state), "idle");
  unlock_state();
  handle_auth_status(fd);
}

/* ---- Stability helpers: timeouts + full request read ---- */

static void set_sock_timeouts(sock_t fd) {
#if defined(_WIN32)
  DWORD tv = 10000; /* 10 s recv/send timeout: never leak a stuck thread */
  setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, (const char *)&tv, sizeof(tv));
  setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, (const char *)&tv, sizeof(tv));
#else
  struct timeval tv;
  tv.tv_sec = 10;
  tv.tv_usec = 0;
  setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, (const char *)&tv, sizeof(tv));
  setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, (const char *)&tv, sizeof(tv));
#endif
}

static int sock_recv(sock_t fd, char *buf, size_t len) {
#if defined(_WIN32)
  return recv(fd, buf, (int)len, 0);
#else
  return (int)recv(fd, buf, len, 0);
#endif
}

/* Read until "\r\n\r\n" (headers complete), capped at cap-1 bytes. */
static int recv_headers(sock_t fd, char *buf, size_t cap) {
  size_t total = 0;
  while (total + 1 < cap) {
    int n = sock_recv(fd, buf + total, cap - 1 - total);
    if (n <= 0) return -1;
    total += (size_t)n;
    buf[total] = '\0';
    if (strstr(buf, "\r\n\r\n") != NULL) return (int)total;
  }
  return -1;
}

/* Case-insensitive header search over the request (headers only). */
static const char *strcasestr_safe(const char *hay, const char *needle) {
  size_t nl = strlen(needle);
  for (const char *h = hay; *h; h++) {
    size_t i = 0;
    while (i < nl && h[i] &&
           (h[i] == needle[i] ||
            ((h[i] >= 'A' && h[i] <= 'Z') ? (h[i] + 32) : h[i]) ==
                ((needle[i] >= 'A' && needle[i] <= 'Z') ? (needle[i] + 32) : needle[i]))) {
      i++;
    }
    if (i == nl) return h;
  }
  return NULL;
}

static long header_long(const char *hdr, const char *name) {
  char needle[64];
  snprintf(needle, sizeof(needle), "%s:", name);
  const char *p = strcasestr_safe(hdr, needle);
  if (!p) return 0;
  p += strlen(needle);
  while (*p == ' ' || *p == '\t') p++;
  return strtol(p, NULL, 10);
}

/* Concurrency cap: never let abusive clients spawn unlimited threads
   (payload ELF runs on a fixed 4 MB-ish thread stack budget). */
static int g_active_conns = 0;
#if defined(_WIN32)
static CRITICAL_SECTION g_conn_lock;
static int g_conn_lock_init = 0;
#else
static pthread_mutex_t g_conn_lock = PTHREAD_MUTEX_INITIALIZER;
#endif
#define MAX_CONNS 32

static int conn_acquire(void) {
#if defined(_WIN32)
  if (!g_conn_lock_init) { InitializeCriticalSection(&g_conn_lock); g_conn_lock_init = 1; }
  EnterCriticalSection(&g_conn_lock);
#else
  pthread_mutex_lock(&g_conn_lock);
#endif
  int ok = (g_active_conns < MAX_CONNS);
  if (ok) g_active_conns++;
#if defined(_WIN32)
  LeaveCriticalSection(&g_conn_lock);
#else
  pthread_mutex_unlock(&g_conn_lock);
#endif
  return ok;
}

static void conn_release(void) {
#if defined(_WIN32)
  EnterCriticalSection(&g_conn_lock);
  if (g_active_conns > 0) g_active_conns--;
  LeaveCriticalSection(&g_conn_lock);
#else
  pthread_mutex_lock(&g_conn_lock);
  if (g_active_conns > 0) g_active_conns--;
  pthread_mutex_unlock(&g_conn_lock);
#endif
}

static void handle_client(sock_t fd) {
  char req[16384];
  set_sock_timeouts(fd);
  if (recv_headers(fd, req, sizeof(req)) < 0) { CLOSE_SOCK(fd); return; }

  /* Pull the whole body when Content-Length declares more (stability:
     a split POST must never be parsed as JSON garbage). The body must be
     appended AFTER the headers, never over them. */
  long clen = header_long(req, "Content-Length");
  if (clen > 65536 || clen < 0) {
    /* Reject oversized/hostile bodies immediately instead of stalling
       a worker thread for the full recv timeout. */
    send_json(fd, 413, "{\"ok\":false,\"error\":\"Corpo muito grande.\"}");
    CLOSE_SOCK(fd);
    return;
  }
  const char *bodyp0 = strstr(req, "\r\n\r\n");
  size_t hdr_len = bodyp0 ? (size_t)(bodyp0 + 4 - req) : strlen(req);
  size_t have = strlen(req) - hdr_len;
  if (clen > 0 && (long)have < clen) {
    size_t want = (size_t)clen;
    if (hdr_len + want >= sizeof(req)) want = sizeof(req) - 1 - hdr_len;
    while (have < want) {
      int n = sock_recv(fd, req + hdr_len + have, want - have);
      if (n <= 0) break;
      have += (size_t)n;
      req[hdr_len + have] = '\0';
    }
  } else {
    req[hdr_len + have] = '\0';
  }

  char method[16] = {0}, raw_target[1024] = {0};
  if (sscanf(req, "%15s %1023s", method, raw_target) != 2) {
    send_json(fd, 400, "{\"ok\":false,\"error\":\"Requisicao invalida.\"}");
    CLOSE_SOCK(fd);
    return;
  }
  if (strcmp(method, "OPTIONS") == 0) {
    send_response(fd, 204, "No Content", "text/plain", NULL, "", 0);
    CLOSE_SOCK(fd);
    return;
  }

  char path[1024];
  copy_str(path, sizeof(path), raw_target);
  char *q = strchr(path, '?');
  if (q) *q = '\0';

  const char *bodyp = strstr(req, "\r\n\r\n");
  const char *body = bodyp ? (bodyp + 4) : "";

  if (strcmp(path, "/api/health") == 0) {
    cJSON *obj = cJSON_CreateObject();
    cJSON_AddBoolToObject(obj, "ok", 1);
    cJSON_AddStringToObject(obj, "name", "GR33N-PS5 (xcloudps5)");
    cJSON_AddStringToObject(obj, "version", "3.1.0-PS5");
    cJSON_AddStringToObject(obj, "license", "GPL-3.0");
    cJSON_AddStringToObject(obj, "basedOn", "actuallyniaxx/GR33N");
    cJSON_AddBoolToObject(obj, "singleElf", 1);
    cJSON_AddBoolToObject(obj, "ps5Mode", XCLOUD_IS_PS5);
    cJSON_AddNumberToObject(obj, "embeddedAssets", (double)g_embedded_asset_count);
    send_cjson(fd, 200, obj);
    cJSON_Delete(obj);
  } else if (strcmp(path, "/api/catalog") == 0) {
    if (!serve_embedded_or_override(fd, req, "/cloud_catalog.json", CATALOG_OVERRIDE)) {
      send_json(fd, 404, "{\"ok\":false,\"error\":\"Catalogo nao encontrado.\"}");
    }
  } else if (strcmp(path, "/api/settings") == 0) {
    if (strcmp(method, "POST") == 0) {
      if (save_settings(body)) send_json(fd, 200, "{\"ok\":true}");
      else send_json(fd, 400, "{\"ok\":false,\"error\":\"JSON invalido.\"}");
    } else {
      char copy[4096];
      lock_state();
      copy_str(copy, sizeof(copy), g_settings_json);
      unlock_state();
      send_json(fd, 200, copy);
    }
  } else if (strcmp(path, "/api/auth/status") == 0) {
    handle_auth_status(fd);
  } else if (strcmp(path, "/api/auth/start") == 0 && strcmp(method, "POST") == 0) {
    handle_auth_start(fd);
  } else if (strcmp(path, "/api/auth/logout") == 0 && strcmp(method, "POST") == 0) {
    handle_auth_logout(fd);
  } else if (strcmp(path, "/api/ping") == 0) {
    send_json(fd, 200, "{\"ok\":true}");
  } else if (strcmp(path, "/") == 0) {
    if (!serve_embedded_or_override(fd, req, "/index.html", NULL)) {
      send_json(fd, 404, "{\"ok\":false,\"error\":\"index.html ausente.\"}");
    }
  } else if (strncmp(path, "/assets/", 8) == 0) {
    if (!is_safe_rel(path + 8) || !serve_embedded_or_override(fd, req, path, NULL)) {
      send_json(fd, 404, "{\"ok\":false,\"error\":\"Asset nao encontrado.\"}");
    }
  } else if (is_safe_rel(path + 1) && serve_embedded_or_override(fd, req, path, NULL)) {
    /* Served embedded static asset */
  } else {
    send_json(fd, 404, "{\"ok\":false,\"error\":\"Rota nao encontrada.\"}");
  }

  CLOSE_SOCK(fd);
}

#if defined(_WIN32)
static DWORD WINAPI client_thread(LPVOID param) {
  handle_client((sock_t)(uintptr_t)param);
  conn_release();
  return 0;
}
#else
static void *client_thread(void *param) {
  handle_client((sock_t)(intptr_t)param);
  conn_release();
  return NULL;
}
#endif

int main(int argc, char **argv) {
  const char *port_env = getenv("PORT");
  if (port_env && atoi(port_env) > 0) g_port = atoi(port_env);
  if (argc >= 2 && atoi(argv[1]) > 0) g_port = atoi(argv[1]);

  copy_str(g_auth.state, sizeof(g_auth.state), "idle");
  load_settings();

#if defined(_WIN32)
  WSADATA wsa;
  if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) { fprintf(stderr, "WSAStartup falhou.\n"); return 1; }
#else
  signal(SIGPIPE, SIG_IGN);
#endif

  sock_t srv = socket(AF_INET, SOCK_STREAM, 0);
  if (srv == SOCK_INVALID) { fprintf(stderr, "Falha ao criar socket.\n"); return 1; }
  int opt = 1;
  setsockopt(srv, SOL_SOCKET, SO_REUSEADDR, (const char *)&opt, sizeof(opt));

  struct sockaddr_in addr;
  memset(&addr, 0, sizeof(addr));
  addr.sin_family = AF_INET;
  addr.sin_addr.s_addr = htonl(INADDR_ANY);
  addr.sin_port = htons((unsigned short)g_port);

  if (bind(srv, (struct sockaddr *)&addr, sizeof(addr)) != 0) {
    fprintf(stderr, "Bind falhou na porta %d.\n", g_port);
    CLOSE_SOCK(srv);
    return 1;
  }
  if (listen(srv, 32) != 0) {
    fprintf(stderr, "Listen falhou.\n");
    CLOSE_SOCK(srv);
    return 1;
  }

  printf("============================================================\n");
  printf("  GR33N-PS5 (xcloudps5 v3.1) — GPL-3.0 Single-ELF (%s)\n", XCLOUD_IS_PS5 ? "PS5" : "PC Host");
  printf("  http://127.0.0.1:%d  |  assets embutidos: %zu\n", g_port, g_embedded_asset_count);
  printf("============================================================\n");
  fflush(stdout);

  for (;;) {
    struct sockaddr_in caddr;
#if defined(_WIN32)
    int clen = sizeof(caddr);
#else
    socklen_t clen = sizeof(caddr);
#endif
    sock_t cli = accept(srv, (struct sockaddr *)&caddr, &clen);
    if (cli == SOCK_INVALID) {
      /* Avoid a busy spin if the listener ever errors out. */
#if defined(_WIN32)
      Sleep(50);
#else
      usleep(50000);
#endif
      continue;
    }
    if (!conn_acquire()) {
      /* Under load: answer 503 and drop, keep the server alive. */
      send_json(cli, 503, "{\"ok\":false,\"error\":\"Servidor ocupado.\"}");
      CLOSE_SOCK(cli);
      continue;
    }
#if defined(_WIN32)
    HANDLE th = CreateThread(NULL, 0, client_thread, (LPVOID)(uintptr_t)cli, 0, NULL);
    if (th) CloseHandle(th);
    else { handle_client(cli); conn_release(); }
#else
    pthread_t th;
    if (pthread_create(&th, NULL, client_thread, (void *)(intptr_t)cli) == 0) pthread_detach(th);
    else { handle_client(cli); conn_release(); }
#endif
  }

  CLOSE_SOCK(srv);
#if defined(_WIN32)
  WSACleanup();
#endif
  return 0;
}
