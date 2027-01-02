#ifndef NFLOW_LINUX_STUDIO_STATE_HPP
#define NFLOW_LINUX_STUDIO_STATE_HPP

#ifndef _WIN32

#include <gtk/gtk.h>
#include <sys/stat.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "nflow.h"
extern "C" {
#include "http.h"
#include "json.h"
}
#include "components/ui.hpp"
#include "../studio_cli.hpp"

namespace linux_studio {

struct State {
  std::string url = "http://127.0.0.1:8787";
  std::string host = "127.0.0.1";
  uint16_t port = 8787;
  std::string api_key;
  bool dark_mode = false;

  GtkWidget *window = nullptr;
  GtkWidget *root_box = nullptr;
  GtkWidget *notebook = nullptr;
  GtkWidget *theme_btn = nullptr;
  GtkWidget *status_toast_slot = nullptr;
  GtkWidget *gw_avatar_slot = nullptr;
  GtkWidget *conn_badge_slot = nullptr;
  GtkWidget *nbase_dot_slot = nullptr;
  GtkWidget *gw_btn = nullptr;
  GPid gw_pid = 0;
  bool gw_online = false;

  /* Overview widgets */
  GtkWidget *kpi_reqs = nullptr;
  GtkWidget *kpi_hit = nullptr;
  GtkWidget *kpi_lat = nullptr;
  GtkWidget *kpi_spend = nullptr;
  GtkWidget *ov_cache_bar = nullptr;
  GtkWidget *ov_cache_val_lbl = nullptr;
  GtkWidget *ov_budget_bar = nullptr;
  GtkWidget *ov_budget_val_lbl = nullptr;
  GtkWidget *ov_kv_val[4] = {nullptr, nullptr, nullptr, nullptr};
  GtkWidget *ov_alert_slot = nullptr;
  GtkWidget *ov_skeleton_slot = nullptr;
  GtkWidget *ov_upd_stepper_slot = nullptr;
  GtkWidget *ov_upd_spinner_slot = nullptr;
  GtkWidget *ov_timeline_slot = nullptr;
  GtkWidget *ov_detail = nullptr;
  GtkWidget *breadcrumb_slot = nullptr;
  size_t provider_count = 0U;
  bool overview_loaded = false;
  bool upd_busy = false;
  std::string upd_status = "Not checked yet.";

  /* Providers widgets */
  GtkWidget *prov_cards = nullptr;
  GtkWidget *prov_view = nullptr;
  GtkWidget *prov_name = nullptr;
  GtkWidget *prov_prefix = nullptr;
  GtkWidget *prov_url = nullptr;
  GtkWidget *prov_key = nullptr;
  GtkWidget *reset_name = nullptr;

  /* Traces widgets */
  GtkWidget *trace_query = nullptr;
  GtkWidget *trace_filter = nullptr;
  std::vector<GtkWidget *> trace_chips;
  GtkWidget *trace_match_lbl = nullptr;
  GtkWidget *trace_pg_slot = nullptr;
  GtkWidget *trace_view = nullptr;
  std::string raw_traces;
  size_t trace_page = 0U;
  static constexpr size_t kTracePageSize = 10U;

  /* Prompts & Evals widgets */
  GtkWidget *prompt_name = nullptr;
  GtkWidget *prompt_sys = nullptr;
  GtkWidget *prompt_view = nullptr;
  GtkWidget *eval_model = nullptr;
  GtkWidget *eval_model_b = nullptr;
  GtkWidget *eval_input = nullptr;
  GtkWidget *eval_expect = nullptr;
  GtkWidget *eval_out = nullptr;

  /* Config widgets */
  GtkWidget *cfg_url = nullptr;
  GtkWidget *cfg_exact = nullptr;
  GtkWidget *cfg_semantic = nullptr;
  GtkWidget *cfg_thresh = nullptr;
  GtkWidget *cfg_rate_limit = nullptr;
  GtkWidget *cfg_timeout_ms = nullptr;
  GtkWidget *cfg_budget_usd = nullptr;
  GtkWidget *cfg_mcp_tv = nullptr;
  GtkWidget *cfg_mcp_copy_btn = nullptr;
  GtkWidget *cfg_cache_tag_slot = nullptr;
  bool cfg_synced = false;

  std::string http_call(const char *method, const char *path, const std::string &body = "", int *out_code = nullptr) {
    nflow_http_response_t res;
    std::memset(&res, 0, sizeof(res));
    nflow_status_t st = nflow_http_request(
        host.c_str(),
        port,
        method,
        path,
        api_key.empty() ? nullptr : api_key.c_str(),
        nullptr,
        "application/json",
        body.empty() ? nullptr : body.c_str(),
        body.size(),
        5000,
        &res);
    if (out_code) *out_code = (st == NFLOW_OK) ? res.status_code : 0;
    std::string out = (st == NFLOW_OK && res.body) ? std::string(res.body, res.body_len) : "";
    nflow_http_response_free(&res);
    return out;
  }

  void set_conn_badge(const char *label, const char *tone = "neutral") {
    if (conn_badge_slot) ui::set_badge(conn_badge_slot, label, tone);
    if (gw_avatar_slot) {
      const bool is_online = (tone && std::strcmp(tone, "ok") == 0);
      const auto av = nflow_studio_cli::format_gateway_avatar(is_online);
      ui::set_avatar(gw_avatar_slot, av.label, av.tone, 30, av.tooltip);
    }
  }

  void set_health_indicators(const nflow_studio_cli::HealthStatusIndicators &hs) {
    set_conn_badge(hs.gateway_label.c_str(), hs.gateway_tone);
    if (nbase_dot_slot) ui::set_status_dot(nbase_dot_slot, hs.nbase_label.c_str(), hs.nbase_tone);
  }

  void set_status(const std::string &msg, const char *tone = nullptr) {
    if (status_toast_slot) {
      const char *resolved = (tone && tone[0] != '\0') ? tone : nflow_studio_cli::infer_status_tone(msg);
      ui::set_toast(status_toast_slot, msg.c_str(), resolved);
    }
  }

  bool apply_url(const std::string &new_url) {
    char h[128] = "127.0.0.1";
    uint16_t p = 8787;
    if (nflow_parse_http_url(new_url.c_str(), h, sizeof(h), &p, nullptr, 0) && h[0] != '\0') {
      url = new_url;
      host = h;
      port = p;
      return true;
    }
    return false;
  }
};

inline std::string theme_conf_path() {
  const char *home = std::getenv("HOME");
  return home ? (std::string(home) + "/.config/nflow/studio.conf") : "";
}

inline bool load_dark_mode_pref() {
  std::string p = theme_conf_path();
  if (p.empty()) return false;
  FILE *fp = std::fopen(p.c_str(), "r");
  if (!fp) return false;
  char line[64] = {0};
  bool dark = false;
  while (std::fgets(line, sizeof(line), fp)) {
    if (std::strncmp(line, "dark_mode=1", 11) == 0) dark = true;
    else if (std::strncmp(line, "dark_mode=0", 11) == 0) dark = false;
  }
  std::fclose(fp);
  return dark;
}

inline void save_dark_mode_pref(bool dark) {
  const char *home = std::getenv("HOME");
  if (!home) return;
  mkdir((std::string(home) + "/.config").c_str(), 0755);
  mkdir((std::string(home) + "/.config/nflow").c_str(), 0755);
  FILE *fp = std::fopen(theme_conf_path().c_str(), "w");
  if (!fp) return;
  std::fprintf(fp, "dark_mode=%d\n", dark ? 1 : 0);
  std::fclose(fp);
}

inline std::string pretty_json(const std::string &src) {
  std::string out;
  out.reserve(src.size() + src.size() / 3);
  int indent = 0;
  bool in_str = false;
  bool esc = false;
  auto push_nl = [&]() {
    out.push_back('\n');
    for (int k = 0; k < indent; k++) out.append("  ");
  };
  for (size_t i = 0; i < src.size(); i++) {
    char c = src[i];
    if (esc) { out.push_back(c); esc = false; continue; }
    if (in_str) {
      out.push_back(c);
      if (c == '\\') esc = true;
      else if (c == '"') in_str = false;
      continue;
    }
    if (c == '"') { in_str = true; out.push_back(c); }
    else if (c == '{' || c == '[') {
      out.push_back(c);
      if (i + 1 < src.size() && src[i + 1] != '}' && src[i + 1] != ']') {
        indent++;
        push_nl();
      }
    } else if (c == '}' || c == ']') {
      if (i > 0 && src[i - 1] != '{' && src[i - 1] != '[') {
        if (indent > 0) indent--;
        push_nl();
      }
      out.push_back(c);
    } else if (c == ',') {
      out.push_back(c);
      push_nl();
    } else if (c == ':') {
      out.append(": ");
    } else if (c != ' ' && c != '\t' && c != '\r' && c != '\n') {
      out.push_back(c);
    }
  }
  return out;
}

inline void set_text_view(GtkWidget *tv, const std::string &text) {
  if (!tv) return;
  GtkTextBuffer *buf = gtk_text_view_get_buffer(GTK_TEXT_VIEW(tv));
  gtk_text_buffer_set_text(buf, text.c_str(), -1);
}

inline GtkWidget *make_readonly_text_view(int min_h = 180) {
  return ui::make_textarea(nullptr, true, min_h, true);
}

}  // namespace linux_studio

#endif
#endif
