#ifndef NFLOW_WIN_STUDIO_MAIN_HPP
#define NFLOW_WIN_STUDIO_MAIN_HPP

#ifdef _WIN32

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <windows.h>
#include <commdlg.h>
#include <shellapi.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

#include "components/ui.hpp"
#include "studio_cli.hpp"
#include "nflow.h"
extern "C" {
#include "http.h"
#include "json.h"
#include "nflow_updater.h"
}

namespace win_studio {

enum {
  WM_APP_UPD_CHECK_DONE = WM_APP + 10,
  WM_APP_UPD_INSTALL_DONE = WM_APP + 11,
  WM_APP_REFRESH_DONE = WM_APP + 12
};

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
  ID_LIST_ITEMS = 109,
  ID_BTN_COPY_MCP = 110,
  ID_BTN_RESET_CB = 111,
  ID_BTN_CLEAR_TRACES = 112,
  ID_BTN_UPD_CHECK = 113,
  ID_BTN_UPD_DOWNLOAD = 114,
  ID_EDIT_UPD_TAG = 115,
  ID_EDIT_PROV_NAME = 116,
  ID_EDIT_PROV_PREFIX = 117,
  ID_EDIT_PROV_URL = 118,
  ID_EDIT_PROV_KEY = 119,
  ID_BTN_ADD_PROV = 120,
  ID_BTN_DEL_PROV = 121,
  ID_CHK_EXACT = 122,
  ID_CHK_SEMANTIC = 123,
  ID_EDIT_THRESH = 124,
  ID_EDIT_RPS = 125,
  ID_EDIT_TIMEOUT = 126,
  ID_EDIT_BUDGET = 127,
  ID_BTN_SAVE_CFG = 128,
  ID_EDIT_PROMPT_NAME = 129,
  ID_EDIT_PROMPT_SYS = 130,
  ID_BTN_SAVE_PROMPT = 131,
  ID_BTN_DEL_PROMPT = 132,
  ID_EDIT_EVAL_MODEL = 133,
  ID_EDIT_EVAL_INPUT = 134,
  ID_EDIT_EVAL_EXPECT = 135,
  ID_BTN_RUN_EVAL = 136,
  ID_BTN_PROBE_PROV = 137,
  ID_BTN_SAVE_PROV = 138,
  ID_EDIT_TRACE_QUERY = 139,
  ID_BTN_SEARCH_TRACES = 140,
  ID_BTN_EXPORT_TRACES = 141,
  ID_BTN_RECALL_MEMORY = 142,
  ID_BTN_NBASE_STATUS = 143,
  ID_EDIT_EVAL_MODEL_B = 144,
  ID_BTN_COMPARE_EVAL = 145,
  ID_BTN_BATCH_EVAL = 146,
  ID_BTN_SAVE_TRACES = 147,
  ID_COMBO_TRACE_FILTER = 148,
  ID_BTN_FILTER_TRACES = 149,
  ID_BTN_TEST_CHAT = 150,
  ID_BTN_TRACE_PREV = 151,
  ID_BTN_TRACE_NEXT = 152,
  ID_TIMER_STATS = 301,
  ID_TIMER_SPINNER = 302,
  ID_TIMER_COPY_MCP = 303
};

struct ListItem {
  std::string label;
  std::string detail;
  std::string title;
  std::string subtitle;
  std::string badge;
  bool is_default = false;
  bool badge_danger = false;
  bool badge_neutral = false;
};

struct State {
  std::string url = "http://127.0.0.1:8787";
  std::string host = "127.0.0.1";
  uint16_t port = 8787;
  std::string api_key;
  bool dark = false;
  bool online = false;
  bool refresh_busy = false;
  int active_tab = 0;

  std::string raw_health;
  std::string raw_stats;
  std::string raw_providers;
  std::string raw_traces;
  std::string raw_prompts;
  std::string raw_config;
  std::string status_msg = "Connecting to nflowd...";

  std::string kpi_requests = "-";
  std::string kpi_cache_hit = "-";
  std::string kpi_tokens = "-";
  std::string kpi_providers = "-";
  double kpi_cache_hit_pct = 0.0;
  double kpi_budget_pct = 0.0;
  std::string kpi_cache_bar_label = "Cache Hit Rate";
  std::string kpi_budget_bar_label = "Daily Budget Usage";
  std::string kv_cache_split = "-";
  std::string kv_rate_limited = "-";
  std::string kv_tokens_saved = "-";
  std::string kv_latency = "-";
  nflow_studio_cli::GatewayAlertCopy ov_alert = {"neutral", "Connecting to nflowd", "Polling gateway telemetry..."};
  nflow_studio_cli::HealthStatusIndicators health_status =
      nflow_studio_cli::summarize_health_indicators(false, false, "");

  std::vector<ListItem> current_items;

  nflow_update_info_t pending_update = {};
  bool has_update_info = false;
  bool upd_busy = false;
  bool overview_loaded = false;
  bool cfg_mcp_copied = false;
  int spinner_phase = 0;
  std::string upd_status = "Not checked yet.";

  HWND hwnd = nullptr;
  HWND tab_btns[5] = {};
  HWND btn_open_web = nullptr;
  HWND btn_theme = nullptr;
  HWND btn_refresh = nullptr;
  HWND btn_clear_cache = nullptr;
  HWND btn_apply_url = nullptr;
  HWND btn_copy_mcp = nullptr;
  HWND btn_reset_cb = nullptr;
  HWND btn_del_prov = nullptr;
  HWND btn_probe_prov = nullptr;
  HWND btn_save_prov = nullptr;
  HWND edit_trace_query = nullptr;
  HWND combo_trace_filter = nullptr;
  HWND btn_filter_traces = nullptr;
  HWND btn_search_traces = nullptr;
  HWND btn_recall_memory = nullptr;
  int trace_filter_idx = 0;
  std::string trace_text_filter;
  nflow_studio_cli::TraceFilterCounts trace_counts;
  size_t trace_matched_count = 0U;
  size_t trace_total_count = 0U;
  HWND btn_export_traces = nullptr;
  HWND btn_save_traces = nullptr;
  HWND btn_nbase_status = nullptr;
  HWND btn_clear_traces = nullptr;
  HWND btn_trace_prev = nullptr;
  HWND btn_trace_next = nullptr;
  size_t trace_page = 0U;
  std::string trace_page_info = "Page 0 of 0  (0 traces)";
  bool trace_can_prev = false;
  bool trace_can_next = false;
  static constexpr size_t kTracePageSize = 10U;
  HWND btn_upd_check = nullptr;
  HWND edit_upd_tag = nullptr;
  HWND lbl_upd_status = nullptr;
  HWND lbl_url = nullptr;
  HWND edit_url = nullptr;
  HWND edit_prov_name = nullptr;
  HWND edit_prov_prefix = nullptr;
  HWND edit_prov_url = nullptr;
  HWND edit_prov_key = nullptr;
  HWND btn_add_prov = nullptr;
  HWND chk_exact = nullptr;
  HWND chk_semantic = nullptr;
  bool cfg_exact_on = true;
  bool cfg_semantic_on = false;
  bool cfg_mcp_expanded = true;
  HWND lbl_thresh = nullptr;
  HWND edit_thresh = nullptr;
  HWND lbl_rps = nullptr;
  HWND edit_rps = nullptr;
  HWND lbl_timeout = nullptr;
  HWND edit_timeout = nullptr;
  HWND lbl_budget = nullptr;
  HWND edit_budget = nullptr;
  HWND btn_save_cfg = nullptr;
  HWND edit_prompt_name = nullptr;
  HWND edit_prompt_sys = nullptr;
  HWND btn_save_prompt = nullptr;
  HWND btn_del_prompt = nullptr;
  HWND edit_eval_model = nullptr;
  HWND edit_eval_model_b = nullptr;
  HWND edit_eval_input = nullptr;
  HWND edit_eval_expect = nullptr;
  HWND btn_test_chat = nullptr;
  HWND btn_run_eval = nullptr;
  HWND btn_compare_eval = nullptr;
  HWND btn_batch_eval = nullptr;
  HWND list_items = nullptr;
  HWND edit_out = nullptr;
  ui::Theme theme;

  std::string http_get(const char *path) {
    nflow_http_response_t res;
    std::memset(&res, 0, sizeof(res));
    nflow_status_t st = nflow_http_request(host.c_str(), port, "GET", path,
                                           api_key.empty() ? nullptr : api_key.c_str(), nullptr,
                                           "application/json", nullptr, 0, 2500, &res);
    std::string out = (st == NFLOW_OK && res.body) ? std::string(res.body, res.body_len) : "";
    nflow_http_response_free(&res);
    return out;
  }

  static std::string extract_num_str(const std::string &json, const char *key) {
    std::string needle = std::string("\"") + key + "\":";
    size_t pos = json.find(needle);
    if (pos == std::string::npos) return "-";
    pos += needle.size();
    while (pos < json.size() && (json[pos] == ' ' || json[pos] == '\t')) pos++;
    size_t end = pos;
    while (end < json.size() &&
           ((json[end] >= '0' && json[end] <= '9') || json[end] == '.' || json[end] == '-')) {
      end++;
    }
    return end > pos ? json.substr(pos, end - pos) : "-";
  }

  static std::string extract_str(const std::string &json, const char *key) {
    char buf[256] = {0};
    if (nflow_json_get_string(json.c_str(), key, buf, sizeof(buf))) return std::string(buf);
    return "";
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

  static std::vector<std::string> split_json_objects(const std::string &json) {
    std::vector<std::string> out;
    size_t arr = json.find('[');
    if (arr == std::string::npos) return out;
    int depth = 0;
    bool in_str = false;
    bool esc = false;
    size_t start = 0;
    for (size_t i = arr + 1; i < json.size(); i++) {
      char c = json[i];
      if (in_str) {
        if (esc) { esc = false; }
        else if (c == '\\') { esc = true; }
        else if (c == '"') { in_str = false; }
        continue;
      }
      if (c == '"') { in_str = true; continue; }
      if (c == '{') {
        if (depth == 0) start = i;
        depth++;
      } else if (c == '}') {
        depth--;
        if (depth == 0) out.push_back(json.substr(start, i - start + 1));
      } else if (c == ']' && depth == 0) {
        break;
      }
    }
    return out;
  }

  void set_detail_text(const std::string &utf8) {
    if (!edit_out) return;
    std::string crlf = normalize_crlf(utf8);
    int needed = MultiByteToWideChar(CP_UTF8, 0, crlf.c_str(), -1, nullptr, 0);
    if (needed > 0) {
      std::wstring wtext(static_cast<size_t>(needed), L'\0');
      MultiByteToWideChar(CP_UTF8, 0, crlf.c_str(), -1, wtext.data(), needed);
      SetWindowTextW(edit_out, wtext.c_str());
    }
  }

  static std::string pretty_json(const std::string &in) {
    std::string out;
    out.reserve(in.size() * 2 + 16);
    int indent = 0;
    bool in_str = false;
    bool esc = false;
    auto push_nl = [&]() {
      out += "\r\n";
      for (int i = 0; i < indent * 2; i++) out.push_back(' ');
    };
    for (char c : in) {
      if (in_str) {
        out.push_back(c);
        if (esc) {
          esc = false;
        } else if (c == '\\') {
          esc = true;
        } else if (c == '"') {
          in_str = false;
        }
        continue;
      }
      if (c == ' ' || c == '\t' || c == '\r' || c == '\n') continue;
      if (c == '"') {
        in_str = true;
        out.push_back(c);
      } else if (c == '{' || c == '[') {
        out.push_back(c);
        indent++;
        push_nl();
      } else if (c == '}' || c == ']') {
        if (indent > 0) indent--;
        push_nl();
        out.push_back(c);
      } else if (c == ',') {
        out.push_back(c);
        push_nl();
      } else if (c == ':') {
        out += ": ";
      } else {
        out.push_back(c);
      }
    }
    return out;
  }

  void populate_list() {
    current_items.clear();
    if (!list_items) return;
    SendMessageW(list_items, LB_RESETCONTENT, 0, 0);
    if (!online) {
      trace_counts = {};
      trace_matched_count = 0U;
      trace_total_count = 0U;
      ShowWindow(list_items, SW_HIDE);
      return;
    }

    if (active_tab == 1) {
      for (const auto &obj : split_json_objects(raw_providers)) {
        std::string name = extract_str(obj, "name");
        if (name.empty()) name = "provider";
        std::string prefix = extract_str(obj, "model_prefix");
        if (prefix.empty()) prefix = "*";
        std::string phost = extract_str(obj, "host");
        std::string pport = extract_num_str(obj, "port");
        std::string ppath = extract_str(obj, "base_path");
        bool is_open = (obj.find("\"circuit_open\":true") != std::string::npos ||
                        obj.find("\"circuit_open\": true") != std::string::npos);
        bool is_def = (obj.find("\"is_default\":true") != std::string::npos ||
                       obj.find("\"is_default\": true") != std::string::npos);
        std::string reqs = extract_num_str(obj, "req_count");
        std::string errs = extract_num_str(obj, "err_count");
        int64_t port_i = 0, reqs_i = 0, errs_i = 0;
        (void)nflow_json_get_i64(obj.c_str(), "port", &port_i);
        (void)nflow_json_get_i64(obj.c_str(), "req_count", &reqs_i);
        (void)nflow_json_get_i64(obj.c_str(), "err_count", &errs_i);
        const auto pitem = nflow_studio_cli::format_provider_list_item(
            name.c_str(), prefix.c_str(), phost.c_str(), port_i, ppath.c_str(),
            reqs_i, errs_i, is_def, is_open);
        std::string state = pitem.badge;
        std::string lbl = name + "  [" + prefix + "]  " + state + "  (" + reqs + "/" + errs + ")";
        std::string detail = "Provider : " + name + (is_def ? "  [DEFAULT]" : "") +
                             "\r\nPrefix   : " + prefix +
                             "\r\nEndpoint : " + phost + ":" + pport + ppath +
                             "\r\nCircuit  : " + state +
                             "\r\nReq/Err  : " + reqs + " / " + errs +
                             "\r\n\r\n" + pretty_json(obj);
        ListItem item;
        item.label = lbl;
        item.detail = detail;
        item.title = pitem.title;
        item.subtitle = pitem.subtitle;
        item.badge = state;
        item.is_default = is_def;
        item.badge_danger = is_open;
        item.badge_neutral = false;
        current_items.push_back(std::move(item));
      }
    } else if (active_tab == 2) {
      auto fmode = nflow_studio_cli::parse_trace_filter_index(trace_filter_idx);
      trace_counts = nflow_studio_cli::count_trace_filter_matches(raw_traces, trace_text_filter.c_str());
      auto fres = nflow_studio_cli::filter_traces_json(raw_traces, fmode, trace_text_filter.c_str());
      trace_matched_count = fres.matched;
      trace_total_count = fres.total;
      auto pg = nflow_studio_cli::paginate_traces_json(fres.filtered_json, trace_page, kTracePageSize);
      trace_page = pg.page;
      trace_page_info = pg.info;
      trace_can_prev = pg.can_prev;
      trace_can_next = pg.can_next;
      if (btn_trace_prev) EnableWindow(btn_trace_prev, trace_can_prev ? TRUE : FALSE);
      if (btn_trace_next) EnableWindow(btn_trace_next, trace_can_next ? TRUE : FALSE);
      int idx = static_cast<int>(pg.shown_from > 0U ? pg.shown_from : 1U);
      for (const auto &obj : split_json_objects(pg.page_json)) {
        std::string model = extract_str(obj, "model");
        std::string status = extract_num_str(obj, "status");
        std::string lat = extract_num_str(obj, "latency_ms");
        std::string cache = extract_str(obj, "cache");
        std::string provider = extract_str(obj, "provider");
        const auto titem = nflow_studio_cli::format_trace_list_item(
            idx++, model, status, lat, cache, provider);
        ListItem item;
        item.label = titem.label;
        item.detail = pretty_json(obj);
        item.title = titem.title;
        item.subtitle = titem.subtitle;
        item.badge = titem.badge;
        item.badge_danger = titem.badge_danger;
        item.badge_neutral = titem.badge_neutral;
        current_items.push_back(std::move(item));
      }
    } else if (active_tab == 3) {
      for (const auto &obj : split_json_objects(raw_prompts)) {
        std::string name = extract_str(obj, "name");
        if (name.empty()) name = "prompt";
        std::string ver = extract_num_str(obj, "version");
        std::string lbl = name + (ver == "-" ? "" : ("  v" + ver));
        ListItem item;
        item.label = lbl;
        item.detail = pretty_json(obj);
        item.title = name;
        item.subtitle = "Prompt template";
        item.badge = (ver == "-") ? "PROMPT" : ("v" + ver);
        item.badge_neutral = true;
        current_items.push_back(std::move(item));
      }
    }

    for (const auto &it : current_items) {
      int wlen = MultiByteToWideChar(CP_UTF8, 0, it.label.c_str(), -1, nullptr, 0);
      if (wlen > 0) {
        std::wstring wl(static_cast<size_t>(wlen), L'\0');
        MultiByteToWideChar(CP_UTF8, 0, it.label.c_str(), -1, wl.data(), wlen);
        SendMessageW(list_items, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(wl.c_str()));
      }
    }
    if (!current_items.empty()) {
      SendMessageW(list_items, LB_SETCURSEL, 0, 0);
    }
    ShowWindow(list_items, current_items.empty() ? SW_HIDE : SW_SHOW);
  }

  bool sync_url_from_edit() {
    if (!edit_url) return true;
    char ubuf[256] = {0};
    GetWindowTextA(edit_url, ubuf, static_cast<int>(sizeof(ubuf) - 1));
    if (!ubuf[0]) return false;
    char h[128] = "127.0.0.1";
    uint16_t p = 8787;
    if (!nflow_parse_http_url(ubuf, h, sizeof(h), &p, nullptr, 0) || !h[0]) {
      return false;
    }
    url = ubuf;
    host = h;
    port = p;
    return true;
  }

  void sync_config_controls() {
    if (raw_config.empty()) return;
    bool ex = true, sm = false;
    double th = 0.92, bd = 0.0;
    int64_t rps = 0, tm = 30000;
    if (nflow_json_get_bool(raw_config.c_str(), "enable_exact_cache", &ex)) {
      cfg_exact_on = ex;
      if (chk_exact) InvalidateRect(chk_exact, nullptr, FALSE);
    }
    if (nflow_json_get_bool(raw_config.c_str(), "enable_semantic_cache", &sm)) {
      cfg_semantic_on = sm;
      if (chk_semantic) InvalidateRect(chk_semantic, nullptr, FALSE);
    }
    HWND focus = GetFocus();
    if (edit_thresh && focus != edit_thresh &&
        nflow_json_get_double(raw_config.c_str(), "semantic_threshold", &th)) {
      char buf[32];
      std::snprintf(buf, sizeof(buf), "%.2f", th);
      SetWindowTextA(edit_thresh, buf);
    }
    if (edit_rps && focus != edit_rps &&
        nflow_json_get_i64(raw_config.c_str(), "rate_limit_rps", &rps)) {
      char buf[32];
      std::snprintf(buf, sizeof(buf), "%lld", static_cast<long long>(rps));
      SetWindowTextA(edit_rps, buf);
    }
    if (edit_timeout && focus != edit_timeout &&
        nflow_json_get_i64(raw_config.c_str(), "upstream_timeout_ms", &tm)) {
      char buf[32];
      std::snprintf(buf, sizeof(buf), "%lld", static_cast<long long>(tm));
      SetWindowTextA(edit_timeout, buf);
    }
    if (edit_budget && focus != edit_budget &&
        nflow_json_get_double(raw_config.c_str(), "daily_budget_usd", &bd)) {
      char buf[32];
      std::snprintf(buf, sizeof(buf), "%.2f", bd);
      SetWindowTextA(edit_budget, buf);
    }
  }

  std::string mcp_snippet() const {
    return nflow_studio_cli::build_mcp_config_snippet(url, true);
  }

  void render_active_tab() {
    const bool is_list_tab = (active_tab == 1 || active_tab == 2 || active_tab == 3);
    if (is_list_tab) populate_list();

    if (!online) {
      set_detail_text("Cannot reach nflowd at " + url +
                      "\r\n\r\nStart nflowd manually with:\r\n  nflowd.exe --port " +
                      std::to_string(port) + " --nbase-url http://127.0.0.1:1307\r\n");
      return;
    }

    if (active_tab == 0) {
      set_detail_text("[Readiness - GET /api/health/full]\r\n" + pretty_json(raw_health) +
                      "\r\n\r\n[Gateway Stats - GET /api/stats]\r\n" + pretty_json(raw_stats));
    } else if (is_list_tab) {
      if (!current_items.empty()) {
        int sel = static_cast<int>(SendMessageW(list_items, LB_GETCURSEL, 0, 0));
        if (sel < 0 || static_cast<size_t>(sel) >= current_items.size()) sel = 0;
        set_detail_text(current_items[static_cast<size_t>(sel)].detail);
      } else {
        set_detail_text(active_tab == 1 ? "(no providers configured)"
                        : active_tab == 2 ? "(no traces recorded yet)"
                                          : "(no prompts loaded)");
      }
    } else {
      sync_config_controls();
      set_detail_text("[Active Configuration - GET /api/config]\r\n" +
                      (raw_config.empty() ? std::string("(config unavailable)") : pretty_json(raw_config)));
    }
  }

  void apply_overview_summary(bool is_online) {
    overview_loaded = true;
    if (is_online) {
      const auto ov = nflow_studio_cli::summarize_gateway_overview(
          raw_stats, split_json_objects(raw_providers).size());
      kpi_requests = ov.reqs_text;
      char cbuf[32];
      std::snprintf(cbuf, sizeof(cbuf), "%.1f%%", ov.cache_hit_pct);
      kpi_cache_hit = cbuf;
      kpi_tokens = ov.tokens_text;
      kpi_providers = ov.providers_text;
      kpi_cache_hit_pct = ov.cache_hit_pct;
      kpi_budget_pct = ov.budget_pct;
      kpi_cache_bar_label = ov.cache_bar_label;
      kpi_budget_bar_label = ov.budget_bar_label;
      kv_cache_split = ov.kv_cache_split;
      kv_rate_limited = ov.kv_rate_limited;
      kv_tokens_saved = ov.kv_tokens_saved;
      kv_latency = ov.kv_latency;
      ov_alert = nflow_studio_cli::summarize_gateway_alert(ov);
      health_status = nflow_studio_cli::summarize_health_indicators(true, true, raw_health);
      status_msg = "Connected to " + url + "  |  Auto-refresh every 10s";
    } else {
      kpi_requests = kpi_cache_hit = kpi_tokens = kpi_providers = "-";
      kpi_cache_hit_pct = 0.0;
      kpi_budget_pct = 0.0;
      kpi_cache_bar_label = "Cache Hit Rate";
      kpi_budget_bar_label = "Daily Budget Usage";
      kv_cache_split = kv_rate_limited = kv_tokens_saved = kv_latency = "-";
      ov_alert = nflow_studio_cli::summarize_gateway_alert(nflow_studio_cli::GatewayOverviewSummary{});
      health_status = nflow_studio_cli::summarize_health_indicators(true, false, "");
      status_msg = "Gateway offline at " + url + "  |  Start nflowd.exe to connect";
    }
  }

  void refresh() {
    (void)sync_url_from_edit();
    raw_health = http_get("/api/health/full");
    raw_stats = http_get("/api/stats");
    online = !raw_stats.empty();
    if (online) {
      raw_providers = http_get("/api/providers");
      raw_traces = http_get("/api/traces?limit=40");
      raw_prompts = http_get("/api/prompts");
      raw_config = http_get("/api/config");
    }
    apply_overview_summary(online);
    render_active_tab();
    if (hwnd) InvalidateRect(hwnd, nullptr, TRUE);
  }
};

static State *g_state = nullptr;

inline void layout_controls(HWND hwnd, int w, int h) {
  if (!g_state || w < 200 || h < 200) return;
  State *s = g_state;
  const int cw = w - 44;

  // Header buttons
  if (s->btn_theme) MoveWindow(s->btn_theme, w - 84, 21, 64, 30, TRUE);
  if (s->btn_open_web) MoveWindow(s->btn_open_web, w - 196, 21, 104, 30, TRUE);

  // Tab bar buttons (responsive width so Refresh/Clear Cache never overlap tabs)
  const int right_actions_w = 200; // Refresh (80) + gap (8) + Clear Cache (96) + margin (16)
  const int avail_tabs_w = cw - right_actions_w;
  int tab_w = (avail_tabs_w - 4 * 6) / 5;
  if (tab_w > 110) tab_w = 110;
  if (tab_w < 74) tab_w = 74;
  for (int i = 0; i < 5; i++) {
    if (s->tab_btns[i]) MoveWindow(s->tab_btns[i], 22 + i * (tab_w + 6), 76, tab_w, 30, TRUE);
  }
  if (s->btn_clear_cache) MoveWindow(s->btn_clear_cache, w - 118, 76, 96, 30, TRUE);
  if (s->btn_refresh) MoveWindow(s->btn_refresh, w - 206, 76, 80, 30, TRUE);

  const bool is_ov = (s->active_tab == 0);
  const bool is_prov = (s->active_tab == 1);
  const bool is_trace = (s->active_tab == 2);
  const bool is_prm = (s->active_tab == 3);
  const bool is_list_tab = (s->active_tab == 1 || s->active_tab == 2 || s->active_tab == 3);
  const bool is_cfg = (s->active_tab == 4);

  // Inline GitHub Release Update Card on Overview tab (y=342, h=84)
  const int upd_y = 342;
  const int upd_h = 84;
  if (s->btn_upd_check) {
    ShowWindow(s->btn_upd_check, is_ov ? SW_SHOW : SW_HIDE);
    MoveWindow(s->btn_upd_check, 22 + cw - 144, upd_y + 10, 130, 26, TRUE);
  }
  if (s->edit_upd_tag) {
    ShowWindow(s->edit_upd_tag, is_ov ? SW_SHOW : SW_HIDE);
    MoveWindow(s->edit_upd_tag, 38, upd_y + 46, 150, 26, TRUE);
  }
  if (s->lbl_upd_status) {
    ShowWindow(s->lbl_upd_status, is_ov ? SW_SHOW : SW_HIDE);
    MoveWindow(s->lbl_upd_status, 200, upd_y + 50, cw - 196 > 120 ? cw - 196 : 120, 22, TRUE);
  }

  // Inline Add Provider bar on Providers tab (y=178, h=46)
  const int p_name_w = 104, p_pref_w = 64, p_key_w = 128, p_btn_w = 108, p_gap = 8;
  int p_url_w = cw - 28 - p_name_w - p_pref_w - p_key_w - p_btn_w - p_gap * 4;
  if (p_url_w < 120) p_url_w = 120;
  int px = 36;
  if (s->edit_prov_name) {
    ShowWindow(s->edit_prov_name, is_prov ? SW_SHOW : SW_HIDE);
    MoveWindow(s->edit_prov_name, px, 188, p_name_w, 26, TRUE);
  }
  px += p_name_w + p_gap;
  if (s->edit_prov_prefix) {
    ShowWindow(s->edit_prov_prefix, is_prov ? SW_SHOW : SW_HIDE);
    MoveWindow(s->edit_prov_prefix, px, 188, p_pref_w, 26, TRUE);
  }
  px += p_pref_w + p_gap;
  if (s->edit_prov_url) {
    ShowWindow(s->edit_prov_url, is_prov ? SW_SHOW : SW_HIDE);
    MoveWindow(s->edit_prov_url, px, 188, p_url_w, 26, TRUE);
  }
  px += p_url_w + p_gap;
  if (s->edit_prov_key) {
    ShowWindow(s->edit_prov_key, is_prov ? SW_SHOW : SW_HIDE);
    MoveWindow(s->edit_prov_key, px, 188, p_key_w, 26, TRUE);
  }
  if (s->btn_add_prov) {
    ShowWindow(s->btn_add_prov, is_prov ? SW_SHOW : SW_HIDE);
    MoveWindow(s->btn_add_prov, 22 + cw - 14 - p_btn_w, 187, p_btn_w, 28, TRUE);
  }

  // Inline Save Prompt & Quick Eval bars on Prompts tab (y=178 h=46, y=232 h=46)
  {
    const int pr_name_w = 128, pr_btn_w = 104;
    int pr_sys_w = cw - 28 - pr_name_w - pr_btn_w - 16;
    if (pr_sys_w < 120) pr_sys_w = 120;
    if (s->edit_prompt_name) {
      ShowWindow(s->edit_prompt_name, is_prm ? SW_SHOW : SW_HIDE);
      MoveWindow(s->edit_prompt_name, 36, 188, pr_name_w, 26, TRUE);
    }
    if (s->edit_prompt_sys) {
      ShowWindow(s->edit_prompt_sys, is_prm ? SW_SHOW : SW_HIDE);
      MoveWindow(s->edit_prompt_sys, 36 + pr_name_w + 8, 188, pr_sys_w, 26, TRUE);
    }
    if (s->btn_save_prompt) {
      ShowWindow(s->btn_save_prompt, is_prm ? SW_SHOW : SW_HIDE);
      MoveWindow(s->btn_save_prompt, 22 + cw - 14 - pr_btn_w, 187, pr_btn_w, 28, TRUE);
    }

    const int ev_mdl_w = 92, ev_mdlb_w = 92, ev_exp_w = 118, ev_chat_w = 82, ev_btn_w = 78, ev_cmp_w = 94;
    int ev_in_w = cw - 28 - ev_mdl_w - ev_mdlb_w - ev_exp_w - ev_chat_w - ev_btn_w - ev_cmp_w - 48;
    if (ev_in_w < 80) ev_in_w = 80;
    int ex = 36;
    if (s->edit_eval_model) {
      ShowWindow(s->edit_eval_model, is_prm ? SW_SHOW : SW_HIDE);
      MoveWindow(s->edit_eval_model, ex, 242, ev_mdl_w, 26, TRUE);
    }
    ex += ev_mdl_w + 8;
    if (s->edit_eval_model_b) {
      ShowWindow(s->edit_eval_model_b, is_prm ? SW_SHOW : SW_HIDE);
      MoveWindow(s->edit_eval_model_b, ex, 242, ev_mdlb_w, 26, TRUE);
    }
    ex += ev_mdlb_w + 8;
    if (s->edit_eval_input) {
      ShowWindow(s->edit_eval_input, is_prm ? SW_SHOW : SW_HIDE);
      MoveWindow(s->edit_eval_input, ex, 242, ev_in_w, 26, TRUE);
    }
    ex += ev_in_w + 8;
    if (s->edit_eval_expect) {
      ShowWindow(s->edit_eval_expect, is_prm ? SW_SHOW : SW_HIDE);
      MoveWindow(s->edit_eval_expect, ex, 242, ev_exp_w, 26, TRUE);
    }
    if (s->btn_test_chat) {
      ShowWindow(s->btn_test_chat, is_prm ? SW_SHOW : SW_HIDE);
      MoveWindow(s->btn_test_chat, 22 + cw - 14 - ev_cmp_w - 8 - ev_btn_w - 8 - ev_chat_w, 241, ev_chat_w, 28, TRUE);
    }
    if (s->btn_run_eval) {
      ShowWindow(s->btn_run_eval, is_prm ? SW_SHOW : SW_HIDE);
      MoveWindow(s->btn_run_eval, 22 + cw - 14 - ev_cmp_w - 8 - ev_btn_w, 241, ev_btn_w, 28, TRUE);
    }
    if (s->btn_compare_eval) {
      ShowWindow(s->btn_compare_eval, is_prm ? SW_SHOW : SW_HIDE);
      MoveWindow(s->btn_compare_eval, 22 + cw - 14 - ev_cmp_w, 241, ev_cmp_w, 28, TRUE);
    }
  }

  // Inline Trace Filter, Search & Memory Recall bar on Traces tab (y=178, h=46)
  {
    const int flt_cb_w = 114;
    const int flt_btn_w = 72;
    const int tr_btn_w = 110;
    const int mem_btn_w = 114;
    int tr_q_w = cw - 28 - flt_cb_w - flt_btn_w - tr_btn_w - mem_btn_w - 32;
    if (tr_q_w < 100) tr_q_w = 100;
    int tx = 36;
    if (s->edit_trace_query) {
      ShowWindow(s->edit_trace_query, is_trace ? SW_SHOW : SW_HIDE);
      MoveWindow(s->edit_trace_query, tx, 188, tr_q_w, 26, TRUE);
    }
    tx += tr_q_w + 8;
    if (s->combo_trace_filter) {
      ShowWindow(s->combo_trace_filter, is_trace ? SW_SHOW : SW_HIDE);
      MoveWindow(s->combo_trace_filter, tx, 188, flt_cb_w, 160, TRUE);
    }
    tx += flt_cb_w + 8;
    if (s->btn_filter_traces) {
      ShowWindow(s->btn_filter_traces, is_trace ? SW_SHOW : SW_HIDE);
      MoveWindow(s->btn_filter_traces, tx, 187, flt_btn_w, 28, TRUE);
    }
    if (s->btn_search_traces) {
      ShowWindow(s->btn_search_traces, is_trace ? SW_SHOW : SW_HIDE);
      MoveWindow(s->btn_search_traces, 22 + cw - 14 - mem_btn_w - 8 - tr_btn_w, 187, tr_btn_w, 28, TRUE);
    }
    if (s->btn_recall_memory) {
      ShowWindow(s->btn_recall_memory, is_trace ? SW_SHOW : SW_HIDE);
      MoveWindow(s->btn_recall_memory, 22 + cw - 14 - mem_btn_w, 187, mem_btn_w, 28, TRUE);
    }
  }

  const int card_y = is_ov ? (upd_y + upd_h + 12) : (is_prov ? 236 : (is_trace ? 266 : (is_prm ? 288 : 178)));
  const int card_h = (h - 40) - card_y;

  // Config bar
  if (s->lbl_url) {
    ShowWindow(s->lbl_url, is_cfg ? SW_SHOW : SW_HIDE);
    MoveWindow(s->lbl_url, 40, card_y + 18, 92, 22, TRUE);
  }
  if (s->edit_url) {
    ShowWindow(s->edit_url, is_cfg ? SW_SHOW : SW_HIDE);
    MoveWindow(s->edit_url, 134, card_y + 15, cw - 348 > 140 ? cw - 348 : 140, 26, TRUE);
  }
  if (s->btn_apply_url) {
    ShowWindow(s->btn_apply_url, is_cfg ? SW_SHOW : SW_HIDE);
    MoveWindow(s->btn_apply_url, 22 + cw - 206, card_y + 14, 72, 28, TRUE);
  }
  if (s->btn_copy_mcp) {
    ShowWindow(s->btn_copy_mcp, is_cfg ? SW_SHOW : SW_HIDE);
    MoveWindow(s->btn_copy_mcp, 22 + cw - 126, card_y + 14, 110, 28, TRUE);
  }
  {
    const int r2y = card_y + 52;
    int cx = 40;
    auto place = [&](HWND ctl, int lw, int h_ctl, int gap) {
      if (ctl) {
        ShowWindow(ctl, is_cfg ? SW_SHOW : SW_HIDE);
        MoveWindow(ctl, cx, r2y + ((28 - h_ctl) / 2), lw, h_ctl, TRUE);
      }
      cx += lw + gap;
    };
    place(s->chk_exact, 120, 24, 8);
    place(s->chk_semantic, 144, 24, 10);
    place(s->lbl_thresh, 48, 20, 4);
    place(s->edit_thresh, 52, 24, 10);
    place(s->lbl_rps, 32, 20, 4);
    place(s->edit_rps, 62, 24, 10);
    place(s->lbl_timeout, 58, 20, 4);
    place(s->edit_timeout, 72, 24, 10);
    place(s->lbl_budget, 52, 20, 4);
    place(s->edit_budget, 66, 24, 8);
    if (s->btn_save_cfg) {
      ShowWindow(s->btn_save_cfg, is_cfg ? SW_SHOW : SW_HIDE);
      MoveWindow(s->btn_save_cfg, 22 + cw - 118, r2y, 102, 28, TRUE);
    }
  }

  // Listbox (left card) + detail editor (right card) for Providers/Traces/Prompts
  if (is_list_tab) {
    const int list_w = (s->active_tab == 1) ? ((cw * 54) / 100)
                                            : ((s->active_tab == 2) ? ((cw * 50) / 100) : ((cw * 40) / 100));
    const int detail_x = 22 + list_w + 14;
    const int detail_w = cw - list_w - 14;
    const bool has_action = (s->active_tab == 1 || s->active_tab == 2 || s->active_tab == 3);
    const int pg_reserve = is_trace ? 34 : 0;
    const int list_h = (card_h - 28) - (has_action ? 36 : 0) - pg_reserve;
    if (s->list_items) {
      ShowWindow(s->list_items, s->current_items.empty() ? SW_HIDE : SW_SHOW);
      MoveWindow(s->list_items, 36, card_y + 14, list_w - 28 > 80 ? list_w - 28 : 80, list_h > 60 ? list_h : 60, TRUE);
    }
    if (s->btn_reset_cb) {
      const int btn_total = list_w - 28 > 160 ? list_w - 28 : 160;
      const int gap = 6;
      const int bw = (btn_total - gap * 3) / 4;
      const int by = card_y + card_h - 42;
      int bx = 36;
      if (s->btn_probe_prov) {
        ShowWindow(s->btn_probe_prov, is_prov ? SW_SHOW : SW_HIDE);
        MoveWindow(s->btn_probe_prov, bx, by, bw, 28, TRUE);
      }
      bx += bw + gap;
      if (s->btn_save_prov) {
        ShowWindow(s->btn_save_prov, is_prov ? SW_SHOW : SW_HIDE);
        MoveWindow(s->btn_save_prov, bx, by, bw, 28, TRUE);
      }
      bx += bw + gap;
      ShowWindow(s->btn_reset_cb, is_prov ? SW_SHOW : SW_HIDE);
      MoveWindow(s->btn_reset_cb, bx, by, bw, 28, TRUE);
      bx += bw + gap;
      if (s->btn_del_prov) {
        ShowWindow(s->btn_del_prov, is_prov ? SW_SHOW : SW_HIDE);
        MoveWindow(s->btn_del_prov, bx, by, (36 + btn_total) - bx, 28, TRUE);
      }
    }
    if (s->btn_clear_traces) {
      const int btn_total = list_w - 28 > 160 ? list_w - 28 : 160;
      const int gap = 6;
      const int bw = (btn_total - gap * 3) / 4;
      const int by = card_y + card_h - 42;
      int bx = 36;
      if (s->btn_export_traces) {
        ShowWindow(s->btn_export_traces, is_trace ? SW_SHOW : SW_HIDE);
        MoveWindow(s->btn_export_traces, bx, by, bw, 28, TRUE);
      }
      bx += bw + gap;
      if (s->btn_save_traces) {
        ShowWindow(s->btn_save_traces, is_trace ? SW_SHOW : SW_HIDE);
        MoveWindow(s->btn_save_traces, bx, by, bw, 28, TRUE);
      }
      bx += bw + gap;
      if (s->btn_nbase_status) {
        ShowWindow(s->btn_nbase_status, is_trace ? SW_SHOW : SW_HIDE);
        MoveWindow(s->btn_nbase_status, bx, by, bw, 28, TRUE);
      }
      bx += bw + gap;
      ShowWindow(s->btn_clear_traces, is_trace ? SW_SHOW : SW_HIDE);
      MoveWindow(s->btn_clear_traces, bx, by, (36 + btn_total) - bx, 28, TRUE);
    }
    if (s->btn_trace_prev && s->btn_trace_next) {
      const int btn_total = list_w - 28 > 160 ? list_w - 28 : 160;
      const int pg_y = card_y + card_h - 76;
      const int pg_bw = 64;
      const int next_x = 36 + btn_total - pg_bw;
      const int prev_x = next_x - 6 - pg_bw;
      ShowWindow(s->btn_trace_prev, is_trace ? SW_SHOW : SW_HIDE);
      MoveWindow(s->btn_trace_prev, prev_x, pg_y, pg_bw, 28, TRUE);
      EnableWindow(s->btn_trace_prev, s->trace_can_prev ? TRUE : FALSE);
      ShowWindow(s->btn_trace_next, is_trace ? SW_SHOW : SW_HIDE);
      MoveWindow(s->btn_trace_next, next_x, pg_y, pg_bw, 28, TRUE);
      EnableWindow(s->btn_trace_next, s->trace_can_next ? TRUE : FALSE);
    }
    if (s->btn_del_prompt) {
      const int btn_total = list_w - 28 > 100 ? list_w - 28 : 100;
      const int half_w = (btn_total - 8) / 2;
      ShowWindow(s->btn_del_prompt, is_prm ? SW_SHOW : SW_HIDE);
      MoveWindow(s->btn_del_prompt, 36, card_y + card_h - 42, half_w, 28, TRUE);
      if (s->btn_batch_eval) {
        ShowWindow(s->btn_batch_eval, is_prm ? SW_SHOW : SW_HIDE);
        MoveWindow(s->btn_batch_eval, 36 + half_w + 8, card_y + card_h - 42, btn_total - half_w - 8, 28, TRUE);
      }
    }
    if (s->edit_out) {
      MoveWindow(s->edit_out, detail_x + 14, card_y + 14, detail_w - 28 > 100 ? detail_w - 28 : 100, card_h - 28 > 80 ? card_h - 28 : 80, TRUE);
    }
  } else {
    if (s->list_items) ShowWindow(s->list_items, SW_HIDE);
    if (s->btn_probe_prov) ShowWindow(s->btn_probe_prov, SW_HIDE);
    if (s->btn_save_prov) ShowWindow(s->btn_save_prov, SW_HIDE);
    if (s->btn_reset_cb) ShowWindow(s->btn_reset_cb, SW_HIDE);
    if (s->btn_del_prov) ShowWindow(s->btn_del_prov, SW_HIDE);
    if (s->btn_export_traces) ShowWindow(s->btn_export_traces, SW_HIDE);
    if (s->btn_save_traces) ShowWindow(s->btn_save_traces, SW_HIDE);
    if (s->btn_nbase_status) ShowWindow(s->btn_nbase_status, SW_HIDE);
    if (s->btn_clear_traces) ShowWindow(s->btn_clear_traces, SW_HIDE);
    if (s->btn_trace_prev) ShowWindow(s->btn_trace_prev, SW_HIDE);
    if (s->btn_trace_next) ShowWindow(s->btn_trace_next, SW_HIDE);
    if (s->btn_del_prompt) ShowWindow(s->btn_del_prompt, SW_HIDE);
    if (s->btn_batch_eval) ShowWindow(s->btn_batch_eval, SW_HIDE);
    const int edit_top = is_ov ? (card_y + 68) : (is_cfg ? (card_y + 92) : (card_y + 14));
    const int mcp_reserve = is_cfg ? 170 : 0;
    const int tl_reserve = (is_ov && cw >= 680) ? 284 : 0;
    const int edit_w = (cw - 28 - tl_reserve > 100) ? (cw - 28 - tl_reserve) : 100;
    const int edit_h = (card_y + card_h - 14 - mcp_reserve) - edit_top;
    if (s->edit_out) {
      MoveWindow(s->edit_out, 36, edit_top, edit_w, edit_h > 60 ? edit_h : 60, TRUE);
    }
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

inline RECT win_mcp_accordion_rect(const RECT &cli) {
  const int w = (cli.right > cli.left) ? (cli.right - cli.left) : 960;
  const int cw = w - 44;
  const int mcp_w = (cw - 28 > 100) ? (cw - 28) : 100;
  const int hdr_top = (cli.bottom - 40) - 186;
  return RECT{36, hdr_top, 36 + mcp_w, hdr_top + 30};
}

inline RECT compute_trace_segmented_rect(int cw) {
  const int bar_w = (cw >= 520) ? 448 : ((cw > 180) ? (cw - 120) : 180);
  return RECT{22, 232, 22 + bar_w, 258};
}

inline int hit_test_trace_segmented(const RECT &rc, size_t count, POINT pt) {
  if (count == 0U || !PtInRect(&rc, pt)) return -1;
  const int pad = 2;
  const int inner_left = rc.left + pad;
  const int inner_right = rc.right - pad;
  if (inner_right <= inner_left) return -1;
  const int gap = 2;
  const int total_gap = static_cast<int>(count > 1U ? (count - 1U) : 0U) * gap;
  const int seg_w = (inner_right - inner_left - total_gap) / static_cast<int>(count);
  if (seg_w <= 0) return -1;
  for (size_t i = 0U; i < count; ++i) {
    const int sx = inner_left + static_cast<int>(i) * (seg_w + gap);
    const int sx_r = (i + 1U == count) ? inner_right : (sx + seg_w);
    RECT seg_rc = {sx, rc.top + pad, sx_r, rc.bottom - pad};
    if (PtInRect(&seg_rc, pt)) return static_cast<int>(i);
  }
  return -1;
}

inline void apply_trace_filter_change(HWND hwnd) {
  if (!g_state) return;
  char qbuf[256] = {0};
  if (g_state->edit_trace_query) {
    GetWindowTextA(g_state->edit_trace_query, qbuf, static_cast<int>(sizeof(qbuf) - 1));
  }
  g_state->trace_text_filter = qbuf;
  g_state->trace_page = 0U;
  g_state->populate_list();
  if (!g_state->current_items.empty()) {
    g_state->set_detail_text(g_state->current_items[0].detail);
  } else {
    g_state->set_detail_text("No traces match the current filter.");
  }
  g_state->status_msg = "Filtered traces: " +
                        std::to_string(static_cast<unsigned long long>(g_state->trace_matched_count)) + " / " +
                        std::to_string(static_cast<unsigned long long>(g_state->trace_total_count)) + " matched  |  " +
                        g_state->trace_page_info;
  InvalidateRect(hwnd, nullptr, FALSE);
}

inline void paint_main(HWND hwnd) {
  if (!g_state) return;
  State &s = *g_state;
  PAINTSTRUCT ps;
  HDC hdc = BeginPaint(hwnd, &ps);
  RECT cli;
  GetClientRect(hwnd, &cli);

  FillRect(hdc, &cli, s.theme.br_bg);
  ui::draw_stripe(hdc, cli.right, s.theme);

  RECT hdr = {0, 4, cli.right, 68};
  FillRect(hdc, &hdr, s.theme.br_white);
  HPEN line_pen = CreatePen(PS_SOLID, 1, s.theme.border);
  HGDIOBJ old_pen = SelectObject(hdc, line_pen);
  MoveToEx(hdc, 0, 68, nullptr); LineTo(hdc, cli.right, 68);
  MoveToEx(hdc, 0, 114, nullptr); LineTo(hdc, cli.right, 114);
  MoveToEx(hdc, 0, cli.bottom - 28, nullptr); LineTo(hdc, cli.right, cli.bottom - 28);
  SelectObject(hdc, old_pen);
  DeleteObject(line_pen);

  HICON hico = LoadIconA(GetModuleHandleA(nullptr), MAKEINTRESOURCEA(1));
  if (hico) DrawIconEx(hdc, 20, 18, hico, 34, 34, 0, nullptr, DI_NORMAL);
  SetBkMode(hdc, TRANSPARENT);
  HGDIOBJ old_font = SelectObject(hdc, s.theme.font_title);
  SetTextColor(hdc, s.theme.navy_text);
  TextOutA(hdc, 64, 16, "nflow Studio", 12);

  SelectObject(hdc, s.theme.font_mono);
  SetTextColor(hdc, s.theme.muted);
  char sub[192];
  std::snprintf(sub, sizeof(sub), "v%s  |  " NFLOW_COMPANY_NAME "  |  C11 AI Gateway  |  %s:%u",
                NFLOW_VERSION_STR, s.host.c_str(), static_cast<unsigned int>(s.port));
  TextOutA(hdc, 64, 40, sub, static_cast<int>(std::strlen(sub)));

  RECT badge = {cli.right - 364, 21, cli.right - 208, 51};
  if (badge.left > 290) {
    ui::draw_badge_tone(
        hdc, badge,
        s.health_status.gateway_label.c_str(),
        s.health_status.gateway_tone,
        s.theme);
    SIZE sub_sz = {0, 0};
    GetTextExtentPoint32A(hdc, sub, static_cast<int>(std::strlen(sub)), &sub_sz);
    const int hdr_text_end = 64 + sub_sz.cx + 12;
    if (badge.left - 38 > hdr_text_end && badge.left - 38 > 290) {
      const auto av = nflow_studio_cli::format_gateway_avatar(s.online);
      RECT av_rc = {badge.left - 38, 21, badge.left - 8, 51};
      ui::draw_avatar(hdc, av_rc, av.label, s.theme, av.tone);
    }
  }

  const auto &tab_meta = nflow_studio_cli::studio_tab_meta(s.active_tab);
  SelectObject(hdc, s.theme.font_title);
  SetTextColor(hdc, s.theme.navy_text);
  TextOutA(hdc, 22, 126, tab_meta.title, static_cast<int>(std::strlen(tab_meta.title)));
  SelectObject(hdc, s.theme.font_ui);
  SetTextColor(hdc, s.theme.muted);
  TextOutA(hdc, 22, 150, tab_meta.subtitle, static_cast<int>(std::strlen(tab_meta.subtitle)));

  RECT nb_dot = {cli.right - 188, 128, cli.right - 22, 152};
  if (nb_dot.left > 360) {
    ui::draw_status_dot(
        hdc, nb_dot,
        s.health_status.nbase_label.c_str(),
        s.health_status.nbase_tone,
        s.theme);
  }
  if (nb_dot.left > 560) {
    const auto bc = nflow_studio_cli::format_studio_breadcrumbs(s.active_tab);
    RECT bc_rc = {nb_dot.left - 210, 128, nb_dot.left - 12, 152};
    ui::draw_breadcrumbs(hdc, bc_rc, bc.root, bc.section, s.theme);
  }
  {
    SelectObject(hdc, s.theme.font_ui);
    RECT sub_meas = {0, 0, 0, 0};
    DrawTextA(hdc, tab_meta.subtitle, -1, &sub_meas, DT_CALCRECT | DT_SINGLELINE | DT_NOPREFIX);
    const int kbd_min_left = 22 + (sub_meas.right - sub_meas.left) + 18;
    int right_x = cli.right - 22;
    const auto *hints = nflow_studio_cli::studio_shortcut_hints();
    const size_t nhints = nflow_studio_cli::studio_shortcut_hint_count();
    for (size_t idx = nhints; idx > 0U; --idx) {
      const auto &h = hints[idx - 1U];
      SelectObject(hdc, s.theme.font_ui);
      RECT lmeas = {0, 0, 0, 0};
      DrawTextA(hdc, h.label, -1, &lmeas, DT_CALCRECT | DT_SINGLELINE | DT_NOPREFIX);
      const int lbl_w = lmeas.right - lmeas.left;
      const int kbd_w = ui::measure_kbd_group_width(hdc, h.keys, h.key_count, s.theme, "+");
      const int total_w = kbd_w + 5 + lbl_w;
      if (right_x - total_w < kbd_min_left) break;
      RECT krc = {right_x - total_w, 150, right_x - total_w + kbd_w, 172};
      ui::draw_kbd(hdc, krc, h.keys, h.key_count, s.theme, "+");
      SelectObject(hdc, s.theme.font_ui);
      SetBkMode(hdc, TRANSPARENT);
      SetTextColor(hdc, s.theme.muted);
      RECT lrc = {right_x - lbl_w, 150, right_x, 172};
      DrawTextA(hdc, h.label, -1, &lrc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
      right_x -= (total_w + 12);
    }
  }

  const int cw = cli.right - 44;
  if (s.active_tab == 0) {
    const int gap = 12;
    const int kw = (cw - gap * 3) / 4;
    paint_kpi_card(hdc, 22 + 0 * (kw + gap), 178, kw, 76, "REQUESTS", s.kpi_requests.c_str(), s.theme);
    paint_kpi_card(hdc, 22 + 1 * (kw + gap), 178, kw, 76, "CACHE HIT", s.kpi_cache_hit.c_str(), s.theme);
    paint_kpi_card(hdc, 22 + 2 * (kw + gap), 178, kw, 76, "TOKENS", s.kpi_tokens.c_str(), s.theme);
    paint_kpi_card(hdc, 22 + 3 * (kw + gap), 178, kw, 76, "PROVIDERS", s.kpi_providers.c_str(), s.theme);
    const int bar_w = (cw - 24) / 2;
    ui::draw_progress(hdc, 22, 262, bar_w, 28, s.kpi_cache_bar_label.c_str(), s.kpi_cache_hit_pct, s.theme);
    ui::draw_progress(hdc, 22 + bar_w + 24, 262, bar_w, 28, s.kpi_budget_bar_label.c_str(), s.kpi_budget_pct, s.theme);
    const int kv_gap = 10;
    const int kv_w = (cw - kv_gap * 3) / 4;
    ui::draw_kv_item(hdc, 22 + 0 * (kv_w + kv_gap), 296, kv_w, 38, "EXACT / SEMANTIC", s.kv_cache_split.c_str(), s.theme);
    ui::draw_kv_item(hdc, 22 + 1 * (kv_w + kv_gap), 296, kv_w, 38, "RATE LIMITED", s.kv_rate_limited.c_str(), s.theme);
    ui::draw_kv_item(hdc, 22 + 2 * (kv_w + kv_gap), 296, kv_w, 38, "TOKENS SAVED", s.kv_tokens_saved.c_str(), s.theme);
    ui::draw_kv_item(hdc, 22 + 3 * (kv_w + kv_gap), 296, kv_w, 38, "AVG / P95 LATENCY", s.kv_latency.c_str(), s.theme);
    // Inline GitHub Release Update Card (matching nbase Studio Overview)
    ui::draw_card(hdc, 22, 342, cw, 84, s.theme);
    SelectObject(hdc, s.theme.font_bold);
    SetTextColor(hdc, s.theme.muted);
    RECT ruh = {38, 353, 240, 377};
    DrawTextA(hdc, "GITHUB RELEASE UPDATES", -1, &ruh,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
    if (cw > 420) {
      const auto upd_step = nflow_studio_cli::format_update_stepper(s.upd_status, s.upd_busy);
      RECT step_rc = {248, 353, 22 + cw - 156, 377};
      ui::draw_stepper(hdc, step_rc, upd_step.labels, upd_step.states, 3U, s.theme);
    }
    ui::draw_card(hdc, 22, 436, cw, (cli.bottom - 40) - 436, s.theme);
    RECT alert_rc = {36, 446, 36 + (cw - 28 > 100 ? cw - 28 : 100), 500};
    ui::draw_alert(hdc, alert_rc, s.ov_alert.title.c_str(), s.ov_alert.description.c_str(), s.ov_alert.tone.c_str(), s.theme);
    if (cw >= 680) {
      const int tl_reserve = 284;
      const int edit_w = (cw - 28 - tl_reserve > 100) ? (cw - 28 - tl_reserve) : 100;
      const int tl_x = 36 + edit_w + 14;
      const int tl_bottom = (cli.bottom - 40) - 14;
      if (tl_bottom > 540 && 36 + cw - 28 > tl_x + 80) {
        const size_t pcount = static_cast<size_t>(std::strtoul(s.kpi_providers.c_str(), nullptr, 10));
        const auto items = nflow_studio_cli::build_gateway_timeline(
            s.online, s.cfg_exact_on, s.cfg_semantic_on, pcount, s.upd_status);
        ui::TimelineEntry entries[3];
        for (size_t i = 0U; i < 3U; ++i) {
          entries[i].title = items[i].title.c_str();
          entries[i].meta = items[i].meta.c_str();
          entries[i].desc = items[i].desc.c_str();
          entries[i].tone = items[i].tone.c_str();
        }
        RECT tl_rc = {tl_x, 504, 36 + cw - 28, tl_bottom};
        ui::draw_timeline(hdc, tl_rc, entries, 3U, s.theme);
      }
    }
    if (!s.overview_loaded || s.upd_busy) {
      const auto sp = nflow_studio_cli::format_activity_spinner(s.overview_loaded, s.upd_busy, s.upd_status);
      RECT sp_rc = {36, 506, 36 + (cw - 28 > 100 ? cw - 28 : 100), 530};
      if (sp_rc.bottom < cli.bottom - 48) {
        ui::draw_spinner(hdc, sp_rc, s.spinner_phase, sp.label.c_str(), s.theme, 16);
      }
      RECT sk_rc = {36, 538, 36 + (cw - 28 > 100 ? cw - 28 : 100), 572};
      if (sk_rc.bottom < cli.bottom - 48) {
        ui::draw_skeleton_lines(hdc, sk_rc, 2U, s.theme, 10, 6);
      }
    }
  } else if (s.active_tab == 1 || s.active_tab == 2 || s.active_tab == 3) {
    const int list_y = (s.active_tab == 1) ? 236 : ((s.active_tab == 2) ? 266 : 288);
    if (s.active_tab == 1 || s.active_tab == 2) {
      ui::draw_toolbar(hdc, 22, 178, cw, 46, s.theme);
      if (s.active_tab == 2) {
        const RECT seg_rc = compute_trace_segmented_rect(cw);
        size_t n_seg = 0U;
        const char *const *seg_base = nflow_studio_cli::trace_filter_segmented_labels(&n_seg);
        const size_t cnts[4] = {
            s.trace_counts.all, s.trace_counts.cached, s.trace_counts.errors, s.trace_counts.ok_2xx};
        std::wstring seg_w[4];
        const wchar_t *seg_ptrs[4] = {nullptr, nullptr, nullptr, nullptr};
        for (size_t ci = 0U; ci < n_seg && ci < 4U; ci++) {
          const std::string lbl = std::string(seg_base[ci]) + " (" +
                                  std::to_string(static_cast<unsigned long long>(cnts[ci])) + ")";
          seg_w[ci] = ui::utf8_to_wide(lbl.c_str());
          seg_ptrs[ci] = seg_w[ci].c_str();
        }
        ui::draw_segmented(hdc, seg_rc, seg_ptrs, n_seg, s.trace_filter_idx, s.theme, true, !s.online);
        const int summary_left = seg_rc.right + 12;
        if (summary_left < 22 + cw) {
          const std::string match_txt =
              std::to_string(static_cast<unsigned long long>(s.trace_matched_count)) + " / " +
              std::to_string(static_cast<unsigned long long>(s.trace_total_count)) + " traces";
          SelectObject(hdc, s.theme.font_ui);
          SetBkMode(hdc, TRANSPARENT);
          SetTextColor(hdc, s.theme.muted);
          RECT mrc = {summary_left, 232, 22 + cw, 258};
          DrawTextA(hdc, match_txt.c_str(), -1, &mrc, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        }
      }
    } else if (s.active_tab == 3) {
      ui::draw_toolbar(hdc, 22, 178, cw, 46, s.theme);
      ui::draw_toolbar(hdc, 22, 232, cw, 46, s.theme);
    }
    const int list_w = (s.active_tab == 1)
                           ? ((cw * 54) / 100)
                           : ((s.active_tab == 2) ? ((cw * 50) / 100) : ((cw * 40) / 100));
    const int detail_x = 22 + list_w + 14;
    const int detail_w = cw - list_w - 14;
    const int card_h = (cli.bottom - 40) - list_y;
    ui::draw_card(hdc, 22, list_y, list_w, card_h, s.theme);
    ui::draw_card(hdc, detail_x, list_y, detail_w, card_h, s.theme);
    if (s.active_tab == 2) {
      const int btn_total = (list_w - 28 > 160) ? (list_w - 28) : 160;
      const int pg_y = list_y + card_h - 76;
      const int info_w = (btn_total - 140 > 60) ? (btn_total - 140) : 60;
      RECT pg_rc = {36, pg_y, 36 + info_w, pg_y + 28};
      ui::draw_pagination(hdc, pg_rc, s.trace_page_info.c_str(), s.theme);
    }
    if (s.current_items.empty()) {
      const int box_w = (list_w - 28 > 80) ? (list_w - 28) : 80;
      const int pg_reserve = (s.active_tab == 2) ? 34 : 0;
      const int box_h = (card_h - 64 - pg_reserve > 60) ? (card_h - 64 - pg_reserve) : 60;
      RECT erc = {36, list_y + 14, 36 + box_w, list_y + 14 + box_h};
      const auto ec = nflow_studio_cli::tab_empty_state_copy(s.active_tab, s.online);
      ui::draw_empty_state(hdc, erc, ec.title, ec.description, s.theme);
    }
  } else {
    const int cfg_card_h = (cli.bottom - 40) - 178;
    ui::draw_card(hdc, 22, 178, cw, cfg_card_h, s.theme);
    if (cw >= 320) {
      const auto ctag = nflow_studio_cli::format_cache_mode_tag(s.cfg_exact_on, s.cfg_semantic_on);
      RECT tag_rc = {22 + cw - 156, 188, 22 + cw - 14, 212};
      ui::draw_tag(hdc, tag_rc, ctag.label, s.theme, ctag.tone, false);
    }
    if (cfg_card_h >= 290) {
      const RECT acc_rc = win_mcp_accordion_rect(cli);
      const int mcp_w = acc_rc.right - acc_rc.left;
      if (cfg_card_h >= 340) {
        const auto sec = nflow_studio_cli::studio_section_copy();
        RECT div_rc = {36, acc_rc.top - 22, 36 + mcp_w, acc_rc.top - 4};
        ui::draw_divider(hdc, div_rc, sec.mcp_divider, s.theme);
        const int co_top = 178 + 92;
        const int co_max_bot = div_rc.top - 10;
        if (co_max_bot - co_top >= 54) {
          const int co_bot = (co_top + 62 < co_max_bot) ? (co_top + 62) : co_max_bot;
          RECT co_rc = {36, co_top, 36 + mcp_w, co_bot};
          const auto co = nflow_studio_cli::format_mcp_callout(s.url);
          ui::draw_callout(hdc, co_rc, co.title, co.body, co.tone, s.theme);
        }
      }
      const auto ac = nflow_studio_cli::format_mcp_accordion_copy(s.cfg_mcp_expanded);
      ui::draw_accordion_header(hdc, acc_rc, ac.title, s.cfg_mcp_expanded, s.theme, ac.summary);
      if (s.cfg_mcp_expanded) {
        const int mcp_top = acc_rc.bottom + 6;
        RECT mcp_rc = {36, mcp_top, 36 + mcp_w, (cli.bottom - 40) - 14};
        const std::string mcp = s.mcp_snippet();
        ui::draw_code_block(hdc, mcp_rc, nullptr, mcp.c_str(), s.theme);
      }
    }
  }

  RECT ftr = {0, cli.bottom - 30, cli.right, cli.bottom};
  FillRect(hdc, &ftr, s.theme.br_white);
  RECT frt = {20, cli.bottom - 27, (cli.right > 220) ? (cli.right - 188) : (cli.right - 20), cli.bottom - 3};
  ui::draw_toast(hdc, frt, s.status_msg.c_str(), nflow_studio_cli::infer_status_tone(s.status_msg), s.theme);
  SelectObject(hdc, s.theme.font_ui);
  SetTextColor(hdc, s.theme.muted);
  RECT fdev = {cli.right - 176, cli.bottom - 27, cli.right - 20, cli.bottom - 3};
  DrawTextA(hdc, NFLOW_COMPANY_NAME "  |  " NFLOW_LICENSE_NAME, -1, &fdev, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

  // Subtle flat borders around visible input controls (replaces harsh 3D CLIENTEDGE)
  ui::draw_input_border(hdc, s.edit_upd_tag, hwnd, s.theme);
  ui::draw_input_border(hdc, s.edit_prov_name, hwnd, s.theme);
  ui::draw_input_border(hdc, s.edit_prov_prefix, hwnd, s.theme);
  ui::draw_input_border(hdc, s.edit_prov_url, hwnd, s.theme);
  ui::draw_input_border(hdc, s.edit_prov_key, hwnd, s.theme);
  ui::draw_input_border(hdc, s.edit_url, hwnd, s.theme);
  ui::draw_input_border(hdc, s.edit_thresh, hwnd, s.theme);
  ui::draw_input_border(hdc, s.edit_rps, hwnd, s.theme);
  ui::draw_input_border(hdc, s.edit_timeout, hwnd, s.theme);
  ui::draw_input_border(hdc, s.edit_budget, hwnd, s.theme);
  ui::draw_input_border(hdc, s.edit_prompt_name, hwnd, s.theme);
  ui::draw_input_border(hdc, s.edit_prompt_sys, hwnd, s.theme);
  ui::draw_input_border(hdc, s.edit_eval_model, hwnd, s.theme);
  ui::draw_input_border(hdc, s.edit_eval_model_b, hwnd, s.theme);
  ui::draw_input_border(hdc, s.edit_eval_input, hwnd, s.theme);
  ui::draw_input_border(hdc, s.edit_eval_expect, hwnd, s.theme);
  ui::draw_input_border(hdc, s.edit_trace_query, hwnd, s.theme);
  ui::draw_input_border(hdc, s.edit_out, hwnd, s.theme);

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

inline void apply_theme_toggle(HWND hwnd) {
  if (!g_state) return;
  g_state->dark = !g_state->dark;
  g_state->theme.set_dark(g_state->dark);
  HKEY hk = nullptr;
  if (RegCreateKeyExA(HKEY_CURRENT_USER, "Software\\nflow", 0, nullptr, 0,
                      KEY_WRITE, nullptr, &hk, nullptr) == ERROR_SUCCESS) {
    DWORD val = g_state->dark ? 1U : 0U;
    RegSetValueExA(hk, "DarkMode", 0, REG_DWORD, reinterpret_cast<const BYTE *>(&val), sizeof(val));
    RegCloseKey(hk);
  }
  SetWindowTextA(g_state->btn_theme, g_state->dark ? "Light" : "Dark");
  ui::apply_dark_scrollbar(g_state->edit_out, g_state->dark);
  ui::apply_dark_scrollbar(g_state->list_items, g_state->dark);
  InvalidateRect(hwnd, nullptr, TRUE);
  if (g_state->list_items) InvalidateRect(g_state->list_items, nullptr, TRUE);
  if (g_state->edit_out) InvalidateRect(g_state->edit_out, nullptr, TRUE);
  if (g_state->edit_url) InvalidateRect(g_state->edit_url, nullptr, TRUE);
  for (int i = 0; i < 5; i++) {
    if (g_state->tab_btns[i]) InvalidateRect(g_state->tab_btns[i], nullptr, TRUE);
  }
}

inline bool load_dark_pref() {
  DWORD val = 0, sz = sizeof(val), type = REG_DWORD;
  HKEY hk = nullptr;
  if (RegOpenKeyExA(HKEY_CURRENT_USER, "Software\\nflow", 0, KEY_READ, &hk) == ERROR_SUCCESS) {
    RegQueryValueExA(hk, "DarkMode", nullptr, &type, reinterpret_cast<LPBYTE>(&val), &sz);
    RegCloseKey(hk);
  }
  return val != 0;
}

inline void save_dark_pref(bool dark) {
  HKEY hk = nullptr;
  if (RegCreateKeyExA(HKEY_CURRENT_USER, "Software\\nflow", 0, nullptr, 0,
                      KEY_WRITE, nullptr, &hk, nullptr) == ERROR_SUCCESS) {
    DWORD val = dark ? 1U : 0U;
    RegSetValueExA(hk, "DarkMode", 0, REG_DWORD, reinterpret_cast<const BYTE *>(&val), sizeof(val));
    RegCloseKey(hk);
  }
}

inline LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
  switch (msg) {
    case WM_CREATE: {
      State *s = g_state;
      HINSTANCE hinst = GetModuleHandleA(nullptr);
      s->theme.init();
      s->dark = load_dark_pref();
      if (s->dark) s->theme.set_dark(true);

      s->btn_open_web = ui::make_button(hwnd, hinst, ID_BTN_OPEN_WEB, "Open Web UI", 0, 0, 104, 30, s->theme.font_bold, WS_VISIBLE | BS_OWNERDRAW);
      s->btn_theme = ui::make_button(hwnd, hinst, ID_BTN_THEME, s->dark ? "Light" : "Dark", 0, 0, 64, 30, s->theme.font_ui, WS_VISIBLE | BS_OWNERDRAW);

      for (int i = 0; i < static_cast<int>(nflow_studio_cli::studio_tab_count()); i++) {
        s->tab_btns[i] = ui::make_button(hwnd, hinst, ID_TAB_0 + i,
                                         nflow_studio_cli::studio_tab_meta(i).short_label,
                                         0, 0, 110, 30,
                                         s->theme.font_ui, WS_VISIBLE | BS_OWNERDRAW);
      }
      s->btn_refresh = ui::make_button(hwnd, hinst, ID_BTN_REFRESH, "Refresh", 0, 0, 82, 30, s->theme.font_ui, WS_VISIBLE | BS_OWNERDRAW);
      s->btn_clear_cache = ui::make_button(hwnd, hinst, ID_BTN_CLEAR_CACHE, "Clear Cache", 0, 0, 96, 30, s->theme.font_ui, WS_VISIBLE | BS_OWNERDRAW);

      s->lbl_url = ui::make_label(hwnd, hinst, "nflowd URL:", 0, 0, 92, 22, s->theme.font_bold);
      s->edit_url = CreateWindowExW(0, L"EDIT", L"http://127.0.0.1:8787",
                                    WS_CHILD | WS_TABSTOP | ES_AUTOHSCROLL, 0, 0, 280, 24,
                                    hwnd, (HMENU)ID_EDIT_URL, hinst, nullptr);
      SetWindowTextA(s->edit_url, s->url.c_str());
      SendMessageW(s->edit_url, WM_SETFONT, (WPARAM)s->theme.font_ui, TRUE);
      SendMessageW(s->edit_url, 0x00D3 /*EM_SETMARGINS*/, 1 | 2, MAKELPARAM(6, 6));
      s->btn_apply_url = ui::make_button(hwnd, hinst, ID_BTN_APPLY_URL, "Apply", 0, 0, 72, 28, s->theme.font_bold, BS_OWNERDRAW);
      s->btn_copy_mcp = ui::make_button(hwnd, hinst, ID_BTN_COPY_MCP, "Copy MCP", 0, 0, 110, 28, s->theme.font_ui, BS_OWNERDRAW);

      s->chk_exact = CreateWindowExW(0, L"BUTTON", L"Exact Cache",
                                     WS_CHILD | WS_TABSTOP | BS_OWNERDRAW, 0, 0, 120, 24,
                                     hwnd, (HMENU)ID_CHK_EXACT, hinst, nullptr);
      s->cfg_exact_on = true;
      s->chk_semantic = CreateWindowExW(0, L"BUTTON", L"Semantic Cache",
                                        WS_CHILD | WS_TABSTOP | BS_OWNERDRAW, 0, 0, 144, 24,
                                        hwnd, (HMENU)ID_CHK_SEMANTIC, hinst, nullptr);
      s->cfg_semantic_on = false;
      auto make_cfg_edit = [&](int cid, const wchar_t *def, int ew) -> HWND {
        HWND e = CreateWindowExW(0, L"EDIT", def, WS_CHILD | WS_TABSTOP | ES_AUTOHSCROLL,
                                 0, 0, ew, 24, hwnd, (HMENU)static_cast<INT_PTR>(cid), hinst, nullptr);
        SendMessageW(e, WM_SETFONT, (WPARAM)s->theme.font_mono, TRUE);
        SendMessageW(e, 0x00D3 /*EM_SETMARGINS*/, 1 | 2, MAKELPARAM(4, 4));
        return e;
      };
      s->lbl_thresh = ui::make_label(hwnd, hinst, "Thresh:", 0, 0, 48, 20, s->theme.font_ui);
      s->edit_thresh = make_cfg_edit(ID_EDIT_THRESH, L"0.92", 52);
      s->lbl_rps = ui::make_label(hwnd, hinst, "RPS:", 0, 0, 32, 20, s->theme.font_ui);
      s->edit_rps = make_cfg_edit(ID_EDIT_RPS, L"0", 62);
      s->lbl_timeout = ui::make_label(hwnd, hinst, "Timeout:", 0, 0, 58, 20, s->theme.font_ui);
      s->edit_timeout = make_cfg_edit(ID_EDIT_TIMEOUT, L"30000", 72);
      s->lbl_budget = ui::make_label(hwnd, hinst, "Budget:", 0, 0, 52, 20, s->theme.font_ui);
      s->edit_budget = make_cfg_edit(ID_EDIT_BUDGET, L"0.00", 66);
      s->btn_save_cfg = ui::make_button(hwnd, hinst, ID_BTN_SAVE_CFG, "Save Config", 0, 0, 102, 28,
                                        s->theme.font_bold, BS_OWNERDRAW);
      s->btn_probe_prov = ui::make_button(hwnd, hinst, ID_BTN_PROBE_PROV, "Probe Health", 0, 0, 110, 28, s->theme.font_ui, BS_OWNERDRAW);
      s->btn_save_prov = ui::make_button(hwnd, hinst, ID_BTN_SAVE_PROV, "Save Conf", 0, 0, 100, 28, s->theme.font_ui, BS_OWNERDRAW);
      s->btn_reset_cb = ui::make_button(hwnd, hinst, ID_BTN_RESET_CB, "Reset Circuit", 0, 0, 110, 28, s->theme.font_bold, BS_OWNERDRAW);
      s->btn_del_prov = ui::make_button(hwnd, hinst, ID_BTN_DEL_PROV, "Delete", 0, 0, 96, 28, s->theme.font_ui, BS_OWNERDRAW);
      s->edit_trace_query = CreateWindowExW(0, L"EDIT", L"",
                                            WS_CHILD | WS_TABSTOP | ES_AUTOHSCROLL, 0, 0, 320, 24,
                                            hwnd, (HMENU)ID_EDIT_TRACE_QUERY, hinst, nullptr);
      SendMessageW(s->edit_trace_query, WM_SETFONT, (WPARAM)s->theme.font_mono, TRUE);
      SendMessageW(s->edit_trace_query, 0x00D3 /*EM_SETMARGINS*/, 1 | 2, MAKELPARAM(6, 6));
      SendMessageW(s->edit_trace_query, 0x1501 /*EM_SETCUEBANNER*/, TRUE,
                   reinterpret_cast<LPARAM>(L"Filter or search traces / recall memory..."));
      s->combo_trace_filter = CreateWindowExW(0, L"COMBOBOX", L"",
                                              WS_CHILD | WS_TABSTOP | CBS_DROPDOWNLIST,
                                              0, 0, 114, 160, hwnd, (HMENU)ID_COMBO_TRACE_FILTER, hinst, nullptr);
      SendMessageW(s->combo_trace_filter, WM_SETFONT, (WPARAM)s->theme.font_ui, TRUE);
      {
        size_t n_flt = 0U;
        const char *const *flt_opts = nflow_studio_cli::trace_filter_options(&n_flt);
        for (size_t fi = 0U; fi < n_flt; fi++) {
          SendMessageA(s->combo_trace_filter, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(flt_opts[fi]));
        }
      }
      SendMessageW(s->combo_trace_filter, CB_SETCURSEL, 0, 0);
      s->btn_filter_traces = ui::make_button(hwnd, hinst, ID_BTN_FILTER_TRACES, "Filter", 0, 0, 72, 28,
                                             s->theme.font_ui, BS_OWNERDRAW);
      s->btn_search_traces = ui::make_button(hwnd, hinst, ID_BTN_SEARCH_TRACES, "Search nbase", 0, 0, 110, 28,
                                             s->theme.font_bold, BS_OWNERDRAW);
      s->btn_recall_memory = ui::make_button(hwnd, hinst, ID_BTN_RECALL_MEMORY, "Recall Memory", 0, 0, 118, 28,
                                             s->theme.font_ui, BS_OWNERDRAW);
      s->btn_export_traces = ui::make_button(hwnd, hinst, ID_BTN_EXPORT_TRACES, "Export JSONL", 0, 0, 100, 28,
                                             s->theme.font_ui, BS_OWNERDRAW);
      s->btn_save_traces = ui::make_button(hwnd, hinst, ID_BTN_SAVE_TRACES, "Save JSONL", 0, 0, 100, 28,
                                           s->theme.font_ui, BS_OWNERDRAW);
      s->btn_nbase_status = ui::make_button(hwnd, hinst, ID_BTN_NBASE_STATUS, "nbase Status", 0, 0, 100, 28,
                                            s->theme.font_ui, BS_OWNERDRAW);
      s->btn_clear_traces = ui::make_button(hwnd, hinst, ID_BTN_CLEAR_TRACES, "Clear Traces", 0, 0, 100, 28, s->theme.font_ui, BS_OWNERDRAW);
      s->btn_trace_prev = ui::make_button(hwnd, hinst, ID_BTN_TRACE_PREV, "< Prev", 0, 0, 64, 28, s->theme.font_ui, BS_OWNERDRAW);
      s->btn_trace_next = ui::make_button(hwnd, hinst, ID_BTN_TRACE_NEXT, "Next >", 0, 0, 64, 28, s->theme.font_ui, BS_OWNERDRAW);

      s->edit_prov_name = CreateWindowExW(0, L"EDIT", L"",
                                          WS_CHILD | ES_AUTOHSCROLL, 0, 0, 104, 24,
                                          hwnd, (HMENU)ID_EDIT_PROV_NAME, hinst, nullptr);
      SendMessageW(s->edit_prov_name, WM_SETFONT, (WPARAM)s->theme.font_mono, TRUE);
      SendMessageW(s->edit_prov_name, 0x00D3 /*EM_SETMARGINS*/, 1 | 2, MAKELPARAM(6, 6));
      SendMessageW(s->edit_prov_name, 0x1501 /*EM_SETCUEBANNER*/, TRUE, reinterpret_cast<LPARAM>(L"name"));
      s->edit_prov_prefix = CreateWindowExW(0, L"EDIT", L"*",
                                            WS_CHILD | ES_AUTOHSCROLL, 0, 0, 64, 24,
                                            hwnd, (HMENU)ID_EDIT_PROV_PREFIX, hinst, nullptr);
      SendMessageW(s->edit_prov_prefix, WM_SETFONT, (WPARAM)s->theme.font_mono, TRUE);
      SendMessageW(s->edit_prov_prefix, 0x00D3 /*EM_SETMARGINS*/, 1 | 2, MAKELPARAM(6, 6));
      SendMessageW(s->edit_prov_prefix, 0x1501 /*EM_SETCUEBANNER*/, TRUE, reinterpret_cast<LPARAM>(L"prefix"));
      s->edit_prov_url = CreateWindowExW(0, L"EDIT", L"http://127.0.0.1:11434/v1",
                                         WS_CHILD | ES_AUTOHSCROLL, 0, 0, 260, 24,
                                         hwnd, (HMENU)ID_EDIT_PROV_URL, hinst, nullptr);
      SendMessageW(s->edit_prov_url, WM_SETFONT, (WPARAM)s->theme.font_mono, TRUE);
      SendMessageW(s->edit_prov_url, 0x00D3 /*EM_SETMARGINS*/, 1 | 2, MAKELPARAM(6, 6));
      SendMessageW(s->edit_prov_url, 0x1501 /*EM_SETCUEBANNER*/, TRUE, reinterpret_cast<LPARAM>(L"http(s)://.../v1"));
      s->edit_prov_key = CreateWindowExW(0, L"EDIT", L"",
                                         WS_CHILD | ES_AUTOHSCROLL, 0, 0, 128, 24,
                                         hwnd, (HMENU)ID_EDIT_PROV_KEY, hinst, nullptr);
      SendMessageW(s->edit_prov_key, WM_SETFONT, (WPARAM)s->theme.font_mono, TRUE);
      SendMessageW(s->edit_prov_key, 0x00D3 /*EM_SETMARGINS*/, 1 | 2, MAKELPARAM(6, 6));
      SendMessageW(s->edit_prov_key, 0x1501 /*EM_SETCUEBANNER*/, TRUE, reinterpret_cast<LPARAM>(L"api_key (opt)"));
      s->btn_add_prov = ui::make_button(hwnd, hinst, ID_BTN_ADD_PROV, "Add Provider", 0, 0, 108, 28,
                                        s->theme.font_bold, BS_OWNERDRAW);

      auto make_prompt_edit = [&](int cid, const wchar_t *cue, int ew) -> HWND {
        HWND e = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_TABSTOP | ES_AUTOHSCROLL,
                                 0, 0, ew, 24, hwnd, (HMENU)static_cast<INT_PTR>(cid), hinst, nullptr);
        SendMessageW(e, WM_SETFONT, (WPARAM)s->theme.font_mono, TRUE);
        SendMessageW(e, 0x00D3 /*EM_SETMARGINS*/, 1 | 2, MAKELPARAM(6, 6));
        SendMessageW(e, 0x1501 /*EM_SETCUEBANNER*/, TRUE, reinterpret_cast<LPARAM>(cue));
        return e;
      };
      s->edit_prompt_name = make_prompt_edit(ID_EDIT_PROMPT_NAME, L"prompt name", 128);
      s->edit_prompt_sys = make_prompt_edit(ID_EDIT_PROMPT_SYS, L"system prompt", 320);
      s->btn_save_prompt = ui::make_button(hwnd, hinst, ID_BTN_SAVE_PROMPT, "Save Prompt", 0, 0, 104, 28,
                                           s->theme.font_bold, BS_OWNERDRAW);
      s->btn_del_prompt = ui::make_button(hwnd, hinst, ID_BTN_DEL_PROMPT, "Delete Prompt", 0, 0, 120, 28,
                                          s->theme.font_ui, BS_OWNERDRAW);
      s->btn_batch_eval = ui::make_button(hwnd, hinst, ID_BTN_BATCH_EVAL, "Batch Suite", 0, 0, 120, 28,
                                          s->theme.font_ui, BS_OWNERDRAW);
      s->edit_eval_model = make_prompt_edit(ID_EDIT_EVAL_MODEL, L"model A", 92);
      s->edit_eval_model_b = make_prompt_edit(ID_EDIT_EVAL_MODEL_B, L"model B", 92);
      s->edit_eval_input = make_prompt_edit(ID_EDIT_EVAL_INPUT, L"eval input", 220);
      s->edit_eval_expect = make_prompt_edit(ID_EDIT_EVAL_EXPECT, L"expected contains", 118);
      s->btn_test_chat = ui::make_button(hwnd, hinst, ID_BTN_TEST_CHAT, "Test Chat", 0, 0, 82, 28,
                                         s->theme.font_bold, BS_OWNERDRAW);
      s->btn_run_eval = ui::make_button(hwnd, hinst, ID_BTN_RUN_EVAL, "Run Eval", 0, 0, 78, 28,
                                        s->theme.font_ui, BS_OWNERDRAW);
      s->btn_compare_eval = ui::make_button(hwnd, hinst, ID_BTN_COMPARE_EVAL, "Compare A/B", 0, 0, 94, 28,
                                            s->theme.font_ui, BS_OWNERDRAW);

      s->btn_upd_check = ui::make_button(hwnd, hinst, ID_BTN_UPD_CHECK, "Check & Update", 0, 0, 130, 26, s->theme.font_bold, BS_OWNERDRAW);
      s->edit_upd_tag = CreateWindowExW(0, L"EDIT", L"latest",
                                        WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL,
                                        0, 0, 150, 24, hwnd, (HMENU)ID_EDIT_UPD_TAG, hinst, nullptr);
      SendMessageW(s->edit_upd_tag, WM_SETFONT, (WPARAM)s->theme.font_mono, TRUE);
      SendMessageW(s->edit_upd_tag, 0x00D3 /*EM_SETMARGINS*/, 1 | 2, MAKELPARAM(6, 6));
      s->lbl_upd_status = CreateWindowExW(0, L"STATIC", L"Not checked yet.",
                                          WS_CHILD | WS_VISIBLE | SS_LEFT | SS_ENDELLIPSIS,
                                          0, 0, 420, 22, hwnd, nullptr, hinst, nullptr);
      SendMessageW(s->lbl_upd_status, WM_SETFONT, (WPARAM)s->theme.font_ui, TRUE);

      s->list_items = CreateWindowExW(0, L"LISTBOX", L"",
                                      WS_CHILD | WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT |
                                      LBS_OWNERDRAWFIXED | LBS_HASSTRINGS,
                                      0, 0, 240, 300, hwnd, (HMENU)ID_LIST_ITEMS, hinst, nullptr);
      SendMessageW(s->list_items, WM_SETFONT, (WPARAM)s->theme.font_ui, TRUE);
      SendMessageW(s->list_items, LB_SETITEMHEIGHT, 0, 68);

      s->edit_out = CreateWindowExW(0, L"EDIT", L"Connecting...",
                                    WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL,
                                    0, 0, 600, 300, hwnd, (HMENU)ID_EDIT_OUT, hinst, nullptr);
      SendMessageW(s->edit_out, WM_SETFONT, (WPARAM)s->theme.font_mono, TRUE);

      RECT cli;
      GetClientRect(hwnd, &cli);
      layout_controls(hwnd, cli.right, cli.bottom);
      if (s->dark) {
        ui::apply_dark_scrollbar(s->edit_out, true);
        ui::apply_dark_scrollbar(s->list_items, true);
      }
      SetTimer(hwnd, ID_TIMER_STATS, 10000, nullptr);
      SetTimer(hwnd, ID_TIMER_SPINNER, 80, nullptr);
      return 0;
    }
    case WM_PAINT:
      paint_main(hwnd);
      return 0;
    case WM_ERASEBKGND:
      return 1;
    case WM_GETMINMAXINFO: {
      MINMAXINFO *mmi = reinterpret_cast<MINMAXINFO *>(lp);
      mmi->ptMinTrackSize.x = 860;
      mmi->ptMinTrackSize.y = 560;
      return 0;
    }
    case WM_SIZE:
      layout_controls(hwnd, LOWORD(lp), HIWORD(lp));
      InvalidateRect(hwnd, nullptr, TRUE);
      return 0;
    case WM_DRAWITEM: {
      if (!g_state) break;
      const DRAWITEMSTRUCT *dis = reinterpret_cast<const DRAWITEMSTRUCT *>(lp);
      if (dis->CtlID == ID_LIST_ITEMS) {
        HDC hdc = dis->hDC;
        const ui::Theme &t = g_state->theme;
        RECT full = dis->rcItem;
        HBRUSH outer_br = CreateSolidBrush(t.white);
        FillRect(hdc, &full, outer_br);
        DeleteObject(outer_br);
        if (dis->itemID == static_cast<UINT>(-1) ||
            dis->itemID >= g_state->current_items.size()) {
          return TRUE;
        }
        const ListItem &it = g_state->current_items[dis->itemID];
        const bool selected = (dis->itemState & ODS_SELECTED) != 0;
        RECT card = {full.left + 2, full.top + 3, full.right - 4, full.bottom - 5};
        const char *tone = it.badge_danger ? "err" : (it.badge_neutral ? "neutral" : "ok");
        ui::draw_list_item(
            hdc,
            card,
            it.title.c_str(),
            it.subtitle.empty() ? nullptr : it.subtitle.c_str(),
            it.badge.empty() ? nullptr : it.badge.c_str(),
            tone,
            t,
            selected);
        return TRUE;
      }
      if (dis->CtlID == ID_BTN_COPY_MCP) {
        const char *lbl = nflow_studio_cli::format_copy_button_label("Copy MCP", g_state->cfg_mcp_copied);
        ui::draw_copy_button(
            dis->hDC,
            dis->rcItem,
            lbl,
            g_state->cfg_mcp_copied,
            g_state->theme,
            (dis->itemState & ODS_DISABLED) != 0);
        return TRUE;
      }
      if (dis->CtlID == ID_CHK_EXACT || dis->CtlID == ID_CHK_SEMANTIC) {
        FillRect(dis->hDC, &dis->rcItem, g_state->theme.br_white);
        const bool on = (dis->CtlID == ID_CHK_EXACT) ? g_state->cfg_exact_on : g_state->cfg_semantic_on;
        const wchar_t *lbl = (dis->CtlID == ID_CHK_EXACT) ? L"Exact Cache" : L"Semantic Cache";
        ui::draw_switch(dis->hDC, dis->rcItem, lbl, on, g_state->theme, (dis->itemState & ODS_DISABLED) != 0);
        return TRUE;
      }
      const bool is_tab = (dis->CtlID >= ID_TAB_0 && dis->CtlID <= ID_TAB_4);
      if (is_tab) {
        const bool is_active = (static_cast<int>(dis->CtlID - ID_TAB_0) == g_state->active_tab);
        ui::draw_tab_button(dis, is_active, g_state->theme);
        return TRUE;
      }
      const bool is_danger =
          (dis->CtlID == ID_BTN_DEL_PROV ||
           dis->CtlID == ID_BTN_DEL_PROMPT ||
           dis->CtlID == ID_BTN_CLEAR_TRACES ||
           dis->CtlID == ID_BTN_CLEAR_CACHE);
      const bool is_primary =
          (!is_danger &&
           (dis->CtlID == ID_BTN_OPEN_WEB ||
            dis->CtlID == ID_BTN_APPLY_URL ||
            dis->CtlID == ID_BTN_SAVE_CFG ||
            dis->CtlID == ID_BTN_SAVE_PROMPT ||
            dis->CtlID == ID_BTN_RUN_EVAL ||
            dis->CtlID == ID_BTN_SEARCH_TRACES ||
            dis->CtlID == ID_BTN_UPD_CHECK ||
            dis->CtlID == ID_BTN_ADD_PROV));
      ui::draw_owner_button(dis, is_primary, g_state->theme, is_danger);
      return TRUE;
    }
    case WM_APP_UPD_CHECK_DONE: {
      if (!g_state) break;
      std::string *res = reinterpret_cast<std::string *>(lp);
      g_state->upd_busy = false;
      if (g_state->btn_upd_check) EnableWindow(g_state->btn_upd_check, TRUE);
      if (res) {
        g_state->upd_status = *res;
        g_state->status_msg = *res;
        if (g_state->lbl_upd_status) SetWindowTextA(g_state->lbl_upd_status, res->c_str());
        delete res;
      }
      InvalidateRect(hwnd, nullptr, FALSE);
      return 0;
    }
    case WM_APP_UPD_INSTALL_DONE: {
      if (!g_state) break;
      std::string *res = reinterpret_cast<std::string *>(lp);
      if (res) {
        g_state->upd_status = *res;
        g_state->status_msg = *res;
        if (g_state->lbl_upd_status) SetWindowTextA(g_state->lbl_upd_status, res->c_str());
        delete res;
      }
      if (wp != 0) {
        g_state->upd_busy = false;
        if (g_state->btn_upd_check) EnableWindow(g_state->btn_upd_check, TRUE);
      }
      InvalidateRect(hwnd, nullptr, FALSE);
      return 0;
    }
    case WM_APP_REFRESH_DONE: {
      struct RefreshSnap {
        bool online;
        std::string raw_health, raw_stats, raw_providers, raw_traces, raw_prompts, raw_config;
      };
      RefreshSnap *snap = reinterpret_cast<RefreshSnap *>(lp);
      if (snap && g_state) {
        g_state->refresh_busy = false;
        g_state->online = snap->online;
        g_state->raw_health = std::move(snap->raw_health);
        g_state->raw_stats = std::move(snap->raw_stats);
        if (snap->online) {
          g_state->raw_providers = std::move(snap->raw_providers);
          g_state->raw_traces = std::move(snap->raw_traces);
          g_state->raw_prompts = std::move(snap->raw_prompts);
          g_state->raw_config = std::move(snap->raw_config);
        }
        g_state->apply_overview_summary(snap->online);
        g_state->render_active_tab();
        InvalidateRect(hwnd, nullptr, TRUE);
      }
      delete snap;
      return 0;
    }
    case WM_TIMER:
      if (wp == ID_TIMER_STATS && g_state && g_state->active_tab == 0) {
        g_state->refresh();
      } else if (wp == ID_TIMER_SPINNER && g_state) {
        if (!g_state->overview_loaded || g_state->upd_busy) {
          g_state->spinner_phase = (g_state->spinner_phase + 24) % 360;
          if (g_state->active_tab == 0) {
            RECT cli;
            GetClientRect(hwnd, &cli);
            const int cw = cli.right - 44;
            RECT dirty = {36, 504, 36 + (cw - 28 > 100 ? cw - 28 : 100), 534};
            InvalidateRect(hwnd, &dirty, FALSE);
          }
        } else {
          KillTimer(hwnd, ID_TIMER_SPINNER);
        }
      } else if (wp == ID_TIMER_COPY_MCP && g_state) {
        g_state->cfg_mcp_copied = false;
        KillTimer(hwnd, ID_TIMER_COPY_MCP);
        if (g_state->btn_copy_mcp) {
          InvalidateRect(g_state->btn_copy_mcp, nullptr, FALSE);
        }
      }
      return 0;
    case WM_COMMAND: {
      if (!g_state) break;
      const int id = LOWORD(wp);
      const int code = HIWORD(wp);
      if (id == ID_LIST_ITEMS && code == LBN_SELCHANGE) {
        int sel = static_cast<int>(SendMessageW(g_state->list_items, LB_GETCURSEL, 0, 0));
        if (sel >= 0 && static_cast<size_t>(sel) < g_state->current_items.size()) {
          g_state->set_detail_text(g_state->current_items[static_cast<size_t>(sel)].detail);
        }
      } else if (id >= ID_TAB_0 && id <= ID_TAB_4) {
        switch_tab(id - ID_TAB_0);
      } else if (id == ID_BTN_REFRESH) {
        g_state->refresh();
      } else if (id == ID_BTN_APPLY_URL) {
        if (!g_state->sync_url_from_edit()) {
          g_state->status_msg = "Invalid nflowd URL (expected http://host:port).";
          InvalidateRect(hwnd, nullptr, FALSE);
          return 0;
        }
        g_state->refresh();
      } else if (id == ID_CHK_EXACT || id == ID_CHK_SEMANTIC) {
        if (id == ID_CHK_EXACT) {
          g_state->cfg_exact_on = !g_state->cfg_exact_on;
          if (g_state->chk_exact) InvalidateRect(g_state->chk_exact, nullptr, FALSE);
        } else {
          g_state->cfg_semantic_on = !g_state->cfg_semantic_on;
          if (g_state->chk_semantic) InvalidateRect(g_state->chk_semantic, nullptr, FALSE);
        }
        g_state->status_msg = nflow_studio_cli::format_config_toggle_status(
            g_state->cfg_exact_on, g_state->cfg_semantic_on);
        InvalidateRect(hwnd, nullptr, FALSE);
      } else if (id == ID_BTN_SAVE_CFG) {
        char th_buf[32] = {0}, rps_buf[32] = {0}, tm_buf[32] = {0}, bd_buf[32] = {0};
        if (g_state->edit_thresh) GetWindowTextA(g_state->edit_thresh, th_buf, static_cast<int>(sizeof(th_buf) - 1));
        if (g_state->edit_rps) GetWindowTextA(g_state->edit_rps, rps_buf, static_cast<int>(sizeof(rps_buf) - 1));
        if (g_state->edit_timeout) GetWindowTextA(g_state->edit_timeout, tm_buf, static_cast<int>(sizeof(tm_buf) - 1));
        if (g_state->edit_budget) GetWindowTextA(g_state->edit_budget, bd_buf, static_cast<int>(sizeof(bd_buf) - 1));
        double thresh_val = 0.92;
        if (!nflow_studio_cli::parse_double_range(th_buf, 0.0, 1.0, &thresh_val)) {
          g_state->status_msg = "Invalid semantic_threshold (expected 0.00..1.00).";
          InvalidateRect(hwnd, nullptr, FALSE);
          return 0;
        }
        const bool ex = g_state->cfg_exact_on;
        const bool sm = g_state->cfg_semantic_on;
        std::string payload, err;
        if (!nflow_studio_cli::build_config_patch_json(ex, sm, thresh_val, rps_buf, tm_buf, bd_buf, &payload, &err)) {
          g_state->status_msg = err.empty() ? "Invalid runtime config values." : err;
          InvalidateRect(hwnd, nullptr, FALSE);
          return 0;
        }
        nflow_http_response_t res;
        std::memset(&res, 0, sizeof(res));
        nflow_status_t st = nflow_http_request(g_state->host.c_str(), g_state->port, "POST", "/api/config",
                                               g_state->api_key.empty() ? nullptr : g_state->api_key.c_str(), nullptr,
                                               "application/json", payload.c_str(), payload.size(), 3000, &res);
        int code_http = res.status_code;
        nflow_http_response_free(&res);
        if (st == NFLOW_OK && code_http == 200) {
          g_state->status_msg = "Runtime config applied to nflowd.";
          g_state->refresh();
        } else if (st == NFLOW_OK && code_http == 401) {
          g_state->status_msg = "Unauthorized (401): provide valid --api-key for /api/config.";
          InvalidateRect(hwnd, nullptr, FALSE);
        } else {
          g_state->status_msg = "Failed to save config (HTTP " + std::to_string(code_http) + ").";
          InvalidateRect(hwnd, nullptr, FALSE);
        }
      } else if (id == ID_BTN_ADD_PROV) {
        char pname[80] = {0}, pprefix[80] = {0}, purl[320] = {0}, pkey[320] = {0};
        if (g_state->edit_prov_name) GetWindowTextA(g_state->edit_prov_name, pname, static_cast<int>(sizeof(pname) - 1));
        if (g_state->edit_prov_prefix) GetWindowTextA(g_state->edit_prov_prefix, pprefix, static_cast<int>(sizeof(pprefix) - 1));
        if (g_state->edit_prov_url) GetWindowTextA(g_state->edit_prov_url, purl, static_cast<int>(sizeof(purl) - 1));
        if (g_state->edit_prov_key) GetWindowTextA(g_state->edit_prov_key, pkey, static_cast<int>(sizeof(pkey) - 1));
        std::string payload, err;
        const char *eff_prefix = pprefix[0] ? pprefix : "*";
        if (!nflow_studio_cli::build_provider_upsert_json(pname, eff_prefix, purl, pkey, &payload, &err)) {
          g_state->status_msg = err.empty() ? "Invalid provider inputs." : err;
          InvalidateRect(hwnd, nullptr, FALSE);
          return 0;
        }
        nflow_http_response_t res;
        std::memset(&res, 0, sizeof(res));
        nflow_status_t st = nflow_http_request(g_state->host.c_str(), g_state->port, "POST", "/api/providers",
                                               g_state->api_key.empty() ? nullptr : g_state->api_key.c_str(), nullptr,
                                               "application/json", payload.c_str(), payload.size(),
                                               3000, &res);
        int code_http = res.status_code;
        nflow_http_response_free(&res);
        if (st == NFLOW_OK && (code_http == 200 || code_http == 201)) {
          if (g_state->edit_prov_name) SetWindowTextA(g_state->edit_prov_name, "");
          if (g_state->edit_prov_key) SetWindowTextA(g_state->edit_prov_key, "");
          g_state->status_msg = std::string("Added provider '") + pname + "'.";
          g_state->refresh();
        } else if (st == NFLOW_OK && code_http == 401) {
          g_state->status_msg = "Unauthorized (401): provide valid --api-key for /api/providers.";
          InvalidateRect(hwnd, nullptr, FALSE);
        } else {
          g_state->status_msg = std::string("Failed to add provider '") + pname + "' (HTTP " + std::to_string(code_http) + ").";
          InvalidateRect(hwnd, nullptr, FALSE);
        }
      } else if (id == ID_BTN_DEL_PROV) {
        int sel = static_cast<int>(SendMessageW(g_state->list_items, LB_GETCURSEL, 0, 0));
        if (sel >= 0 && static_cast<size_t>(sel) < g_state->current_items.size()) {
          std::string pname = State::extract_str(g_state->current_items[static_cast<size_t>(sel)].detail, "name");
          if (!pname.empty()) {
            const auto confirm = nflow_studio_cli::confirm_delete_provider_copy(pname);
            const std::string full_title = "nflow Studio - " + confirm.title;
            if (!ui::confirm_dialog(hwnd, full_title.c_str(), confirm.message.c_str(), true)) {
              return 0;
            }
            std::string path = nflow_studio_cli::build_provider_action_path(pname.c_str(), nullptr);
            nflow_http_response_t res;
            std::memset(&res, 0, sizeof(res));
            nflow_status_t st = nflow_http_request(g_state->host.c_str(), g_state->port, "DELETE", path.c_str(),
                                                   g_state->api_key.empty() ? nullptr : g_state->api_key.c_str(), nullptr,
                                                   "application/json", nullptr, 0, 3000, &res);
            int code_http = res.status_code;
            nflow_http_response_free(&res);
            if (st == NFLOW_OK && code_http >= 200 && code_http < 300) {
              g_state->status_msg = "Deleted provider '" + pname + "'.";
              g_state->refresh();
            } else if (st == NFLOW_OK && code_http == 401) {
              g_state->status_msg = "Unauthorized (401): provide valid --api-key to delete provider.";
              InvalidateRect(hwnd, nullptr, FALSE);
            } else {
              g_state->status_msg = "Failed to delete provider '" + pname + "' (HTTP " + std::to_string(code_http) + ").";
              InvalidateRect(hwnd, nullptr, FALSE);
            }
          }
        }
      } else if (id == ID_BTN_PROBE_PROV) {
        nflow_http_response_t res;
        std::memset(&res, 0, sizeof(res));
        nflow_status_t st = nflow_http_request(g_state->host.c_str(), g_state->port, "GET", "/api/providers/health",
                                               g_state->api_key.empty() ? nullptr : g_state->api_key.c_str(), nullptr,
                                               "application/json", nullptr, 0, 5000, &res);
        int code_http = res.status_code;
        std::string rbody = (st == NFLOW_OK && res.body) ? std::string(res.body, res.body_len) : "";
        nflow_http_response_free(&res);
        if (!rbody.empty()) {
          g_state->set_detail_text("[Provider Health - GET /api/providers/health]\r\n" + State::pretty_json(rbody));
        }
        if (st == NFLOW_OK && code_http == 200) {
          g_state->status_msg = "Probed all provider health endpoints.";
        } else if (st == NFLOW_OK && code_http == 401) {
          g_state->status_msg = "Unauthorized (401): provide valid --api-key for /api/providers/health.";
        } else {
          g_state->status_msg = "Provider health probe failed (HTTP " + std::to_string(code_http) + ").";
        }
        InvalidateRect(hwnd, nullptr, FALSE);
      } else if (id == ID_BTN_SAVE_PROV) {
        std::string payload, err;
        if (!nflow_studio_cli::build_providers_save_json(nullptr, &payload, &err)) {
          g_state->status_msg = err.empty() ? "Invalid providers save payload." : err;
          InvalidateRect(hwnd, nullptr, FALSE);
          return 0;
        }
        nflow_http_response_t res;
        std::memset(&res, 0, sizeof(res));
        nflow_status_t st = nflow_http_request(g_state->host.c_str(), g_state->port, "POST", "/api/providers/save",
                                               g_state->api_key.empty() ? nullptr : g_state->api_key.c_str(), nullptr,
                                               "application/json", payload.c_str(), payload.size(), 3000, &res);
        int code_http = res.status_code;
        nflow_http_response_free(&res);
        if (st == NFLOW_OK && code_http == 200) {
          g_state->status_msg = "Saved providers configuration to disk.";
        } else if (st == NFLOW_OK && code_http == 401) {
          g_state->status_msg = "Unauthorized (401): provide valid --api-key for /api/providers/save.";
        } else {
          g_state->status_msg = "Save providers failed (HTTP " + std::to_string(code_http) + ").";
        }
        InvalidateRect(hwnd, nullptr, FALSE);
      } else if (id == ID_BTN_RESET_CB) {
        int sel = static_cast<int>(SendMessageW(g_state->list_items, LB_GETCURSEL, 0, 0));
        if (sel >= 0 && static_cast<size_t>(sel) < g_state->current_items.size()) {
          std::string pname = State::extract_str(g_state->current_items[static_cast<size_t>(sel)].detail, "name");
          if (!pname.empty()) {
            std::string path = nflow_studio_cli::build_provider_action_path(pname.c_str(), "/reset-circuit");
            nflow_http_response_t res;
            std::memset(&res, 0, sizeof(res));
            nflow_status_t st = nflow_http_request(g_state->host.c_str(), g_state->port, "POST", path.c_str(),
                                                   g_state->api_key.empty() ? nullptr : g_state->api_key.c_str(), nullptr,
                                                   "application/json", "{}", 2, 3000, &res);
            int code_http = res.status_code;
            nflow_http_response_free(&res);
            if (st == NFLOW_OK && code_http == 200) {
              g_state->status_msg = "Reset circuit breaker for " + pname;
              g_state->refresh();
            } else if (st == NFLOW_OK && code_http == 401) {
              g_state->status_msg = "Unauthorized (401): provide valid --api-key to reset circuit.";
              InvalidateRect(hwnd, nullptr, FALSE);
            } else {
              g_state->status_msg = "Reset circuit failed (HTTP " + std::to_string(code_http) + ").";
              InvalidateRect(hwnd, nullptr, FALSE);
            }
          }
        }
      } else if (id == ID_BTN_FILTER_TRACES ||
                 (id == ID_COMBO_TRACE_FILTER && HIWORD(wp) == CBN_SELCHANGE) ||
                 (id == ID_EDIT_TRACE_QUERY && HIWORD(wp) == EN_CHANGE && g_state->active_tab == 2)) {
        if (g_state->combo_trace_filter) {
          LRESULT cur = SendMessageW(g_state->combo_trace_filter, CB_GETCURSEL, 0, 0);
          g_state->trace_filter_idx = (cur >= 0 && cur <= 3) ? static_cast<int>(cur) : 0;
        }
        apply_trace_filter_change(hwnd);
      } else if (id == ID_BTN_TRACE_PREV || id == ID_BTN_TRACE_NEXT) {
        if (id == ID_BTN_TRACE_PREV && g_state->trace_page > 0U) {
          g_state->trace_page--;
        } else if (id == ID_BTN_TRACE_NEXT && g_state->trace_can_next) {
          g_state->trace_page++;
        }
        g_state->populate_list();
        if (!g_state->current_items.empty()) {
          g_state->set_detail_text(g_state->current_items[0].detail);
        } else {
          g_state->set_detail_text("No traces match the current filter.");
        }
        g_state->status_msg = "Traces: " + g_state->trace_page_info;
        InvalidateRect(hwnd, nullptr, FALSE);
      } else if (id == ID_BTN_SEARCH_TRACES) {
        char qbuf[260] = {0};
        if (g_state->edit_trace_query) GetWindowTextA(g_state->edit_trace_query, qbuf, static_cast<int>(sizeof(qbuf) - 1));
        if (!qbuf[0]) {
          g_state->refresh();
          return 0;
        }
        std::string path, err;
        if (!nflow_studio_cli::build_trace_search_path_checked(qbuf, &path, &err)) {
          g_state->status_msg = err.empty() ? "Invalid trace search query." : err;
          InvalidateRect(hwnd, nullptr, FALSE);
          return 0;
        }
        nflow_http_response_t res;
        std::memset(&res, 0, sizeof(res));
        nflow_status_t st = nflow_http_request(g_state->host.c_str(), g_state->port, "GET", path.c_str(),
                                               g_state->api_key.empty() ? nullptr : g_state->api_key.c_str(), nullptr,
                                               "application/json", nullptr, 0, 5000, &res);
        int code_http = res.status_code;
        std::string rbody = (st == NFLOW_OK && res.body) ? std::string(res.body, res.body_len) : "";
        nflow_http_response_free(&res);
        g_state->set_detail_text(rbody.empty() ? "No matching traces."
                                               : ("[BM25 Trace Search - GET " + path + "]\r\n" + State::pretty_json(rbody)));
        if (st == NFLOW_OK && code_http == 200) {
          g_state->status_msg = std::string("BM25 trace search on nbase: ") + qbuf;
        } else if (st == NFLOW_OK && code_http == 401) {
          g_state->status_msg = "Unauthorized (401): provide valid --api-key for /api/traces/search.";
        } else {
          g_state->status_msg = "Trace search failed (HTTP " + std::to_string(code_http) + ").";
        }
        InvalidateRect(hwnd, nullptr, FALSE);
      } else if (id == ID_BTN_RECALL_MEMORY) {
        char qbuf[2052] = {0};
        if (g_state->edit_trace_query) GetWindowTextA(g_state->edit_trace_query, qbuf, static_cast<int>(sizeof(qbuf) - 1));
        std::string payload, err;
        if (!nflow_studio_cli::build_memory_recall_json(qbuf, nullptr, &payload, &err)) {
          g_state->status_msg = err.empty() ? "Invalid memory recall query." : err;
          InvalidateRect(hwnd, nullptr, FALSE);
          return 0;
        }
        nflow_http_response_t res;
        std::memset(&res, 0, sizeof(res));
        nflow_status_t st = nflow_http_request(g_state->host.c_str(), g_state->port, "POST", "/api/memory/recall",
                                               g_state->api_key.empty() ? nullptr : g_state->api_key.c_str(), nullptr,
                                               "application/json", payload.c_str(), payload.size(), 5000, &res);
        int code_http = res.status_code;
        std::string rbody = (st == NFLOW_OK && res.body) ? std::string(res.body, res.body_len) : "";
        nflow_http_response_free(&res);
        g_state->set_detail_text(rbody.empty() ? "No recalled agent memory."
                                               : ("[Agent Memory Recall - POST /api/memory/recall]\r\n" + State::pretty_json(rbody)));
        if (st == NFLOW_OK && code_http == 200) {
          g_state->status_msg = std::string("Recalled agent memory on nbase: ") + qbuf;
        } else if (st == NFLOW_OK && code_http == 401) {
          g_state->status_msg = "Unauthorized (401): provide valid --api-key for /api/memory/recall.";
        } else if (st == NFLOW_OK && code_http == 502) {
          g_state->status_msg = "nbase unreachable for /api/memory/recall (HTTP 502).";
        } else {
          g_state->status_msg = "Memory recall failed (HTTP " + std::to_string(code_http) + ").";
        }
        InvalidateRect(hwnd, nullptr, FALSE);
      } else if (id == ID_BTN_NBASE_STATUS) {
        nflow_http_response_t res;
        std::memset(&res, 0, sizeof(res));
        nflow_status_t st = nflow_http_request(g_state->host.c_str(), g_state->port, "GET", "/api/nbase/status",
                                               g_state->api_key.empty() ? nullptr : g_state->api_key.c_str(), nullptr,
                                               "application/json", nullptr, 0, 3000, &res);
        int code_http = res.status_code;
        std::string rbody = (st == NFLOW_OK && res.body) ? std::string(res.body, res.body_len) : "";
        nflow_http_response_free(&res);
        g_state->set_detail_text(rbody.empty() ? "No response from /api/nbase/status."
                                               : ("[nbase Status - GET /api/nbase/status]\r\n" + State::pretty_json(rbody)));
        if (st == NFLOW_OK && code_http == 200) {
          bool reachable = false;
          char nbh[128] = {0};
          int64_t nbp = 0;
          nflow_json_get_bool(rbody.c_str(), "reachable", &reachable);
          nflow_json_get_string(rbody.c_str(), "host", nbh, sizeof(nbh));
          nflow_json_get_i64(rbody.c_str(), "port", &nbp);
          g_state->status_msg = std::string("nbase semantic backend ") + (reachable ? "ONLINE" : "OFFLINE") +
                                (nbh[0] ? (std::string(" (") + nbh + ":" + std::to_string(nbp) + ")") : "");
        } else if (st == NFLOW_OK && code_http == 401) {
          g_state->status_msg = "Unauthorized (401): provide valid --api-key for /api/nbase/status.";
        } else {
          g_state->status_msg = "nbase status probe failed (HTTP " + std::to_string(code_http) + ").";
        }
        InvalidateRect(hwnd, nullptr, FALSE);
      } else if (id == ID_BTN_EXPORT_TRACES) {
        nflow_http_response_t res;
        std::memset(&res, 0, sizeof(res));
        nflow_status_t st = nflow_http_request(g_state->host.c_str(), g_state->port, "GET", "/api/traces/export",
                                               g_state->api_key.empty() ? nullptr : g_state->api_key.c_str(), nullptr,
                                               "application/json", nullptr, 0, 5000, &res);
        int code_http = res.status_code;
        std::string rbody = (st == NFLOW_OK && res.body) ? std::string(res.body, res.body_len) : "";
        nflow_http_response_free(&res);
        if (!rbody.empty()) {
          g_state->set_detail_text("[Exported Traces JSONL - GET /api/traces/export]\r\n" + rbody);
        } else if (st == NFLOW_OK && code_http == 200) {
          g_state->set_detail_text("[Exported Traces JSONL - GET /api/traces/export]\r\n(no traces)");
        }
        if (st == NFLOW_OK && code_http == 200) {
          g_state->status_msg = "Exported gateway traces (JSONL).";
        } else if (st == NFLOW_OK && code_http == 401) {
          g_state->status_msg = "Unauthorized (401): provide valid --api-key for /api/traces/export.";
        } else {
          g_state->status_msg = "Export traces failed (HTTP " + std::to_string(code_http) + ").";
        }
        InvalidateRect(hwnd, nullptr, FALSE);
      } else if (id == ID_BTN_SAVE_TRACES) {
        nflow_http_response_t res;
        std::memset(&res, 0, sizeof(res));
        nflow_status_t st = nflow_http_request(g_state->host.c_str(), g_state->port, "GET", "/api/traces/export",
                                               g_state->api_key.empty() ? nullptr : g_state->api_key.c_str(), nullptr,
                                               "application/json", nullptr, 0, 5000, &res);
        int code_http = res.status_code;
        std::string rbody = (st == NFLOW_OK && res.body) ? std::string(res.body, res.body_len) : "";
        nflow_http_response_free(&res);
        if (st == NFLOW_OK && code_http == 401) {
          g_state->status_msg = "Unauthorized (401): provide valid --api-key for /api/traces/export.";
          InvalidateRect(hwnd, nullptr, FALSE);
          return 0;
        }
        if (st != NFLOW_OK || code_http != 200) {
          g_state->status_msg = "Export traces failed (HTTP " + std::to_string(code_http) + ").";
          InvalidateRect(hwnd, nullptr, FALSE);
          return 0;
        }
        if (rbody.find_first_not_of(" \t\r\n") == std::string::npos) {
          g_state->set_detail_text("[Exported Traces JSONL - GET /api/traces/export]\r\n(no traces)");
          g_state->status_msg = "No exported traces to save.";
          InvalidateRect(hwnd, nullptr, FALSE);
          return 0;
        }
        g_state->set_detail_text("[Exported Traces JSONL - GET /api/traces/export]\r\n" + rbody);
        wchar_t wpath[MAX_PATH] = L"nflow-traces.jsonl";
        OPENFILENAMEW ofn;
        std::memset(&ofn, 0, sizeof(ofn));
        ofn.lStructSize = sizeof(ofn);
        ofn.hwndOwner = hwnd;
        ofn.lpstrFilter = L"JSON Lines (*.jsonl)\0*.jsonl\0All Files\0*.*\0";
        ofn.lpstrDefExt = L"jsonl";
        ofn.lpstrFile = wpath;
        ofn.nMaxFile = MAX_PATH;
        ofn.lpstrTitle = L"Save Exported Traces (JSONL)";
        ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
        if (GetSaveFileNameW(&ofn)) {
          char narrow[MAX_PATH * 3] = {0};
          int np = WideCharToMultiByte(CP_ACP, 0, wpath, -1, narrow, static_cast<int>(sizeof(narrow)), nullptr, nullptr);
          size_t lines = 0U;
          std::string err;
          if (np <= 0 || !nflow_studio_cli::write_traces_jsonl_file(narrow, rbody, &lines, &err)) {
            g_state->status_msg = err.empty() ? "Failed to save JSONL traces." : err;
          } else {
            g_state->status_msg = "Saved " + std::to_string(static_cast<unsigned long long>(lines)) +
                                  " trace line(s) to " + std::string(narrow) + ".";
          }
          InvalidateRect(hwnd, nullptr, FALSE);
        }
      } else if (id == ID_BTN_CLEAR_TRACES) {
        const auto confirm = nflow_studio_cli::confirm_clear_traces_copy();
        const std::string full_title = "nflow Studio - " + confirm.title;
        if (!ui::confirm_dialog(hwnd, full_title.c_str(), confirm.message.c_str(), true)) {
          return 0;
        }
        nflow_http_response_t res;
        std::memset(&res, 0, sizeof(res));
        nflow_status_t st = nflow_http_request(g_state->host.c_str(), g_state->port, "POST", "/api/traces/clear",
                                               g_state->api_key.empty() ? nullptr : g_state->api_key.c_str(), nullptr,
                                               "application/json", "{}", 2, 3000, &res);
        int code_http = res.status_code;
        nflow_http_response_free(&res);
        if (st == NFLOW_OK && code_http == 200) {
          g_state->trace_page = 0U;
          g_state->status_msg = "Cleared gateway traces.";
          g_state->refresh();
        } else if (st == NFLOW_OK && code_http == 401) {
          g_state->status_msg = "Unauthorized (401): provide valid --api-key for /api/traces/clear.";
          InvalidateRect(hwnd, nullptr, FALSE);
        } else {
          g_state->status_msg = "Failed to clear traces (HTTP " + std::to_string(code_http) + ").";
          InvalidateRect(hwnd, nullptr, FALSE);
        }
      } else if (id == ID_BTN_SAVE_PROMPT) {
        char pname[160] = {0}, psys[4096] = {0};
        if (g_state->edit_prompt_name) GetWindowTextA(g_state->edit_prompt_name, pname, static_cast<int>(sizeof(pname) - 1));
        if (g_state->edit_prompt_sys) GetWindowTextA(g_state->edit_prompt_sys, psys, static_cast<int>(sizeof(psys) - 1));
        std::string payload, err;
        if (!nflow_studio_cli::build_prompt_upsert_json(pname, psys, &payload, &err)) {
          g_state->status_msg = err.empty() ? "Invalid prompt inputs." : err;
          InvalidateRect(hwnd, nullptr, FALSE);
          return 0;
        }
        nflow_http_response_t res;
        std::memset(&res, 0, sizeof(res));
        nflow_status_t st = nflow_http_request(g_state->host.c_str(), g_state->port, "POST", "/api/prompts",
                                               g_state->api_key.empty() ? nullptr : g_state->api_key.c_str(), nullptr,
                                               "application/json", payload.c_str(), payload.size(), 3000, &res);
        int code_http = res.status_code;
        nflow_http_response_free(&res);
        if (st == NFLOW_OK && (code_http == 200 || code_http == 201)) {
          if (g_state->edit_prompt_name) SetWindowTextA(g_state->edit_prompt_name, "");
          if (g_state->edit_prompt_sys) SetWindowTextA(g_state->edit_prompt_sys, "");
          g_state->status_msg = std::string("Saved prompt version: ") + pname;
          g_state->refresh();
        } else if (st == NFLOW_OK && code_http == 401) {
          g_state->status_msg = "Unauthorized (401): provide valid --api-key for /api/prompts.";
          InvalidateRect(hwnd, nullptr, FALSE);
        } else {
          g_state->status_msg = "Failed to save prompt (HTTP " + std::to_string(code_http) + ").";
          InvalidateRect(hwnd, nullptr, FALSE);
        }
      } else if (id == ID_BTN_DEL_PROMPT) {
        int sel = g_state->list_items ? static_cast<int>(SendMessageW(g_state->list_items, LB_GETCURSEL, 0, 0)) : LB_ERR;
        if (sel >= 0 && static_cast<size_t>(sel) < g_state->current_items.size()) {
          const std::string &pname = g_state->current_items[static_cast<size_t>(sel)].title;
          if (!pname.empty()) {
            const auto confirm = nflow_studio_cli::confirm_delete_prompt_copy(pname);
            const std::string full_title = "nflow Studio - " + confirm.title;
            if (!ui::confirm_dialog(hwnd, full_title.c_str(), confirm.message.c_str(), true)) {
              return 0;
            }
            std::string path = "/api/prompts/" + nflow_studio_cli::url_encode_segment(pname.c_str());
            nflow_http_response_t res;
            std::memset(&res, 0, sizeof(res));
            nflow_status_t st = nflow_http_request(g_state->host.c_str(), g_state->port, "DELETE", path.c_str(),
                                                   g_state->api_key.empty() ? nullptr : g_state->api_key.c_str(), nullptr,
                                                   "application/json", nullptr, 0, 3000, &res);
            int code_http = res.status_code;
            nflow_http_response_free(&res);
            if (st == NFLOW_OK && code_http >= 200 && code_http < 300) {
              g_state->status_msg = "Deleted prompt '" + pname + "'.";
              g_state->refresh();
            } else if (st == NFLOW_OK && code_http == 401) {
              g_state->status_msg = "Unauthorized (401): provide valid --api-key to delete prompt.";
              InvalidateRect(hwnd, nullptr, FALSE);
            } else {
              g_state->status_msg = "Failed to delete prompt '" + pname + "' (HTTP " + std::to_string(code_http) + ").";
              InvalidateRect(hwnd, nullptr, FALSE);
            }
          }
        }
      } else if (id == ID_BTN_RUN_EVAL) {
        char emdl[128] = {0}, ein[2048] = {0}, eexp[512] = {0};
        if (g_state->edit_eval_model) GetWindowTextA(g_state->edit_eval_model, emdl, static_cast<int>(sizeof(emdl) - 1));
        if (g_state->edit_eval_input) GetWindowTextA(g_state->edit_eval_input, ein, static_cast<int>(sizeof(ein) - 1));
        if (g_state->edit_eval_expect) GetWindowTextA(g_state->edit_eval_expect, eexp, static_cast<int>(sizeof(eexp) - 1));
        std::string payload, err;
        if (!nflow_studio_cli::build_eval_run_json("win-studio", emdl, ein, eexp, &payload, &err)) {
          g_state->status_msg = err.empty() ? "Invalid eval inputs." : err;
          InvalidateRect(hwnd, nullptr, FALSE);
          return 0;
        }
        nflow_http_response_t res;
        std::memset(&res, 0, sizeof(res));
        nflow_status_t st = nflow_http_request(g_state->host.c_str(), g_state->port, "POST", "/api/evals/run",
                                               g_state->api_key.empty() ? nullptr : g_state->api_key.c_str(), nullptr,
                                               "application/json", payload.c_str(), payload.size(), 5000, &res);
        int code_http = res.status_code;
        std::string rbody = (st == NFLOW_OK && res.body) ? std::string(res.body, res.body_len) : "";
        nflow_http_response_free(&res);
        if (!rbody.empty()) {
          g_state->set_detail_text("[Quick Eval Result - POST /api/evals/run]\r\n" + State::pretty_json(rbody));
        }
        if (st == NFLOW_OK && code_http == 200) {
          g_state->status_msg = "Eval finished.";
        } else if (st == NFLOW_OK && code_http == 401) {
          g_state->status_msg = "Unauthorized (401): provide valid --api-key for /api/evals/run.";
        } else {
          g_state->status_msg = "Eval failed (HTTP " + std::to_string(code_http) + ").";
        }
        InvalidateRect(hwnd, nullptr, FALSE);
      } else if (id == ID_BTN_TEST_CHAT) {
        char emdl[128] = {0}, psys[4096] = {0}, ein[4096] = {0};
        if (g_state->edit_eval_model) GetWindowTextA(g_state->edit_eval_model, emdl, static_cast<int>(sizeof(emdl) - 1));
        if (g_state->edit_prompt_sys) GetWindowTextA(g_state->edit_prompt_sys, psys, static_cast<int>(sizeof(psys) - 1));
        if (g_state->edit_eval_input) GetWindowTextA(g_state->edit_eval_input, ein, static_cast<int>(sizeof(ein) - 1));
        std::string payload, err;
        if (!nflow_studio_cli::build_chat_completions_json(emdl, psys, ein, &payload, &err)) {
          g_state->status_msg = err.empty() ? "Invalid chat completion inputs." : err;
          InvalidateRect(hwnd, nullptr, FALSE);
          return 0;
        }
        nflow_http_response_t res;
        std::memset(&res, 0, sizeof(res));
        auto t0 = std::chrono::steady_clock::now();
        nflow_status_t st = nflow_http_request(g_state->host.c_str(), g_state->port, "POST", "/v1/chat/completions",
                                               g_state->api_key.empty() ? nullptr : g_state->api_key.c_str(), nullptr,
                                               "application/json", payload.c_str(), payload.size(), 15000, &res);
        double elapsed_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        int code_http = res.status_code;
        std::string rbody = (st == NFLOW_OK && res.body) ? std::string(res.body, res.body_len) : "";
        nflow_http_response_free(&res);
        if (st == NFLOW_OK && code_http == 200) {
          auto sum = nflow_studio_cli::summarize_chat_completion_response(rbody, emdl, elapsed_ms);
          std::string hdr_crlf;
          hdr_crlf.reserve(sum.detail_header.size() + 8U);
          for (char c : sum.detail_header) {
            if (c == '\n') hdr_crlf += "\r\n";
            else hdr_crlf.push_back(c);
          }
          std::string detail = "[Chat Completion - POST /v1/chat/completions]\r\n" + hdr_crlf;
          if (!rbody.empty()) {
            if (!hdr_crlf.empty()) detail += "\r\n";
            detail += State::pretty_json(rbody);
          }
          g_state->set_detail_text(detail);
          g_state->status_msg = sum.status_line;
          g_state->refresh();
        } else {
          if (!rbody.empty()) {
            g_state->set_detail_text("[Chat Completion - POST /v1/chat/completions]\r\n" + State::pretty_json(rbody));
          }
          if (st == NFLOW_OK && code_http == 401) {
            g_state->status_msg = "Unauthorized (401): provide valid --api-key for /v1/chat/completions.";
          } else if (st == NFLOW_OK && code_http == 402) {
            g_state->status_msg = "Daily budget cap reached (HTTP 402) on /v1/chat/completions.";
          } else if (st == NFLOW_OK && code_http == 429) {
            g_state->status_msg = "Rate limited (HTTP 429) on /v1/chat/completions.";
          } else {
            g_state->status_msg = "Chat completion failed (HTTP " + std::to_string(code_http) + ").";
          }
        }
        InvalidateRect(hwnd, nullptr, FALSE);
      } else if (id == ID_BTN_COMPARE_EVAL) {
        char ma[128] = {0}, mb[128] = {0}, ein[1056] = {0}, eexp[320] = {0};
        if (g_state->edit_eval_model) GetWindowTextA(g_state->edit_eval_model, ma, static_cast<int>(sizeof(ma) - 1));
        if (g_state->edit_eval_model_b) GetWindowTextA(g_state->edit_eval_model_b, mb, static_cast<int>(sizeof(mb) - 1));
        if (g_state->edit_eval_input) GetWindowTextA(g_state->edit_eval_input, ein, static_cast<int>(sizeof(ein) - 1));
        if (g_state->edit_eval_expect) GetWindowTextA(g_state->edit_eval_expect, eexp, static_cast<int>(sizeof(eexp) - 1));
        std::string payload, err;
        if (!nflow_studio_cli::build_eval_compare_json(ma, mb, ein, eexp, &payload, &err)) {
          g_state->status_msg = err.empty() ? "Invalid A/B compare inputs." : err;
          InvalidateRect(hwnd, nullptr, FALSE);
          return 0;
        }
        nflow_http_response_t res;
        std::memset(&res, 0, sizeof(res));
        nflow_status_t st = nflow_http_request(g_state->host.c_str(), g_state->port, "POST", "/api/evals/compare",
                                               g_state->api_key.empty() ? nullptr : g_state->api_key.c_str(), nullptr,
                                               "application/json", payload.c_str(), payload.size(), 8000, &res);
        int code_http = res.status_code;
        std::string rbody = (st == NFLOW_OK && res.body) ? std::string(res.body, res.body_len) : "";
        nflow_http_response_free(&res);
        if (!rbody.empty()) {
          g_state->set_detail_text("[A/B Model Compare - POST /api/evals/compare]\r\n" + State::pretty_json(rbody));
        }
        if (st == NFLOW_OK && code_http == 200) {
          char winner[32] = {0};
          nflow_json_get_string(rbody.c_str(), "winner", winner, sizeof(winner));
          g_state->status_msg = winner[0] ? (std::string("A/B Compare complete: winner=") + winner)
                                          : "A/B Compare complete.";
        } else if (st == NFLOW_OK && code_http == 401) {
          g_state->status_msg = "Unauthorized (401): provide valid --api-key for /api/evals/compare.";
        } else {
          g_state->status_msg = "A/B compare failed (HTTP " + std::to_string(code_http) + ").";
        }
        InvalidateRect(hwnd, nullptr, FALSE);
      } else if (id == ID_BTN_BATCH_EVAL) {
        wchar_t wpath[MAX_PATH] = {0};
        OPENFILENAMEW ofn;
        std::memset(&ofn, 0, sizeof(ofn));
        ofn.lStructSize = sizeof(ofn);
        ofn.hwndOwner = hwnd;
        ofn.lpstrFilter = L"JSON Suites (*.json)\0*.json\0All Files\0*.*\0";
        ofn.lpstrFile = wpath;
        ofn.nMaxFile = MAX_PATH;
        ofn.lpstrTitle = L"Select Eval Batch Suite JSON";
        ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
        if (GetOpenFileNameW(&ofn)) {
          char narrow[MAX_PATH * 3] = {0};
          int np = WideCharToMultiByte(CP_ACP, 0, wpath, -1, narrow, static_cast<int>(sizeof(narrow)), nullptr, nullptr);
          std::string payload, err;
          if (np <= 0 || !nflow_studio_cli::read_eval_batch_suite_file(narrow, &payload, &err)) {
            g_state->status_msg = err.empty() ? "Invalid eval suite file." : err;
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
          }
          nflow_http_response_t res;
          std::memset(&res, 0, sizeof(res));
          nflow_status_t st = nflow_http_request(g_state->host.c_str(), g_state->port, "POST", "/api/evals/batch",
                                                 g_state->api_key.empty() ? nullptr : g_state->api_key.c_str(), nullptr,
                                                 "application/json", payload.c_str(), payload.size(), 15000, &res);
          int code_http = res.status_code;
          std::string rbody = (st == NFLOW_OK && res.body) ? std::string(res.body, res.body_len) : "";
          nflow_http_response_free(&res);
          if (!rbody.empty()) {
            g_state->set_detail_text("[Batch Eval Result - POST /api/evals/batch]\r\n" + State::pretty_json(rbody));
          }
          if (st == NFLOW_OK && code_http == 200) {
            int64_t passed = 0, total = 0;
            nflow_json_get_i64(rbody.c_str(), "passed", &passed);
            nflow_json_get_i64(rbody.c_str(), "total", &total);
            g_state->status_msg = "Batch eval complete: " + std::to_string(static_cast<long long>(passed)) + "/" +
                                  std::to_string(static_cast<long long>(total)) + " passed.";
          } else if (st == NFLOW_OK && code_http == 401) {
            g_state->status_msg = "Unauthorized (401): provide valid --api-key for /api/evals/batch.";
          } else {
            g_state->status_msg = "Batch eval failed (HTTP " + std::to_string(code_http) + ").";
          }
          InvalidateRect(hwnd, nullptr, FALSE);
        }
      } else if (id == ID_BTN_COPY_MCP) {
        ui::copy_to_clipboard(hwnd, g_state->mcp_snippet().c_str());
        g_state->cfg_mcp_copied = true;
        SetTimer(hwnd, ID_TIMER_COPY_MCP, 1500, nullptr);
        if (g_state->btn_copy_mcp) InvalidateRect(g_state->btn_copy_mcp, nullptr, FALSE);
        g_state->status_msg = "Copied VS Code / GitHub Copilot .mcp.json snippet.";
        InvalidateRect(hwnd, nullptr, FALSE);
      } else if (id == ID_BTN_OPEN_WEB) {
        (void)ui::open_url(hwnd, g_state->url.c_str());
      } else if (id == ID_BTN_CLEAR_CACHE) {
        const auto confirm = nflow_studio_cli::confirm_clear_cache_copy();
        const std::string full_title = "nflow Studio - " + confirm.title;
        if (!ui::confirm_dialog(hwnd, full_title.c_str(), confirm.message.c_str(), true)) {
          return 0;
        }
        nflow_http_response_t res;
        std::memset(&res, 0, sizeof(res));
        nflow_status_t st = nflow_http_request(g_state->host.c_str(), g_state->port, "POST", "/api/cache/clear",
                                               g_state->api_key.empty() ? nullptr : g_state->api_key.c_str(), nullptr,
                                               "application/json", "{}", 2, 3000, &res);
        int code_http = res.status_code;
        nflow_http_response_free(&res);
        if (st == NFLOW_OK && code_http == 200) {
          g_state->status_msg = "Cleared exact cache.";
          g_state->refresh();
        } else if (st == NFLOW_OK && code_http == 401) {
          g_state->status_msg = "Unauthorized (401): provide valid --api-key for /api/cache/clear.";
          InvalidateRect(hwnd, nullptr, FALSE);
        } else {
          g_state->status_msg = "Failed to clear cache (HTTP " + std::to_string(code_http) + ").";
          InvalidateRect(hwnd, nullptr, FALSE);
        }
      } else if (id == ID_BTN_CHECK_UPDATE || id == ID_BTN_UPD_CHECK) {
        if (g_state->active_tab != 0) switch_tab(0);
        if (g_state->upd_busy) return 0;
        char tag[64] = "latest";
        if (g_state->edit_upd_tag) {
          GetWindowTextA(g_state->edit_upd_tag, tag, static_cast<int>(sizeof(tag) - 1));
        }
        std::string req_tag = tag[0] ? std::string(tag) : std::string("latest");
        g_state->upd_busy = true;
        SetTimer(hwnd, ID_TIMER_SPINNER, 80, nullptr);
        g_state->upd_status = "Checking GitHub releases (" + req_tag + ")...";
        g_state->status_msg = g_state->upd_status;
        if (g_state->lbl_upd_status) SetWindowTextA(g_state->lbl_upd_status, g_state->upd_status.c_str());
        if (g_state->btn_upd_check) EnableWindow(g_state->btn_upd_check, FALSE);
        HWND target = hwnd;
        std::thread([target, req_tag]() {
          nflow_update_info_t info;
          char err[640] = {0};
          bool ok = nflow_updater_check_tag(NFLOW_UPDATE_DEFAULT_REPO, req_tag.c_str(), &info, err, sizeof(err));
          if (!ok) {
            std::string *msg = new std::string(err[0] ? err : "Failed to check GitHub releases.");
            PostMessageW(target, WM_APP_UPD_CHECK_DONE, 0, reinterpret_cast<LPARAM>(msg));
            return;
          }
          if (g_state) g_state->pending_update = info;
          bool should_install = (info.asset_name[0] != '\0') &&
                                (info.update_available || req_tag != "latest");
          if (!should_install) {
            char buf[256];
            std::snprintf(buf, sizeof(buf), "Up to date: v%s (latest: v%s)", info.current, info.latest);
            std::string *msg = new std::string(buf);
            PostMessageW(target, WM_APP_UPD_CHECK_DONE, 1, reinterpret_cast<LPARAM>(msg));
            return;
          }
          char pbuf[256];
          std::snprintf(pbuf, sizeof(pbuf), "Downloading v%s & verifying SHA-256...", info.latest);
          PostMessageW(target, WM_APP_UPD_INSTALL_DONE, 0, reinterpret_cast<LPARAM>(new std::string(pbuf)));
          err[0] = '\0';
          bool iok = nflow_updater_install(&info, err, sizeof(err));
          std::string *final_msg = new std::string();
          if (iok) {
            *final_msg = err[0] ? std::string(err) : (std::string("Verified & launched: ") + info.asset_name);
          } else {
            *final_msg = err[0] ? (std::string("Update failed: ") + err) : std::string("Update failed.");
          }
          PostMessageW(target, WM_APP_UPD_CHECK_DONE, iok ? 1 : 0, reinterpret_cast<LPARAM>(final_msg));
        }).detach();
      } else if (id == ID_BTN_THEME) {
        apply_theme_toggle(hwnd);
      }
      return 0;
    }
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORLISTBOX: {
      HDC hdc = reinterpret_cast<HDC>(wp);
      HWND ctrl = reinterpret_cast<HWND>(lp);
      if (!g_state) return reinterpret_cast<LRESULT>(GetStockObject(WHITE_BRUSH));
      char cls[32] = {0};
      GetClassNameA(ctrl, cls, static_cast<int>(sizeof(cls)));
      SetTextColor(hdc, g_state->theme.text);
      if (std::strcmp(cls, "Edit") == 0 || std::strcmp(cls, "ListBox") == 0) {
        SetBkMode(hdc, OPAQUE);
        SetBkColor(hdc, g_state->theme.white);
      } else {
        SetBkMode(hdc, TRANSPARENT);
      }
      return reinterpret_cast<LRESULT>(g_state->theme.br_white);
    }
    case WM_LBUTTONDOWN: {
      if (g_state && g_state->active_tab == 2) {
        RECT cli;
        GetClientRect(hwnd, &cli);
        const int cw = (cli.right > 44) ? (cli.right - 44) : 100;
        const RECT seg_rc = compute_trace_segmented_rect(cw);
        POINT pt = {static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp))};
        size_t n_seg = 0U;
        (void)nflow_studio_cli::trace_filter_segmented_labels(&n_seg);
        const int hit = hit_test_trace_segmented(seg_rc, n_seg, pt);
        if (hit >= 0) {
          g_state->trace_filter_idx = hit;
          if (g_state->combo_trace_filter) {
            SendMessageW(g_state->combo_trace_filter, CB_SETCURSEL, hit, 0);
          }
          apply_trace_filter_change(hwnd);
          return 0;
        }
      } else if (g_state && g_state->active_tab == 4) {
        RECT cli;
        GetClientRect(hwnd, &cli);
        const int cfg_card_h = (cli.bottom - 40) - 178;
        if (cfg_card_h >= 290) {
          RECT acc_rc = win_mcp_accordion_rect(cli);
          POINT pt = {static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp))};
          if (PtInRect(&acc_rc, pt)) {
            g_state->cfg_mcp_expanded = !g_state->cfg_mcp_expanded;
            g_state->status_msg = g_state->cfg_mcp_expanded
                                      ? "Expanded .mcp.json client configuration."
                                      : "Collapsed .mcp.json client configuration.";
            InvalidateRect(hwnd, nullptr, TRUE);
            return 0;
          }
        }
      }
      break;
    }
    case WM_DESTROY:
      KillTimer(hwnd, ID_TIMER_STATS);
      KillTimer(hwnd, ID_TIMER_SPINNER);
      KillTimer(hwnd, ID_TIMER_COPY_MCP);
      PostQuitMessage(0);
      return 0;
  }
  return DefWindowProcW(hwnd, msg, wp, lp);
}

inline int run_studio(HINSTANCE hinst, const nflow_studio_cli::StudioCliOptions &opts) {
  WSADATA wsa;
  (void)WSAStartup(MAKEWORD(2, 2), &wsa);

  State s;
  s.url = opts.url;
  s.host = opts.host;
  s.port = opts.port;
  s.api_key = opts.api_key;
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
      L"nflow Studio v" NFLOW_VERSION_STR L" - " NFLOW_COMPANY_NAME,
      WS_OVERLAPPEDWINDOW,
      CW_USEDEFAULT, CW_USEDEFAULT, 980, 690,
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
  {
    auto splash_proc = [](HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) -> LRESULT {
      if (msg == WM_ERASEBKGND) return 1;
      if (msg == WM_PAINT) {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT cli;
        GetClientRect(hwnd, &cli);
        HBRUSH br_w = CreateSolidBrush(RGB(255, 255, 255));
        FillRect(hdc, &cli, br_w);
        DeleteObject(br_w);
        /* Outer subtle border */
        HPEN pen = CreatePen(PS_SOLID, 1, RGB(213, 220, 230));
        HGDIOBJ old_p = SelectObject(hdc, pen);
        HGDIOBJ old_b = SelectObject(hdc, GetStockObject(NULL_BRUSH));
        Rectangle(hdc, 0, 0, cli.right, cli.bottom);
        SelectObject(hdc, old_b);
        SelectObject(hdc, old_p);
        DeleteObject(pen);
        /* N2FlowJS navy top stripe */
        HBRUSH br_n = CreateSolidBrush(RGB(11, 60, 120));
        RECT stripe = {0, 0, cli.right, 4};
        FillRect(hdc, &stripe, br_n);
        SetBkMode(hdc, TRANSPARENT);
        HFONT f_t = CreateFontW(-20, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
        HFONT f_s = CreateFontW(-13, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
        HGDIOBJ old_f = SelectObject(hdc, f_t);
        SetTextColor(hdc, RGB(11, 60, 120));
        RECT rt = {24, 24, cli.right - 24, 54};
        DrawTextA(hdc, "nflow Studio", -1, &rt, DT_CENTER | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);
        SelectObject(hdc, f_s);
        SetTextColor(hdc, RGB(100, 116, 139));
        RECT rv = {24, 54, cli.right - 24, 74};
        DrawTextA(hdc, "v" NFLOW_VERSION_STR "  |  " NFLOW_COMPANY_NAME "  |  C11 AI Gateway", -1, &rv,
                  DT_CENTER | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);
        RECT rs = {24, 76, cli.right - 24, 98};
        DrawTextA(hdc, "Connecting to nflowd AI Gateway...", -1, &rs, DT_CENTER | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);
        /* Sleek track + navy bar */
        HBRUSH br_tr = CreateSolidBrush(RGB(226, 232, 240));
        RECT rtr = {56, 108, cli.right - 56, 114};
        FillRect(hdc, &rtr, br_tr);
        DeleteObject(br_tr);
        RECT rfill = {56, 108, 56 + ((cli.right - 112) / 2), 114};
        FillRect(hdc, &rfill, br_n);
        SelectObject(hdc, old_f);
        DeleteObject(f_t);
        DeleteObject(f_s);
        DeleteObject(br_n);
        EndPaint(hwnd, &ps);
        return 0;
      }
      return DefWindowProcA(hwnd, msg, wParam, lParam);
    };
    WNDCLASSEXA swc;
    std::memset(&swc, 0, sizeof(swc));
    swc.cbSize = sizeof(swc);
    swc.lpfnWndProc = splash_proc;
    swc.hInstance = hinst;
    swc.hIcon = LoadIconA(hinst, MAKEINTRESOURCEA(1));
    swc.hCursor = LoadCursorA(nullptr, IDC_WAIT);
    swc.hbrBackground = s.theme.br_white;
    swc.lpszClassName = "NFlowStudioSplashWnd";
    RegisterClassExA(&swc);
    const int SW = 400, SH = 144;
    int ssx = (GetSystemMetrics(SM_CXSCREEN) - SW) / 2;
    int ssy = (GetSystemMetrics(SM_CYSCREEN) - SH) / 2;
    HWND splash = CreateWindowExA(WS_EX_TOPMOST, "NFlowStudioSplashWnd", "nflow Studio",
                                  WS_POPUP | WS_VISIBLE, ssx, ssy, SW, SH, nullptr, nullptr, hinst, nullptr);
    if (splash) {
      ShowWindow(splash, SW_SHOWNORMAL);
      SetForegroundWindow(splash);
      UpdateWindow(splash);
    }
    if (splash) DestroyWindow(splash);
    ShowWindow(s.hwnd, SW_SHOWNORMAL);
    SetForegroundWindow(s.hwnd);
    UpdateWindow(s.hwnd);
    /* Non-blocking initial refresh so UI never shows "Not Responding" when nflowd is offline */
    if (!s.refresh_busy) {
      s.refresh_busy = true;
      std::string h = s.host;
      uint16_t p = s.port;
      std::string k = s.api_key;
      HWND target = s.hwnd;
      std::thread([h, p, k, target]() {
        struct RefreshSnap {
          bool online;
          std::string raw_health, raw_stats, raw_providers, raw_traces, raw_prompts, raw_config;
        };
        auto get_fast = [&](const char *path) -> std::string {
          nflow_http_response_t res;
          std::memset(&res, 0, sizeof(res));
          nflow_status_t st = nflow_http_request(h.c_str(), p, "GET", path, k.empty() ? nullptr : k.c_str(), nullptr,
                                                 "application/json", nullptr, 0, 1500, &res);
          std::string out = (st == NFLOW_OK && res.body) ? std::string(res.body, res.body_len) : "";
          nflow_http_response_free(&res);
          return out;
        };
        RefreshSnap *snap = new RefreshSnap();
        snap->raw_health = get_fast("/api/health/full");
        snap->raw_stats = get_fast("/api/stats");
        snap->online = !snap->raw_stats.empty();
        if (snap->online) {
          snap->raw_providers = get_fast("/api/providers");
          snap->raw_traces = get_fast("/api/traces?limit=40");
          snap->raw_prompts = get_fast("/api/prompts");
          snap->raw_config = get_fast("/api/config");
        }
        if (!PostMessageW(target, WM_APP_REFRESH_DONE, 0, reinterpret_cast<LPARAM>(snap))) {
          delete snap;
        }
      }).detach();
    }
  }
  MSG msg;
  while (GetMessageW(&msg, nullptr, 0, 0)) {
    if (msg.message == WM_KEYDOWN) {
      const bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
      const bool is_f5 = (msg.wParam == VK_F5);
      if (ctrl) {
        HWND focus = GetFocus();
        if (focus) {
          char cls[32] = {0};
          GetClassNameA(focus, cls, static_cast<int>(sizeof(cls)));
          if (std::strcmp(cls, "Edit") == 0) {
            if (msg.wParam == 'V') { SendMessageW(focus, WM_PASTE, 0, 0); continue; }
            if (msg.wParam == 'C') { SendMessageW(focus, WM_COPY, 0, 0); continue; }
            if (msg.wParam == 'X') { SendMessageW(focus, WM_CUT, 0, 0); continue; }
            if (msg.wParam == 'A') { SendMessageW(focus, EM_SETSEL, 0, -1); continue; }
          }
        }
      }
      if (ctrl || is_f5) {
        const unsigned int key_code =
            (msg.wParam >= '0' && msg.wParam <= 'Z') ? static_cast<unsigned int>(msg.wParam) : 0U;
        const auto act = nflow_studio_cli::resolve_studio_shortcut(ctrl, key_code, is_f5);
        if (act != nflow_studio_cli::StudioShortcutAction::NONE) {
          const int tab = nflow_studio_cli::shortcut_target_tab(act);
          if (tab >= 0) {
            switch_tab(tab);
            if (act == nflow_studio_cli::StudioShortcutAction::FOCUS_TRACE_SEARCH && s.edit_trace_query) {
              SetFocus(s.edit_trace_query);
              SendMessageW(s.edit_trace_query, EM_SETSEL, 0, -1);
            }
          } else if (act == nflow_studio_cli::StudioShortcutAction::REFRESH) {
            s.refresh();
          } else if (act == nflow_studio_cli::StudioShortcutAction::TOGGLE_THEME) {
            apply_theme_toggle(s.hwnd);
          }
          continue;
        }
      }
    }
    TranslateMessage(&msg);
    DispatchMessageW(&msg);
  }
  s.theme.destroy();
  WSACleanup();
  return 0;
}

}  // namespace win_studio

int WINAPI WinMain(HINSTANCE hinst, HINSTANCE, LPSTR, int) {
  nflow_studio_cli::StudioCliOptions opts;
  if (!nflow_studio_cli::parse_studio_args(__argc, __argv, &opts)) {
    return 1;
  }
  if (opts.show_help) {
    nflow_studio_cli::print_studio_usage((__argc > 0 && __argv && __argv[0]) ? __argv[0] : "nflow-studio");
    return 0;
  }
  if (opts.show_version) {
    nflow_studio_cli::print_studio_version();
    return 0;
  }
  if (opts.dump_status) {
    nflow_studio_cli::dump_studio_status_json(opts);
    return 0;
  }
  return win_studio::run_studio(hinst, opts);
}

#endif
#endif
