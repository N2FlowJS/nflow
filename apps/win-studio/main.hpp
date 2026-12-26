#ifndef NFLOW_WIN_STUDIO_MAIN_HPP
#define NFLOW_WIN_STUDIO_MAIN_HPP

#ifdef _WIN32

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <windows.h>
#include <shellapi.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "components/ui.hpp"
#include "nflow.h"
extern "C" {
#include "http.h"
#include "json.h"
}

namespace win_studio {

enum {
  ID_TAB_0 = 200,
  ID_TAB_1 = 201,
  ID_TAB_2 = 202,
  ID_TAB_3 = 203,
  ID_TAB_4 = 204,
  ID_BTN_REFRESH = 101,
  ID_BTN_OPEN_WEB = 102,
  ID_BTN_CLEAR_CACHE = 103,
  ID_BTN_THEME = 104,
  ID_EDIT_URL = 105,
  ID_EDIT_OUT = 106,
  ID_BTN_CHECK_UPDATE = 107,
  ID_BTN_APPLY_URL = 108,
  ID_TIMER_STATS = 301
};

struct State {
  std::string url = "http://127.0.0.1:8787";
  std::string host = "127.0.0.1";
  uint16_t port = 8787;
  bool dark = false;
  bool online = false;
  int active_tab = 0;

  std::string raw_health;
  std::string raw_stats;
  std::string raw_providers;
  std::string raw_traces;
  std::string raw_prompts;
  std::string raw_config;
  std::string status_msg = "Connecting to nflowd...";

  std::string kpi_requests = "—";
  std::string kpi_cache_hit = "—";
  std::string kpi_tokens = "—";
  std::string kpi_providers = "—";

  HWND hwnd = nullptr;
  HWND tab_btns[5] = {};
  HWND btn_open_web = nullptr;
  HWND btn_update = nullptr;
  HWND btn_theme = nullptr;
  HWND btn_refresh = nullptr;
  HWND btn_clear_cache = nullptr;
  HWND btn_apply_url = nullptr;
  HWND lbl_url = nullptr;
  HWND edit_url = nullptr;
  HWND edit_out = nullptr;
  ui::Theme theme;

  std::string http_get(const char *path) {
    nflow_http_response_t res;
    std::memset(&res, 0, sizeof(res));
    nflow_status_t st = nflow_http_request(host.c_str(), port, "GET", path, nullptr, nullptr,
                                           "application/json", nullptr, 0, 2500, &res);
    std::string out = (st == NFLOW_OK && res.body) ? std::string(res.body, res.body_len) : "";
    nflow_http_response_free(&res);
    return out;
  }

  static std::string extract_num_str(const std::string &json, const char *key) {
    std::string needle = std::string("\"") + key + "\":";
    size_t pos = json.find(needle);
    if (pos == std::string::npos) return "—";
    pos += needle.size();
    while (pos < json.size() && (json[pos] == ' ' || json[pos] == '\t')) pos++;
    size_t end = pos;
    while (end < json.size() &&
           ((json[end] >= '0' && json[end] <= '9') || json[end] == '.' || json[end] == '-')) {
      end++;
    }
    return end > pos ? json.substr(pos, end - pos) : "—";
  }

  static std::string normalize_crlf(const std::string &s) {
    std::string out;
    out.reserve(s.size() + 64);
    for (size_t i = 0; i < s.size(); i++) {
      if (s[i] == '\n' && (i == 0 || s[i - 1] != '\r')) out.push_back('\r');
      out.push_back(s[i]);
    }
    return out;
  }

  void sync_url_from_edit() {
    if (!edit_url) return;
    char ubuf[256] = {0};
    GetWindowTextA(edit_url, ubuf, sizeof(ubuf) - 1);
    if (ubuf[0]) {
      char h[128] = "127.0.0.1";
      uint16_t p = 8787;
      if (nflow_parse_http_url(ubuf, h, sizeof(h), &p, nullptr, 0)) {
        url = ubuf;
        host = h;
        port = p;
      }
    }
  }

  void render_active_tab() {
    if (!edit_out) return;
    std::string text;
    if (!online) {
      text = "Cannot reach nflowd at " + url +
             "\r\n\r\nStart the gateway with:\r\n  nflowd.exe --port " +
             std::to_string(port) + " --nbase-url http://127.0.0.1:1307\r\n";
    } else if (active_tab == 0) {
      text = "[Readiness]\r\n" + normalize_crlf(raw_health) +
             "\r\n\r\n[Gateway Stats]\r\n" + normalize_crlf(raw_stats);
    } else if (active_tab == 1) {
      text = "[Providers & Circuit Breakers]\r\n" +
             (raw_providers.empty() ? std::string("(no providers returned)") : normalize_crlf(raw_providers));
    } else if (active_tab == 2) {
      text = "[Recent Traces]\r\n" +
             (raw_traces.empty() ? std::string("(no traces recorded)") : normalize_crlf(raw_traces));
    } else if (active_tab == 3) {
      text = "[Prompts & Evals]\r\n" +
             (raw_prompts.empty() ? std::string("(no prompts loaded)") : normalize_crlf(raw_prompts));
    } else {
      text = "[Active Configuration]\r\n" +
             (raw_config.empty() ? std::string("(config unavailable)") : normalize_crlf(raw_config)) +
             "\r\n\r\n[MCP Agent Config (%LOCALAPPDATA%\\nflow\\mcp.json)]\r\n"
             "{\r\n"
             "  \"mcpServers\": {\r\n"
             "    \"nflow\": {\r\n"
             "      \"command\": \"nflow-mcp.exe\",\r\n"
             "      \"args\": [\"--url\", \"" + url + "\"]\r\n"
             "    }\r\n"
             "  }\r\n"
             "}\r\n";
    }
    int needed = MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, nullptr, 0);
    if (needed > 0) {
      std::wstring wtext(static_cast<size_t>(needed), L'\0');
      MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, wtext.data(), needed);
      SetWindowTextW(edit_out, wtext.c_str());
    }
  }

  void refresh() {
    sync_url_from_edit();
    raw_health = http_get("/api/health/full");
    raw_stats = http_get("/api/stats");
    online = !raw_stats.empty();
    if (online) {
      raw_providers = http_get("/api/providers");
      raw_traces = http_get("/api/traces?limit=25");
      raw_prompts = http_get("/api/prompts");
      raw_config = http_get("/api/config");

      kpi_requests = extract_num_str(raw_stats, "requests_total");
      if (kpi_requests == "—") kpi_requests = extract_num_str(raw_stats, "total_requests");
      kpi_cache_hit = extract_num_str(raw_stats, "cache_hit_rate");
      if (kpi_cache_hit != "—") kpi_cache_hit += "%";
      kpi_tokens = extract_num_str(raw_stats, "tokens_saved");
      if (kpi_tokens == "—") kpi_tokens = extract_num_str(raw_stats, "prompt_tokens");
      size_t pcount = 0, pos = 0;
      while ((pos = raw_providers.find("\"name\":", pos)) != std::string::npos) {
        pcount++;
        pos += 7;
      }
      kpi_providers = std::to_string(pcount);
      status_msg = "Connected to " + url + "  |  Auto-refresh every 10s";
    } else {
      kpi_requests = kpi_cache_hit = kpi_tokens = kpi_providers = "—";
      status_msg = "Gateway offline at " + url + "  |  Start nflowd.exe and click Refresh";
    }
    render_active_tab();
    if (hwnd) InvalidateRect(hwnd, nullptr, TRUE);
  }
};

static State *g_state = nullptr;

inline void layout_controls(HWND hwnd, int w, int h) {
  if (!g_state || w < 200 || h < 200) return;
  State *s = g_state;
  const int cw = w - 44;

  // Header action buttons (right side of 64px header)
  if (s->btn_theme) MoveWindow(s->btn_theme, w - 84, 21, 64, 30, TRUE);
  if (s->btn_update) MoveWindow(s->btn_update, w - 182, 21, 90, 30, TRUE);
  if (s->btn_open_web) MoveWindow(s->btn_open_web, w - 294, 21, 104, 30, TRUE);

  // Tab bar buttons (y = 76)
  for (int i = 0; i < 5; i++) {
    if (s->tab_btns[i]) MoveWindow(s->tab_btns[i], 22 + i * 116, 76, 110, 30, TRUE);
  }

  // Right toolbar actions in tab bar row
  if (s->btn_clear_cache) MoveWindow(s->btn_clear_cache, w - 118, 76, 96, 30, TRUE);
  if (s->btn_refresh) MoveWindow(s->btn_refresh, w - 208, 76, 82, 30, TRUE);

  // URL bar & main content editor inside card
  const bool is_ov = (s->active_tab == 0);
  const int card_y = is_ov ? 270 : 178;
  const int card_h = (h - 40) - card_y;
  const int show_url = (s->active_tab == 4) ? SW_SHOW : SW_HIDE;
  if (s->lbl_url) {
    ShowWindow(s->lbl_url, show_url);
    MoveWindow(s->lbl_url, 40, card_y + 18, 92, 22, TRUE);
  }
  if (s->edit_url) {
    ShowWindow(s->edit_url, show_url);
    MoveWindow(s->edit_url, 134, card_y + 15, cw - 230 > 160 ? cw - 230 : 160, 26, TRUE);
  }
  if (s->btn_apply_url) {
    ShowWindow(s->btn_apply_url, show_url);
    MoveWindow(s->btn_apply_url, 22 + cw - 88, card_y + 14, 72, 28, TRUE);
  }
  const int edit_top = (s->active_tab == 4) ? (card_y + 52) : (card_y + 14);
  const int edit_h = (card_y + card_h - 14) - edit_top;
  if (s->edit_out) {
    MoveWindow(s->edit_out, 36, edit_top, cw - 28 > 100 ? cw - 28 : 100, edit_h > 80 ? edit_h : 80, TRUE);
  }
  (void)hwnd;
}

inline void paint_kpi_card(HDC hdc, int x, int y, int w, int h, const char *label,
                           const char *value, const ui::Theme &t) {
  ui::draw_card(hdc, x, y, w, h, t);
  HGDIOBJ old_font = SelectObject(hdc, t.font_bold);
  SetBkMode(hdc, TRANSPARENT);
  SetTextColor(hdc, t.muted);
  RECT rl = {x + 16, y + 14, x + w - 12, y + 32};
  DrawTextA(hdc, label, -1, &rl, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

  SelectObject(hdc, t.font_title);
  SetTextColor(hdc, t.navy_text);
  RECT rv = {x + 16, y + 34, x + w - 12, y + h - 12};
  DrawTextA(hdc, value, -1, &rv, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
  SelectObject(hdc, old_font);
}

inline void paint_main(HWND hwnd) {
  if (!g_state) return;
  State &s = *g_state;
  PAINTSTRUCT ps;
  HDC hdc = BeginPaint(hwnd, &ps);
  RECT cli;
  GetClientRect(hwnd, &cli);

  // Background + top N2FlowJS tricolor stripe
  FillRect(hdc, &cli, s.theme.br_bg);
  ui::draw_stripe(hdc, cli.right, s.theme);

  // Header bar (y = 4..68)
  RECT hdr = {0, 4, cli.right, 68};
  FillRect(hdc, &hdr, s.theme.br_white);
  HPEN line_pen = CreatePen(PS_SOLID, 1, s.theme.border);
  HGDIOBJ old_pen = SelectObject(hdc, line_pen);
  MoveToEx(hdc, 0, 68, nullptr);
  LineTo(hdc, cli.right, 68);
  MoveToEx(hdc, 0, 114, nullptr);
  LineTo(hdc, cli.right, 114);
  MoveToEx(hdc, 0, cli.bottom - 28, nullptr);
  LineTo(hdc, cli.right, cli.bottom - 28);
  SelectObject(hdc, old_pen);
  DeleteObject(line_pen);

  // Brand icon + title + subtitle
  HICON hico = LoadIconA(GetModuleHandleA(nullptr), MAKEINTRESOURCEA(1));
  if (hico) DrawIconEx(hdc, 20, 18, hico, 34, 34, 0, nullptr, DI_NORMAL);
  SetBkMode(hdc, TRANSPARENT);
  HGDIOBJ old_font = SelectObject(hdc, s.theme.font_title);
  SetTextColor(hdc, s.theme.navy_text);
  TextOutA(hdc, 64, 16, "nflow Studio", 12);

  SelectObject(hdc, s.theme.font_mono);
  SetTextColor(hdc, s.theme.muted);
  char sub[160];
  std::snprintf(sub, sizeof(sub), "v%s  |  C11 AI Gateway  |  %s:%u",
                NFLOW_VERSION_STR, s.host.c_str(), static_cast<unsigned int>(s.port));
  TextOutA(hdc, 64, 40, sub, static_cast<int>(std::strlen(sub)));

  // Status badge positioned cleanly to the left of the header buttons
  RECT badge = {cli.right - 462, 21, cli.right - 306, 51};
  if (badge.left > 290) {
    if (s.online) {
      ui::draw_badge(hdc, badge, "GATEWAY RUNNING", s.theme);
    } else {
      HBRUSH br = CreateSolidBrush(s.dark ? RGB(127, 29, 29) : RGB(254, 242, 242));
      HPEN pen = CreatePen(PS_SOLID, 1, s.dark ? RGB(220, 38, 38) : RGB(252, 165, 165));
      FillRect(hdc, &badge, br);
      HGDIOBJ op = SelectObject(hdc, pen);
      HGDIOBJ ob = SelectObject(hdc, GetStockObject(NULL_BRUSH));
      Rectangle(hdc, badge.left, badge.top, badge.right, badge.bottom);
      SelectObject(hdc, ob);
      SelectObject(hdc, op);
      DeleteObject(br);
      DeleteObject(pen);
      SelectObject(hdc, s.theme.font_bold);
      SetTextColor(hdc, s.dark ? RGB(252, 165, 165) : RGB(185, 28, 28));
      RECT copy = badge;
      DrawTextA(hdc, "OFFLINE", -1, &copy, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
  }

  // Section heading
  const char *titles[5] = {
      "Gateway Overview & Administration",
      "Providers & Circuit Breakers",
      "Traces & Observability",
      "Prompts & Evaluations",
      "Configuration & MCP Agent"
  };
  const char *subs[5] = {
      "Live metrics, semantic cache status, readiness checks, and GitHub Release updates.",
      "Inspect configured upstream LLM providers, latency, and circuit-breaker health.",
      "Recent gateway request traces, token usage, and nbase semantic cache lookups.",
      "Inspect versioned prompt templates and evaluation metadata served by nflowd.",
      "Manage nflowd endpoint URL and copy ready-to-use MCP client configuration."
  };
  SelectObject(hdc, s.theme.font_title);
  SetTextColor(hdc, s.theme.navy_text);
  TextOutA(hdc, 22, 126, titles[s.active_tab], static_cast<int>(std::strlen(titles[s.active_tab])));
  SelectObject(hdc, s.theme.font_ui);
  SetTextColor(hdc, s.theme.muted);
  TextOutA(hdc, 22, 150, subs[s.active_tab], static_cast<int>(std::strlen(subs[s.active_tab])));

  const int cw = cli.right - 44;
  if (s.active_tab == 0) {
    const int gap = 12;
    const int kw = (cw - gap * 3) / 4;
    paint_kpi_card(hdc, 22 + 0 * (kw + gap), 178, kw, 76, "REQUESTS", s.kpi_requests.c_str(), s.theme);
    paint_kpi_card(hdc, 22 + 1 * (kw + gap), 178, kw, 76, "CACHE HIT", s.kpi_cache_hit.c_str(), s.theme);
    paint_kpi_card(hdc, 22 + 2 * (kw + gap), 178, kw, 76, "TOKENS", s.kpi_tokens.c_str(), s.theme);
    paint_kpi_card(hdc, 22 + 3 * (kw + gap), 178, kw, 76, "PROVIDERS", s.kpi_providers.c_str(), s.theme);
    ui::draw_card(hdc, 22, 270, cw, (cli.bottom - 40) - 270, s.theme);
  } else {
    ui::draw_card(hdc, 22, 178, cw, (cli.bottom - 40) - 178, s.theme);
  }

  // Footer status bar
  RECT ftr = {0, cli.bottom - 27, cli.right, cli.bottom};
  FillRect(hdc, &ftr, s.theme.br_white);
  SelectObject(hdc, s.theme.font_ui);
  SetTextColor(hdc, s.theme.muted);
  RECT frt = {20, cli.bottom - 27, cli.right - 20, cli.bottom};
  DrawTextA(hdc, s.status_msg.c_str(), -1, &frt, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

  SelectObject(hdc, old_font);
  EndPaint(hwnd, &ps);
}

inline void switch_tab(int tab) {
  if (!g_state || tab < 0 || tab >= 5) return;
  g_state->active_tab = tab;
  RECT cli;
  GetClientRect(g_state->hwnd, &cli);
  layout_controls(g_state->hwnd, cli.right, cli.bottom);
  g_state->render_active_tab();
  for (int i = 0; i < 5; i++) {
    if (g_state->tab_btns[i]) InvalidateRect(g_state->tab_btns[i], nullptr, TRUE);
  }
  InvalidateRect(g_state->hwnd, nullptr, TRUE);
}

inline LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
  switch (msg) {
    case WM_CREATE: {
      State *s = g_state;
      HINSTANCE hinst = GetModuleHandleA(nullptr);
      s->theme.init();

      // Header buttons (owner-drawn like nbase Studio)
      s->btn_open_web = ui::make_button(hwnd, hinst, ID_BTN_OPEN_WEB, "Open Web UI", 0, 0, 104, 30, s->theme.font_bold, WS_VISIBLE | BS_OWNERDRAW);
      s->btn_update = ui::make_button(hwnd, hinst, ID_BTN_CHECK_UPDATE, "Update", 0, 0, 90, 30, s->theme.font_ui, WS_VISIBLE | BS_OWNERDRAW);
      s->btn_theme = ui::make_button(hwnd, hinst, ID_BTN_THEME, "Dark", 0, 0, 64, 30, s->theme.font_ui, WS_VISIBLE | BS_OWNERDRAW);

      // 5 owner-drawn tab buttons
      const char *tab_labels[5] = {"Overview", "Providers", "Traces", "Prompts", "Config"};
      for (int i = 0; i < 5; i++) {
        s->tab_btns[i] = ui::make_button(hwnd, hinst, ID_TAB_0 + i, tab_labels[i], 0, 0, 110, 30,
                                         s->theme.font_ui, WS_VISIBLE | BS_OWNERDRAW);
      }
      s->btn_refresh = ui::make_button(hwnd, hinst, ID_BTN_REFRESH, "Refresh", 0, 0, 82, 30, s->theme.font_ui, WS_VISIBLE | BS_OWNERDRAW);
      s->btn_clear_cache = ui::make_button(hwnd, hinst, ID_BTN_CLEAR_CACHE, "Clear Cache", 0, 0, 96, 30, s->theme.font_ui, WS_VISIBLE | BS_OWNERDRAW);

      // Config tab controls
      s->lbl_url = ui::make_label(hwnd, hinst, "nflowd URL:", 0, 0, 92, 22, s->theme.font_bold);
      s->edit_url = ui::make_edit(hwnd, hinst, "http://127.0.0.1:8787", 0, 0, 280, 26, s->theme.font_ui);
      s->btn_apply_url = ui::make_button(hwnd, hinst, ID_BTN_APPLY_URL, "Apply", 0, 0, 72, 28, s->theme.font_bold, BS_OWNERDRAW);

      // Main mono viewer inside card
      s->edit_out = CreateWindowExW(
          0,
          L"EDIT",
          L"Connecting...",
          WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL,
          0, 0, 600, 300, hwnd, (HMENU)ID_EDIT_OUT, hinst, nullptr);
      SendMessageW(s->edit_out, WM_SETFONT, (WPARAM)s->theme.font_mono, TRUE);

      RECT cli;
      GetClientRect(hwnd, &cli);
      layout_controls(hwnd, cli.right, cli.bottom);
      SetTimer(hwnd, ID_TIMER_STATS, 10000, nullptr);
      return 0;
    }
    case WM_PAINT:
      paint_main(hwnd);
      return 0;
    case WM_SIZE:
      layout_controls(hwnd, LOWORD(lp), HIWORD(lp));
      InvalidateRect(hwnd, nullptr, TRUE);
      return 0;
    case WM_DRAWITEM: {
      if (!g_state) break;
      const DRAWITEMSTRUCT *dis = reinterpret_cast<const DRAWITEMSTRUCT *>(lp);
      const bool is_tab = (dis->CtlID >= ID_TAB_0 && dis->CtlID <= ID_TAB_4);
      const bool is_primary =
          (dis->CtlID == ID_BTN_OPEN_WEB ||
           dis->CtlID == ID_BTN_APPLY_URL ||
           (is_tab && static_cast<int>(dis->CtlID - ID_TAB_0) == g_state->active_tab));
      ui::draw_owner_button(dis, is_primary, g_state->theme);
      return TRUE;
    }
    case WM_TIMER:
      if (wp == ID_TIMER_STATS && g_state && g_state->active_tab == 0) {
        g_state->refresh();
      }
      return 0;
    case WM_COMMAND: {
      if (!g_state) break;
      const int id = LOWORD(wp);
      if (id >= ID_TAB_0 && id <= ID_TAB_4) {
        switch_tab(id - ID_TAB_0);
      } else if (id == ID_BTN_REFRESH || id == ID_BTN_APPLY_URL) {
        g_state->refresh();
      } else if (id == ID_BTN_OPEN_WEB) {
        ShellExecuteA(hwnd, "open", g_state->url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
      } else if (id == ID_BTN_CLEAR_CACHE) {
        nflow_http_response_t res;
        std::memset(&res, 0, sizeof(res));
        (void)nflow_http_request(g_state->host.c_str(), g_state->port, "POST", "/api/cache/clear",
                                 nullptr, nullptr, "application/json", "{}", 2, 3000, &res);
        nflow_http_response_free(&res);
        g_state->refresh();
      } else if (id == ID_BTN_CHECK_UPDATE) {
        std::string body = g_state->http_get("/api/admin/update");
        char latest[64] = {0}, url[256] = {0};
        nflow_json_get_string(body.c_str(), "latest", latest, sizeof(latest));
        nflow_json_get_string(body.c_str(), "url", url, sizeof(url));
        if (latest[0] == '\0') {
          MessageBoxW(hwnd, L"Could not check GitHub Releases.\nEnsure nflowd.exe is running and online.",
                      L"nflow Update", MB_OK | MB_ICONWARNING);
        } else if (body.find("\"update_available\":true") != std::string::npos) {
          std::string msg = std::string("Update available: v" NFLOW_VERSION_STR " -> v") + latest +
                            "\n\nOpen GitHub Releases to download setup.exe?";
          std::wstring wmsg(msg.begin(), msg.end());
          if (MessageBoxW(hwnd, wmsg.c_str(), L"nflow Update Available", MB_YESNO | MB_ICONINFORMATION) == IDYES &&
              url[0] != '\0') {
            ShellExecuteA(hwnd, "open", url, nullptr, nullptr, SW_SHOWNORMAL);
          }
        } else {
          std::string msg = std::string("You are up to date (v" NFLOW_VERSION_STR ", latest: v") + latest + ").";
          std::wstring wmsg(msg.begin(), msg.end());
          MessageBoxW(hwnd, wmsg.c_str(), L"nflow Up To Date", MB_OK | MB_ICONINFORMATION);
        }
      } else if (id == ID_BTN_THEME) {
        g_state->dark = !g_state->dark;
        g_state->theme.set_dark(g_state->dark);
        SetWindowTextA(g_state->btn_theme, g_state->dark ? "Light" : "Dark");
        InvalidateRect(hwnd, nullptr, TRUE);
        if (g_state->edit_out) InvalidateRect(g_state->edit_out, nullptr, TRUE);
        if (g_state->edit_url) InvalidateRect(g_state->edit_url, nullptr, TRUE);
        for (int i = 0; i < 5; i++) {
          if (g_state->tab_btns[i]) InvalidateRect(g_state->tab_btns[i], nullptr, TRUE);
        }
      }
      return 0;
    }
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLOREDIT: {
      HDC hdc = reinterpret_cast<HDC>(wp);
      HWND ctrl = reinterpret_cast<HWND>(lp);
      if (!g_state) return reinterpret_cast<LRESULT>(GetStockObject(WHITE_BRUSH));
      char cls[32] = {0};
      GetClassNameA(ctrl, cls, static_cast<int>(sizeof(cls)));
      SetTextColor(hdc, g_state->theme.text);
      if (std::strcmp(cls, "Edit") == 0) {
        SetBkMode(hdc, OPAQUE);
        SetBkColor(hdc, g_state->theme.white);
      } else {
        SetBkMode(hdc, TRANSPARENT);
      }
      return reinterpret_cast<LRESULT>(g_state->theme.br_white);
    }
    case WM_DESTROY:
      KillTimer(hwnd, ID_TIMER_STATS);
      PostQuitMessage(0);
      return 0;
  }
  return DefWindowProcW(hwnd, msg, wp, lp);
}

inline int run_studio(HINSTANCE hinst) {
  WSADATA wsa;
  (void)WSAStartup(MAKEWORD(2, 2), &wsa);

  State s;
  g_state = &s;
  WNDCLASSW wc = {};
  wc.lpfnWndProc = wnd_proc;
  wc.hInstance = hinst;
  wc.lpszClassName = L"NFlowStudioClass";
  wc.hIcon = LoadIconA(hinst, MAKEINTRESOURCEA(1));
  wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
  wc.hbrBackground = nullptr;
  RegisterClassW(&wc);

  s.hwnd = CreateWindowExW(
      0,
      L"NFlowStudioClass",
      L"nflow Studio — Service Admin (v" NFLOW_VERSION_STR L")",
      WS_OVERLAPPEDWINDOW | WS_VISIBLE,
      CW_USEDEFAULT, CW_USEDEFAULT, 980, 620,
      nullptr, nullptr, hinst, nullptr);
  if (!s.hwnd) {
    WSACleanup();
    return 1;
  }
  HICON hico = LoadIconA(hinst, MAKEINTRESOURCEA(1));
  if (hico) {
    SendMessageW(s.hwnd, WM_SETICON, ICON_BIG, (LPARAM)hico);
    SendMessageW(s.hwnd, WM_SETICON, ICON_SMALL, (LPARAM)hico);
  }
  s.refresh();
  MSG msg;
  while (GetMessageW(&msg, nullptr, 0, 0)) {
    TranslateMessage(&msg);
    DispatchMessageW(&msg);
  }
  s.theme.destroy();
  WSACleanup();
  return 0;
}

}  // namespace win_studio

int WINAPI WinMain(HINSTANCE hinst, HINSTANCE, LPSTR, int) {
  return win_studio::run_studio(hinst);
}

#endif
#endif
