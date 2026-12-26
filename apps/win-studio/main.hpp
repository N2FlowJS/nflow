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
  ID_BTN_REFRESH = 101,
  ID_BTN_OPEN_WEB = 102,
  ID_BTN_CLEAR_CACHE = 103,
  ID_BTN_THEME = 104,
  ID_EDIT_URL = 105,
  ID_EDIT_OUT = 106,
  ID_BTN_CHECK_UPDATE = 107
};

struct State {
  std::string url = "http://127.0.0.1:8787";
  std::string host = "127.0.0.1";
  uint16_t port = 8787;
  bool dark = false;
  HWND hwnd = nullptr;
  HWND edit_url = nullptr;
  HWND edit_out = nullptr;
  HWND btn_theme = nullptr;
  ui::Theme theme;

  std::string http_get(const char *path) {
    nflow_http_response_t res;
    std::memset(&res, 0, sizeof(res));
    nflow_status_t st = nflow_http_request(host.c_str(), port, "GET", path, nullptr, nullptr, "application/json", nullptr, 0, 3000, &res);
    std::string out = (st == NFLOW_OK && res.body) ? std::string(res.body, res.body_len) : "";
    nflow_http_response_free(&res);
    return out;
  }

  void refresh() {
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
    std::string hf = http_get("/api/health/full");
    std::string st = http_get("/api/stats");
    std::string pv = http_get("/api/providers");
    std::string text;
    if (st.empty()) {
      text = "Cannot reach nflowd at " + url + "\r\nStart with: nflowd.exe --port 8787\r\n";
    } else {
      text = "=== nflow Studio v" NFLOW_VERSION_STR " (" + url + ") ===\r\n\r\n"
             "[Readiness]\r\n" + hf + "\r\n\r\n"
             "[Stats]\r\n" + st + "\r\n\r\n"
             "[Providers]\r\n" + pv + "\r\n";
    }
    std::wstring wtext(text.begin(), text.end());
    SetWindowTextW(edit_out, wtext.c_str());
  }
};

static State *g_state = nullptr;

inline LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
  switch (msg) {
    case WM_CREATE: {
      State *s = g_state;
      s->theme.init();
      CreateWindowExW(0, L"STATIC", L"nflowd URL:", WS_CHILD | WS_VISIBLE, 16, 16, 90, 22, hwnd, nullptr, nullptr, nullptr);
      s->edit_url = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"http://127.0.0.1:8787", WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, 110, 14, 280, 24, hwnd, (HMENU)ID_EDIT_URL, nullptr, nullptr);
      CreateWindowExW(0, L"BUTTON", L"Refresh", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 404, 13, 86, 26, hwnd, (HMENU)ID_BTN_REFRESH, nullptr, nullptr);
      CreateWindowExW(0, L"BUTTON", L"Open Web UI", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 498, 13, 108, 26, hwnd, (HMENU)ID_BTN_OPEN_WEB, nullptr, nullptr);
      CreateWindowExW(0, L"BUTTON", L"Clear Cache", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 614, 13, 96, 26, hwnd, (HMENU)ID_BTN_CLEAR_CACHE, nullptr, nullptr);
      CreateWindowExW(0, L"BUTTON", L"Update", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 716, 13, 72, 26, hwnd, (HMENU)ID_BTN_CHECK_UPDATE, nullptr, nullptr);
      s->btn_theme = CreateWindowExW(0, L"BUTTON", L"Dark", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 794, 13, 62, 26, hwnd, (HMENU)ID_BTN_THEME, nullptr, nullptr);
      s->edit_out = CreateWindowExW(
          WS_EX_CLIENTEDGE,
          L"EDIT",
          L"Connecting...",
          WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL,
          16, 52, 780, 440, hwnd, (HMENU)ID_EDIT_OUT, nullptr, nullptr);
      SendMessageW(s->edit_out, WM_SETFONT, (WPARAM)s->theme.font_mono, TRUE);
      SendMessageW(s->edit_url, WM_SETFONT, (WPARAM)s->theme.font_ui, TRUE);
      return 0;
    }
    case WM_SIZE: {
      int w = LOWORD(lp), h = HIWORD(lp);
      if (g_state && g_state->edit_out) {
        MoveWindow(g_state->edit_out, 16, 52, w - 32 > 100 ? w - 32 : 100, h - 68 > 100 ? h - 68 : 100, TRUE);
      }
      return 0;
    }
    case WM_COMMAND: {
      if (!g_state) break;
      WORD id = LOWORD(wp);
      if (id == ID_BTN_REFRESH) {
        g_state->refresh();
      } else if (id == ID_BTN_OPEN_WEB) {
        ShellExecuteA(hwnd, "open", g_state->url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
      } else if (id == ID_BTN_CLEAR_CACHE) {
        nflow_http_response_t res;
        (void)nflow_http_request(g_state->host.c_str(), g_state->port, "POST", "/api/cache/clear", nullptr, nullptr, "application/json", "{}", 2, 3000, &res);
        nflow_http_response_free(&res);
        g_state->refresh();
      } else if (id == ID_BTN_CHECK_UPDATE) {
        std::string body = g_state->http_get("/api/admin/update");
        char latest[64] = {0}, url[256] = {0};
        nflow_json_get_string(body.c_str(), "latest", latest, sizeof(latest));
        nflow_json_get_string(body.c_str(), "url", url, sizeof(url));
        if (latest[0] == '\0') {
          MessageBoxW(hwnd, L"Could not check GitHub Releases.\nEnsure nflowd.exe is running and online.", L"nflow Update", MB_OK | MB_ICONWARNING);
        } else if (body.find("\"update_available\":true") != std::string::npos) {
          std::string msg = std::string("Update available: v" NFLOW_VERSION_STR " -> v") + latest +
                            "\n\nOpen GitHub Releases to download setup.exe?";
          std::wstring wmsg(msg.begin(), msg.end());
          if (MessageBoxW(hwnd, wmsg.c_str(), L"nflow Update Available", MB_YESNO | MB_ICONINFORMATION) == IDYES && url[0] != '\0') {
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
        SetWindowTextW(g_state->btn_theme, g_state->dark ? L"Light" : L"Dark");
        InvalidateRect(hwnd, nullptr, TRUE);
      }
      return 0;
    }
    case WM_CTLCOLORSTATIC: {
      HDC hdc = (HDC)wp;
      SetBkMode(hdc, OPAQUE);
      SetBkColor(hdc, g_state ? g_state->theme.white : RGB(255, 255, 255));
      SetTextColor(hdc, g_state ? g_state->theme.text : RGB(15, 23, 42));
      return g_state ? (LRESULT)g_state->theme.br_white : (LRESULT)GetStockObject(WHITE_BRUSH);
    }
    case WM_DESTROY:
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
  wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
  RegisterClassW(&wc);

  s.hwnd = CreateWindowExW(
      0,
      L"NFlowStudioClass",
      L"nflow Studio — Service Admin (v" NFLOW_VERSION_STR L")",
      WS_OVERLAPPEDWINDOW | WS_VISIBLE,
      CW_USEDEFAULT, CW_USEDEFAULT, 886, 560,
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
