#ifndef NFLOW_LINUX_STUDIO_MAIN_HPP
#define NFLOW_LINUX_STUDIO_MAIN_HPP

#ifndef _WIN32

#include <gtk/gtk.h>
#include <gdk/gdkkeysyms.h>
#include <csignal>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>

#include "components/ui.hpp"
#include "state.hpp"
#include "studio_cli.hpp"

namespace linux_studio {

inline void set_overview_loaded_ui(State &s) {
  s.overview_loaded = true;
  if (s.ov_skeleton_slot) {
    gtk_widget_set_no_show_all(s.ov_skeleton_slot, TRUE);
    gtk_widget_hide(s.ov_skeleton_slot);
  }
}

inline void update_studio_breadcrumbs(State &s, int tab_idx) {
  if (!s.breadcrumb_slot) return;
  ui::clear_container(s.breadcrumb_slot);
  const auto bc = nflow_studio_cli::format_studio_breadcrumbs(tab_idx);
  gtk_box_pack_start(
      GTK_BOX(s.breadcrumb_slot),
      ui::make_breadcrumbs(bc.root, bc.section),
      FALSE, FALSE, 0);
  gtk_widget_show_all(s.breadcrumb_slot);
}

inline void update_overview_timeline(State &s) {
  if (!s.ov_timeline_slot) return;
  const bool exact_on = s.cfg_exact ? ui::get_switch_active(s.cfg_exact) : true;
  const bool semantic_on = s.cfg_semantic ? ui::get_switch_active(s.cfg_semantic) : true;
  const auto items = nflow_studio_cli::build_gateway_timeline(
      s.gw_online, exact_on, semantic_on, s.provider_count, s.upd_status);
  ui::TimelineEntry entries[3];
  for (size_t i = 0U; i < 3U; ++i) {
    entries[i].title = items[i].title.c_str();
    entries[i].meta = items[i].meta.c_str();
    entries[i].desc = items[i].desc.c_str();
    entries[i].tone = items[i].tone.c_str();
  }
  ui::set_timeline(s.ov_timeline_slot, entries, 3U);
}

inline void update_overview_stepper(State &s) {
  if (s.ov_upd_stepper_slot) {
    const auto st = nflow_studio_cli::format_update_stepper(s.upd_status, s.upd_busy);
    ui::set_stepper(s.ov_upd_stepper_slot, st.labels, st.states, 3U);
  }
  if (s.ov_upd_spinner_slot) {
    const auto sp = nflow_studio_cli::format_activity_spinner(true, s.upd_busy, s.upd_status);
    ui::set_spinner(s.ov_upd_spinner_slot, sp.label.c_str(), sp.active, 14);
  }
  update_overview_timeline(s);
}

inline void refresh_overview(State &s) {
  int code = 0;
  std::string stats = s.http_call("GET", "/api/stats", "", &code);
  std::string hf = s.http_call("GET", "/api/health/full");
  if (code != 200 || stats.empty()) {
    set_overview_loaded_ui(s);
    s.gw_online = false;
    s.set_health_indicators(nflow_studio_cli::summarize_health_indicators(true, false, ""));
    if (s.gw_btn) gtk_button_set_label(GTK_BUTTON(s.gw_btn), "Start Gateway");
    if (s.ov_alert_slot) {
      const auto al = nflow_studio_cli::summarize_gateway_alert(nflow_studio_cli::GatewayOverviewSummary{});
      ui::set_alert(s.ov_alert_slot, al.title.c_str(), al.description.c_str(), al.tone.c_str());
    }
    set_text_view(s.ov_detail, "Cannot reach nflowd at " + s.url + "\nClick 'Start Gateway' or run: nflowd --port 8787");
    update_overview_timeline(s);
    s.set_status("Disconnected from " + s.url, "err");
    return;
  }
  set_overview_loaded_ui(s);
  s.gw_online = true;
  s.set_health_indicators(nflow_studio_cli::summarize_health_indicators(true, true, hf));
  if (s.gw_btn) gtk_button_set_label(GTK_BUTTON(s.gw_btn), s.gw_pid > 0 ? "Stop Gateway" : "Gateway Active");
  const auto ov = nflow_studio_cli::summarize_gateway_overview(stats, 0U);
  gtk_label_set_text(GTK_LABEL(s.kpi_reqs), ov.reqs_text.c_str());
  gtk_label_set_text(GTK_LABEL(s.kpi_hit), ov.hit_kpi_text.c_str());
  gtk_label_set_text(GTK_LABEL(s.kpi_lat), ov.lat_text.c_str());
  gtk_label_set_text(GTK_LABEL(s.kpi_spend), ov.spend_text.c_str());
  ui::set_progress_bar(s.ov_cache_bar, s.ov_cache_val_lbl, ov.cache_hit_pct);
  ui::set_progress_bar(s.ov_budget_bar, s.ov_budget_val_lbl, ov.budget_pct);
  if (s.ov_kv_val[0]) gtk_label_set_text(GTK_LABEL(s.ov_kv_val[0]), ov.kv_cache_split.c_str());
  if (s.ov_kv_val[1]) gtk_label_set_text(GTK_LABEL(s.ov_kv_val[1]), ov.kv_rate_limited.c_str());
  if (s.ov_kv_val[2]) gtk_label_set_text(GTK_LABEL(s.ov_kv_val[2]), ov.kv_tokens_saved.c_str());
  if (s.ov_kv_val[3]) gtk_label_set_text(GTK_LABEL(s.ov_kv_val[3]), ov.kv_latency.c_str());
  if (s.ov_alert_slot) {
    const auto al = nflow_studio_cli::summarize_gateway_alert(ov);
    ui::set_alert(s.ov_alert_slot, al.title.c_str(), al.description.c_str(), al.tone.c_str());
  }

  set_text_view(s.ov_detail, "Readiness (/api/health/full):\n" + pretty_json(hf) + "\n\nStats (/api/stats):\n" + pretty_json(stats));
  update_overview_timeline(s);
  s.set_status("Connected to " + s.url + "  (rate_limited=" + std::to_string(ov.rate_limited) + ")");
}

inline void clear_box_children(GtkWidget *box) {
  if (!box) return;
  GList *children = gtk_container_get_children(GTK_CONTAINER(box));
  for (GList *it = children; it != nullptr; it = it->next) {
    gtk_widget_destroy(GTK_WIDGET(it->data));
  }
  g_list_free(children);
}

inline void refresh_providers(State &s);

struct ProvBtnCtx {
  State *s;
  std::string name;
};

inline void on_card_reset_cb(GtkButton *, gpointer data) {
  auto *ctx = static_cast<ProvBtnCtx *>(data);
  if (!ctx || !ctx->s) return;
  int code = 0;
  std::string path = nflow_studio_cli::build_provider_action_path(ctx->name.c_str(), "/reset-circuit");
  (void)ctx->s->http_call("POST", path.c_str(), "{}", &code);
  if (code == 401) {
    ctx->s->set_status("Unauthorized (check --api-key) resetting circuit breaker.");
    return;
  }
  if (code != 200) {
    ctx->s->set_status("Reset circuit failed (HTTP " + std::to_string(code) + ").");
    return;
  }
  refresh_providers(*ctx->s);
  ctx->s->set_status("Reset circuit breaker: " + ctx->name);
}

inline void on_card_delete_cb(GtkButton *, gpointer data) {
  auto *ctx = static_cast<ProvBtnCtx *>(data);
  if (!ctx || !ctx->s) return;
  const auto confirm = nflow_studio_cli::confirm_delete_provider_copy(ctx->name);
  if (ui::confirm_dialog(
          ctx->s->window, confirm.title.c_str(), confirm.message.c_str(), confirm.confirm_label, true)) {
    int code = 0;
    std::string path = nflow_studio_cli::build_provider_action_path(ctx->name.c_str(), nullptr);
    (void)ctx->s->http_call("DELETE", path.c_str(), "", &code);
    if (code == 401) {
      ctx->s->set_status("Unauthorized (check --api-key) deleting provider.");
      return;
    }
    if (code < 200 || code >= 300) {
      ctx->s->set_status("Delete provider failed (HTTP " + std::to_string(code) + ").");
      return;
    }
    refresh_providers(*ctx->s);
    ctx->s->set_status("Deleted provider: " + ctx->name);
  }
}

inline void free_prov_btn_ctx(gpointer data, GClosure *) {
  delete static_cast<ProvBtnCtx *>(data);
}

inline void refresh_providers(State &s) {
  std::string body = s.http_call("GET", "/api/providers");
  set_text_view(s.prov_view, body.empty() ? "No response from /api/providers" : pretty_json(body));
  if (!s.prov_cards) return;
  clear_box_children(s.prov_cards);
  if (body.empty()) {
    const auto ec = nflow_studio_cli::tab_empty_state_copy(1, false);
    gtk_box_pack_start(GTK_BOX(s.prov_cards), ui::make_empty_state(ec.title, ec.description), FALSE, FALSE, 6);
    gtk_widget_show_all(s.prov_cards);
    return;
  }

  size_t pos = body.find('[');
  if (pos == std::string::npos) {
    const auto ec = nflow_studio_cli::tab_empty_state_copy(1, true);
    gtk_box_pack_start(GTK_BOX(s.prov_cards), ui::make_empty_state(ec.title, ec.description), FALSE, FALSE, 6);
    gtk_widget_show_all(s.prov_cards);
    return;
  }
  pos++;
  int count = 0;
  while (pos < body.size()) {
    size_t obj_start = body.find('{', pos);
    if (obj_start == std::string::npos) break;
    size_t obj_end = body.find('}', obj_start);
    if (obj_end == std::string::npos) break;
    std::string obj = body.substr(obj_start, obj_end - obj_start + 1);
    pos = obj_end + 1;

    char name[64] = {0}, prefix[64] = {0}, host[128] = {0}, bpath[128] = {0};
    int64_t port = 0, reqs = 0, errs = 0;
    bool is_default = false, is_open = false;
    nflow_json_get_string(obj.c_str(), "name", name, sizeof(name));
    nflow_json_get_string(obj.c_str(), "model_prefix", prefix, sizeof(prefix));
    nflow_json_get_string(obj.c_str(), "host", host, sizeof(host));
    nflow_json_get_string(obj.c_str(), "base_path", bpath, sizeof(bpath));
    nflow_json_get_i64(obj.c_str(), "port", &port);
    nflow_json_get_i64(obj.c_str(), "req_count", &reqs);
    nflow_json_get_i64(obj.c_str(), "err_count", &errs);
    nflow_json_get_bool(obj.c_str(), "is_default", &is_default);
    nflow_json_get_bool(obj.c_str(), "circuit_open", &is_open);
    if (name[0] == '\0') continue;
    count++;

    const auto pitem = nflow_studio_cli::format_provider_list_item(
        name, prefix, host, port, bpath, reqs, errs, is_default, is_open);
    GtkWidget *card = ui::make_list_item(
        pitem.title.c_str(), pitem.subtitle.c_str(), pitem.badge.c_str(), pitem.tone, is_open);

    GtkWidget *rst = ui::make_button("Reset", false);
    gtk_widget_set_valign(rst, GTK_ALIGN_CENTER);
    auto *rctx = new ProvBtnCtx{&s, name};
    g_signal_connect_data(rst, "clicked", G_CALLBACK(on_card_reset_cb), rctx, free_prov_btn_ctx, GConnectFlags(0));
    gtk_box_pack_end(GTK_BOX(card), rst, FALSE, FALSE, 0);

    GtkWidget *del = ui::make_danger_button("Delete");
    gtk_widget_set_valign(del, GTK_ALIGN_CENTER);
    auto *dctx = new ProvBtnCtx{&s, name};
    g_signal_connect_data(del, "clicked", G_CALLBACK(on_card_delete_cb), dctx, free_prov_btn_ctx, GConnectFlags(0));
    gtk_box_pack_end(GTK_BOX(card), del, FALSE, FALSE, 0);

    gtk_box_pack_start(GTK_BOX(s.prov_cards), card, FALSE, FALSE, 0);
  }
  if (count == 0) {
    const auto ec = nflow_studio_cli::tab_empty_state_copy(1, true);
    gtk_box_pack_start(GTK_BOX(s.prov_cards), ui::make_empty_state(ec.title, ec.description), FALSE, FALSE, 6);
  }
  s.provider_count = static_cast<size_t>(count > 0 ? count : 0);
  update_overview_timeline(s);
  gtk_widget_show_all(s.prov_cards);
}

inline void on_traces_prev(GtkButton *, gpointer data);
inline void on_traces_next(GtkButton *, gpointer data);

inline void sync_trace_filter_chips(State &s, int active_idx, const char *text_filter) {
  const auto counts = s.raw_traces.empty()
                          ? nflow_studio_cli::TraceFilterCounts{}
                          : nflow_studio_cli::count_trace_filter_matches(s.raw_traces, text_filter);
  const size_t cnts[4] = {counts.all, counts.cached, counts.errors, counts.ok_2xx};
  const size_t clamped = (active_idx >= 0 && active_idx < 4) ? static_cast<size_t>(active_idx) : 0U;
  for (size_t i = 0U; i < s.trace_chips.size() && i < 4U; i++) {
    ui::set_chip_text(
        s.trace_chips[i], nflow_studio_cli::trace_filter_chip_short_label(static_cast<int>(i)), cnts[i]);
  }
  if (!s.trace_chips.empty()) {
    ui::set_active_chip(s.trace_chips.data(), s.trace_chips.size(), clamped);
  }
}

inline void apply_trace_filter_view(State &s, bool update_status = false) {
  if (s.raw_traces.empty()) {
    set_text_view(s.trace_view, "No traces yet.");
    if (s.trace_match_lbl) gtk_label_set_text(GTK_LABEL(s.trace_match_lbl), "0 / 0 traces");
    sync_trace_filter_chips(s, s.trace_filter ? gtk_combo_box_get_active(GTK_COMBO_BOX(s.trace_filter)) : 0, nullptr);
    if (s.trace_pg_slot) {
      ui::set_pagination(
          s.trace_pg_slot,
          "Page 0 of 0  (0 traces)",
          false,
          false,
          G_CALLBACK(on_traces_prev),
          G_CALLBACK(on_traces_next),
          &s);
    }
    return;
  }
  int fidx = s.trace_filter ? gtk_combo_box_get_active(GTK_COMBO_BOX(s.trace_filter)) : 0;
  auto mode = nflow_studio_cli::parse_trace_filter_index(fidx);
  const char *q = s.trace_query ? gtk_entry_get_text(GTK_ENTRY(s.trace_query)) : "";
  sync_trace_filter_chips(s, fidx, q);
  auto res = nflow_studio_cli::filter_traces_json(s.raw_traces, mode, q);
  auto pg = nflow_studio_cli::paginate_traces_json(res.filtered_json, s.trace_page, State::kTracePageSize);
  s.trace_page = pg.page;
  if (res.matched == 0U && (mode != nflow_studio_cli::TraceFilterMode::ALL || (q && q[0] != '\0'))) {
    set_text_view(s.trace_view, "No traces match the current filter.");
  } else {
    set_text_view(s.trace_view, pretty_json(pg.page_json));
  }
  if (s.trace_match_lbl) {
    std::string lbl = std::to_string(static_cast<unsigned long long>(res.matched)) + " / " +
                      std::to_string(static_cast<unsigned long long>(res.total)) + " traces";
    gtk_label_set_text(GTK_LABEL(s.trace_match_lbl), lbl.c_str());
  }
  if (s.trace_pg_slot) {
    ui::set_pagination(
        s.trace_pg_slot,
        pg.info.c_str(),
        pg.can_prev,
        pg.can_next,
        G_CALLBACK(on_traces_prev),
        G_CALLBACK(on_traces_next),
        &s);
  }
  if (update_status) {
    s.set_status("Filtered gateway traces: " +
                 std::to_string(static_cast<unsigned long long>(res.matched)) + " / " +
                 std::to_string(static_cast<unsigned long long>(res.total)) + " matched  |  " +
                 pg.info);
  }
}

inline void refresh_traces(State &s) {
  s.raw_traces = s.http_call("GET", "/api/traces");
  apply_trace_filter_view(s, false);
}

inline void refresh_prompts(State &s) {
  std::string body = s.http_call("GET", "/api/prompts");
  set_text_view(s.prompt_view, body.empty() ? "No prompts yet." : pretty_json(body));
}

inline void refresh_config(State &s) {
  if (s.cfg_synced) return;
  int code = 0;
  std::string body = s.http_call("GET", "/api/config", "", &code);
  if (code != 200 || body.empty()) return;

  bool ex = true, sm = false;
  double th = 0.92, budget = 0.0;
  int64_t rps = 0, timeout_ms = 30000;
  if (s.cfg_exact && nflow_json_get_bool(body.c_str(), "enable_exact_cache", &ex)) {
    ui::set_switch_active(s.cfg_exact, ex);
  }
  if (s.cfg_semantic && nflow_json_get_bool(body.c_str(), "enable_semantic_cache", &sm)) {
    ui::set_switch_active(s.cfg_semantic, sm);
  }
  if (s.cfg_cache_tag_slot) {
    const auto tag = nflow_studio_cli::format_cache_mode_tag(
        s.cfg_exact ? ui::get_switch_active(s.cfg_exact) : ex,
        s.cfg_semantic ? ui::get_switch_active(s.cfg_semantic) : sm);
    ui::set_tag(s.cfg_cache_tag_slot, tag.label, tag.tone);
  }
  if (s.cfg_thresh && nflow_json_get_double(body.c_str(), "semantic_threshold", &th)) {
    gtk_range_set_value(GTK_RANGE(s.cfg_thresh), th);
  }
  if (s.cfg_rate_limit && nflow_json_get_i64(body.c_str(), "rate_limit_rps", &rps)) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%lld", static_cast<long long>(rps));
    gtk_entry_set_text(GTK_ENTRY(s.cfg_rate_limit), buf);
  }
  if (s.cfg_timeout_ms && nflow_json_get_i64(body.c_str(), "upstream_timeout_ms", &timeout_ms)) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%lld", static_cast<long long>(timeout_ms));
    gtk_entry_set_text(GTK_ENTRY(s.cfg_timeout_ms), buf);
  }
  if (s.cfg_budget_usd && nflow_json_get_double(body.c_str(), "daily_budget_usd", &budget)) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%.2f", budget);
    gtk_entry_set_text(GTK_ENTRY(s.cfg_budget_usd), buf);
  }
  s.cfg_synced = true;
}

inline void refresh_all(State &s) {
  refresh_overview(s);
  refresh_providers(s);
  refresh_traces(s);
  refresh_prompts(s);
  refresh_config(s);
}

inline GtkWidget *make_kpi_card(const char *title, GtkWidget **out_val) {
  GtkWidget *card = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
  ui::add_class(card, "nb-card");
  GtkWidget *t = gtk_label_new(title);
  gtk_widget_set_halign(t, GTK_ALIGN_START);
  ui::add_class(t, "nb-muted");
  *out_val = gtk_label_new("--");
  gtk_widget_set_halign(*out_val, GTK_ALIGN_START);
  PangoAttrList *attrs = pango_attr_list_new();
  pango_attr_list_insert(attrs, pango_attr_weight_new(PANGO_WEIGHT_BOLD));
  pango_attr_list_insert(attrs, pango_attr_scale_new(1.35));
  gtk_label_set_attributes(GTK_LABEL(*out_val), attrs);
  pango_attr_list_unref(attrs);
  gtk_box_pack_start(GTK_BOX(card), t, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(card), *out_val, FALSE, FALSE, 0);
  return card;
}

inline void on_toggle_theme(GtkButton *, gpointer data) {
  State *s = static_cast<State *>(data);
  s->dark_mode = !s->dark_mode;
  ui::set_dark_mode(s->window, s->dark_mode);
  gtk_button_set_label(GTK_BUTTON(s->theme_btn), s->dark_mode ? "Light" : "Dark");
  save_dark_mode_pref(s->dark_mode);
}

inline void on_open_web(GtkButton *, gpointer data) {
  State *s = static_cast<State *>(data);
  ui::open_url(s->url);
}

inline void on_toggle_gateway(GtkButton *, gpointer data) {
  State *s = static_cast<State *>(data);
  if (s->gw_pid > 0) {
    ::kill(static_cast<pid_t>(s->gw_pid), SIGTERM);
    g_spawn_close_pid(s->gw_pid);
    s->gw_pid = 0;
    s->gw_online = false;
    s->set_status("Stopped nflowd gateway.");
    g_timeout_add(450, [](gpointer p) -> gboolean {
      refresh_all(*static_cast<State *>(p));
      return G_SOURCE_REMOVE;
    }, s);
    return;
  }
  if (s->gw_online) {
    s->set_status("nflowd is running externally on " + s->url + ".");
    return;
  }
  const char *home = std::getenv("HOME");
  std::string data_dir = home ? (std::string(home) + "/.local/share/nflow/data") : "./nflow-data";
  if (home) {
    mkdir((std::string(home) + "/.local").c_str(), 0755);
    mkdir((std::string(home) + "/.local/share").c_str(), 0755);
    mkdir((std::string(home) + "/.local/share/nflow").c_str(), 0755);
  }
  mkdir(data_dir.c_str(), 0755);

  std::string bin = "nflowd";
  char exe[1024] = {0};
  ssize_t n = readlink("/proc/self/exe", exe, sizeof(exe) - 1U);
  if (n > 0) {
    exe[n] = '\0';
    std::string exepath(exe);
    size_t slash = exepath.find_last_of('/');
    if (slash != std::string::npos) {
      std::string cand = exepath.substr(0, slash) + "/nflowd";
      if (access(cand.c_str(), X_OK) == 0) bin = cand;
    }
  }
  std::string port_s = std::to_string(s->port);
  std::string cfg_p = data_dir + "/providers.conf";
  std::string prm_p = data_dir + "/prompts.tsv";
  std::string trc_p = data_dir + "/traces.jsonl";
  char *argv[] = {
      const_cast<char *>(bin.c_str()),
      const_cast<char *>("--port"), const_cast<char *>(port_s.c_str()),
      const_cast<char *>("--config"), const_cast<char *>(cfg_p.c_str()),
      const_cast<char *>("--prompts-file"), const_cast<char *>(prm_p.c_str()),
      const_cast<char *>("--trace-log"), const_cast<char *>(trc_p.c_str()),
      const_cast<char *>("--nbase-url"), const_cast<char *>("http://127.0.0.1:1307"),
      nullptr};
  GPid pid = 0;
  GError *err = nullptr;
  if (g_spawn_async(nullptr, argv, nullptr,
                    static_cast<GSpawnFlags>(G_SPAWN_SEARCH_PATH | G_SPAWN_DO_NOT_REAP_CHILD),
                    nullptr, nullptr, &pid, &err)) {
    s->gw_pid = pid;
    g_child_watch_add(pid, [](GPid cpid, gint status, gpointer data) {
      auto *st = static_cast<State *>(data);
      g_spawn_close_pid(cpid);
      if (st && st->gw_pid == cpid) {
        st->gw_pid = 0;
        st->gw_online = false;
        if (st->gw_btn) gtk_button_set_label(GTK_BUTTON(st->gw_btn), "Start Gateway");
        st->set_health_indicators(nflow_studio_cli::summarize_health_indicators(true, false, ""));
        char msg[96];
        std::snprintf(msg, sizeof(msg), "nflowd exited (status=%d).", status);
        st->set_status(msg, "err");
      }
    }, s);
    s->set_status("Starting nflowd on " + s->url + "...");
    g_timeout_add(650, [](gpointer p) -> gboolean {
      refresh_all(*static_cast<State *>(p));
      return G_SOURCE_REMOVE;
    }, s);
  } else {
    std::string msg = err ? err->message : "failed to spawn nflowd";
    if (err) g_error_free(err);
    s->set_status("Cannot start nflowd: " + msg);
  }
}

inline void on_refresh_all(GtkButton *, gpointer data) {
  refresh_all(*static_cast<State *>(data));
}

inline void on_check_update(GtkButton *btn, gpointer data) {
  static std::atomic<bool> busy{false};
  if (busy.exchange(true)) return;
  State *s = static_cast<State *>(data);
  if (btn) gtk_widget_set_sensitive(GTK_WIDGET(btn), FALSE);
  s->upd_busy = true;
  s->upd_status = "Checking GitHub Releases...";
  update_overview_stepper(*s);
  s->set_status(s->upd_status);

  struct CheckRes {
    State *s;
    GtkButton *btn;
    int code;
    std::string body;
  };
  std::string h = s->host;
  uint16_t p = s->port;
  std::string ak = s->api_key;
  std::thread([s, btn, h, p, ak]() {
    nflow_http_response_t res;
    std::memset(&res, 0, sizeof(res));
    nflow_status_t st = nflow_http_request(
        h.c_str(), p, "GET", "/api/admin/update",
        ak.empty() ? nullptr : ak.c_str(), nullptr,
        "application/json", nullptr, 0, 5000, &res);
    auto *cr = new CheckRes{};
    cr->s = s;
    cr->btn = btn;
    cr->code = (st == NFLOW_OK) ? res.status_code : 0;
    cr->body = (st == NFLOW_OK && res.body) ? std::string(res.body, res.body_len) : "";
    nflow_http_response_free(&res);
    g_idle_add([](gpointer ptr) -> gboolean {
      auto *r = static_cast<CheckRes *>(ptr);
      busy.store(false);
      r->s->upd_busy = false;
      if (r->btn) gtk_widget_set_sensitive(GTK_WIDGET(r->btn), TRUE);
      if (r->code != 200 || r->body.empty()) {
        r->s->upd_status = "Update check failed (cannot reach GitHub Releases).";
        update_overview_stepper(*r->s);
        r->s->set_status(r->s->upd_status);
        GtkWidget *dlg = gtk_message_dialog_new(
            GTK_WINDOW(r->s->window), GTK_DIALOG_MODAL, GTK_MESSAGE_WARNING, GTK_BUTTONS_OK,
            "Could not check GitHub Releases.\nMake sure nflowd is running and online.");
        gtk_dialog_run(GTK_DIALOG(dlg));
        gtk_widget_destroy(dlg);
      } else {
        char latest[64] = {0}, url[256] = {0};
        nflow_json_get_string(r->body.c_str(), "latest", latest, sizeof(latest));
        nflow_json_get_string(r->body.c_str(), "url", url, sizeof(url));
        bool avail = r->body.find("\"update_available\":true") != std::string::npos;
        std::string msg = avail
            ? ("Update available: v" NFLOW_VERSION_STR " -> v" + std::string(latest) +
               "\n\nOpen GitHub Releases to download the new package?")
            : ("You are up to date (v" NFLOW_VERSION_STR ", latest: v" + std::string(latest) + ").");
        r->s->upd_status = avail ? ("Update available: v" + std::string(latest))
                                 : ("Up to date (v" NFLOW_VERSION_STR ")");
        update_overview_stepper(*r->s);
        r->s->set_status(r->s->upd_status);
        GtkWidget *dlg = gtk_message_dialog_new(
            GTK_WINDOW(r->s->window), GTK_DIALOG_MODAL, GTK_MESSAGE_INFO,
            avail ? GTK_BUTTONS_YES_NO : GTK_BUTTONS_OK, "%s", msg.c_str());
        gint resp = gtk_dialog_run(GTK_DIALOG(dlg));
        gtk_widget_destroy(dlg);
        if (avail && resp == GTK_RESPONSE_YES && url[0] != '\0') {
          ui::open_url(url);
        }
      }
      delete r;
      return G_SOURCE_REMOVE;
    }, cr);
  }).detach();
}

inline void on_probe_providers(GtkButton *, gpointer data) {
  State *s = static_cast<State *>(data);
  int code = 0;
  std::string body = s->http_call("GET", "/api/providers/health", "", &code);
  set_text_view(s->prov_view, body.empty() ? "No response from /api/providers/health" : pretty_json(body));
  if (code == 401) {
    s->set_status("Unauthorized (check --api-key) probing provider health.");
    return;
  }
  s->set_status(code == 200 ? "Probed all provider health endpoints."
                            : ("Provider health probe failed (HTTP " + std::to_string(code) + ")."));
}

inline void on_save_providers(GtkButton *, gpointer data) {
  State *s = static_cast<State *>(data);
  std::string body, err;
  if (!nflow_studio_cli::build_providers_save_json(nullptr, &body, &err)) {
    s->set_status(err.empty() ? "Invalid providers save request." : err);
    return;
  }
  int code = 0;
  (void)s->http_call("POST", "/api/providers/save", body, &code);
  if (code == 401) {
    s->set_status("Unauthorized (check --api-key) saving providers.");
    return;
  }
  if (code != 200) {
    s->set_status("Save providers failed (HTTP " + std::to_string(code) + ").");
    return;
  }
  s->set_status("Saved providers configuration to disk.");
}

inline void on_reset_circuit(GtkButton *, gpointer data) {
  State *s = static_cast<State *>(data);
  const char *name = gtk_entry_get_text(GTK_ENTRY(s->reset_name));
  if (!name || !name[0]) {
    s->set_status("Enter provider name to reset circuit breaker.");
    return;
  }
  int code = 0;
  std::string path = nflow_studio_cli::build_provider_action_path(name, "/reset-circuit");
  (void)s->http_call("POST", path.c_str(), "{}", &code);
  if (code == 401) {
    s->set_status("Unauthorized (check --api-key) resetting circuit breaker.");
    return;
  }
  if (code != 200) {
    s->set_status("Reset circuit failed (HTTP " + std::to_string(code) + ").");
    return;
  }
  refresh_providers(*s);
  s->set_status(std::string("Reset circuit breaker: ") + name);
}

inline void on_add_provider(GtkButton *, gpointer data) {
  State *s = static_cast<State *>(data);
  const char *n = gtk_entry_get_text(GTK_ENTRY(s->prov_name));
  const char *p = gtk_entry_get_text(GTK_ENTRY(s->prov_prefix));
  const char *u = gtk_entry_get_text(GTK_ENTRY(s->prov_url));
  const char *k = gtk_entry_get_text(GTK_ENTRY(s->prov_key));
  std::string body, err;
  if (!nflow_studio_cli::build_provider_upsert_json(n, p, u, k, &body, &err)) {
    s->set_status(err.empty() ? "Invalid provider inputs." : err);
    return;
  }
  int code = 0;
  (void)s->http_call("POST", "/api/providers", body, &code);
  if (code == 401) {
    s->set_status("Unauthorized (check --api-key) adding provider.");
    return;
  }
  if (code != 200 && code != 201) {
    s->set_status("Add provider failed (HTTP " + std::to_string(code) + ").");
    return;
  }
  gtk_entry_set_text(GTK_ENTRY(s->prov_name), "");
  gtk_entry_set_text(GTK_ENTRY(s->prov_prefix), "");
  gtk_entry_set_text(GTK_ENTRY(s->prov_url), "");
  gtk_entry_set_text(GTK_ENTRY(s->prov_key), "");
  refresh_providers(*s);
  s->set_status(std::string("Added provider: ") + n);
}

inline void on_filter_traces(GtkWidget *, gpointer data) {
  State *s = static_cast<State *>(data);
  if (!s) return;
  s->trace_page = 0U;
  apply_trace_filter_view(*s, true);
}

inline void on_trace_chip_clicked(GtkWidget *btn, gpointer data) {
  State *s = static_cast<State *>(data);
  if (!s || !btn) return;
  int picked = -1;
  for (size_t i = 0U; i < s->trace_chips.size(); i++) {
    if (s->trace_chips[i] == btn) {
      picked = static_cast<int>(i);
      break;
    }
  }
  if (picked < 0) return;
  if (s->trace_filter && gtk_combo_box_get_active(GTK_COMBO_BOX(s->trace_filter)) != picked) {
    gtk_combo_box_set_active(GTK_COMBO_BOX(s->trace_filter), picked);
    return;
  }
  s->trace_page = 0U;
  apply_trace_filter_view(*s, true);
}

inline void on_trace_query_changed(GtkEditable *, gpointer data) {
  State *s = static_cast<State *>(data);
  if (!s) return;
  s->trace_page = 0U;
  if (!s->raw_traces.empty()) {
    apply_trace_filter_view(*s, false);
  }
}

inline void on_traces_prev(GtkButton *, gpointer data) {
  State *s = static_cast<State *>(data);
  if (!s) return;
  if (s->trace_page > 0U) s->trace_page--;
  apply_trace_filter_view(*s, true);
}

inline void on_traces_next(GtkButton *, gpointer data) {
  State *s = static_cast<State *>(data);
  if (!s) return;
  s->trace_page++;
  apply_trace_filter_view(*s, true);
}

inline void on_search_traces_nbase(GtkButton *, gpointer data) {
  State *s = static_cast<State *>(data);
  const char *q = gtk_entry_get_text(GTK_ENTRY(s->trace_query));
  if (!q || !q[0]) {
    refresh_traces(*s);
    return;
  }
  std::string path, err;
  if (!nflow_studio_cli::build_trace_search_path_checked(q, &path, &err)) {
    s->set_status(err.empty() ? "Invalid trace search query." : err);
    return;
  }
  int code = 0;
  std::string res = s->http_call("GET", path.c_str(), "", &code);
  set_text_view(s->trace_view, res.empty() ? "No matching traces." : pretty_json(res));
  if (code == 401) {
    s->set_status("Unauthorized (check --api-key) searching traces.");
    return;
  }
  s->set_status(code == 200 ? (std::string("BM25 trace search on nbase: ") + q)
                            : ("Trace search failed (HTTP " + std::to_string(code) + ")."));
}

inline void on_export_traces_nbase(GtkButton *, gpointer data) {
  State *s = static_cast<State *>(data);
  int code = 0;
  std::string res = s->http_call("GET", "/api/traces/export", "", &code);
  set_text_view(s->trace_view, res.empty() ? "No exported traces." : res);
  if (code == 401) {
    s->set_status("Unauthorized (check --api-key) exporting traces.");
    return;
  }
  s->set_status(code == 200 ? "Exported gateway traces (JSONL)."
                            : ("Export traces failed (HTTP " + std::to_string(code) + ")."));
}

inline void on_save_traces_nbase(GtkButton *, gpointer data) {
  State *s = static_cast<State *>(data);
  if (!s || !s->window) return;
  int code = 0;
  std::string res = s->http_call("GET", "/api/traces/export", "", &code);
  if (code == 401) {
    s->set_status("Unauthorized (check --api-key) exporting traces.");
    return;
  }
  if (code != 200) {
    s->set_status("Export traces failed (HTTP " + std::to_string(code) + ").");
    return;
  }
  set_text_view(s->trace_view, res.empty() ? "No exported traces." : res);
  if (res.find_first_not_of(" \t\r\n") == std::string::npos) {
    s->set_status("No exported traces to save.");
    return;
  }

  GtkWidget *dlg = gtk_file_chooser_dialog_new(
      "Save Exported Traces (JSONL)",
      GTK_WINDOW(s->window),
      GTK_FILE_CHOOSER_ACTION_SAVE,
      "_Cancel", GTK_RESPONSE_CANCEL,
      "_Save", GTK_RESPONSE_ACCEPT,
      nullptr);
  gtk_file_chooser_set_do_overwrite_confirmation(GTK_FILE_CHOOSER(dlg), TRUE);
  gtk_file_chooser_set_current_name(GTK_FILE_CHOOSER(dlg), "nflow-traces.jsonl");
  GtkFileFilter *flt = gtk_file_filter_new();
  gtk_file_filter_set_name(flt, "JSON Lines (*.jsonl)");
  gtk_file_filter_add_pattern(flt, "*.jsonl");
  gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(dlg), flt);

  std::string saved_path;
  if (gtk_dialog_run(GTK_DIALOG(dlg)) == GTK_RESPONSE_ACCEPT) {
    char *fname = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(dlg));
    if (fname && fname[0] != '\0') saved_path = fname;
    if (fname) g_free(fname);
  }
  gtk_widget_destroy(dlg);
  if (saved_path.empty()) return;

  size_t lines = 0U;
  std::string err;
  if (!nflow_studio_cli::write_traces_jsonl_file(saved_path.c_str(), res, &lines, &err)) {
    s->set_status(err.empty() ? "Failed to save JSONL traces." : err);
    return;
  }
  s->set_status("Saved " + std::to_string(static_cast<unsigned long long>(lines)) +
                " trace line(s) to " + saved_path + ".");
}

inline void on_recall_memory_nbase(GtkButton *, gpointer data) {
  State *s = static_cast<State *>(data);
  const char *q = gtk_entry_get_text(GTK_ENTRY(s->trace_query));
  std::string body, err;
  if (!nflow_studio_cli::build_memory_recall_json(q, nullptr, &body, &err)) {
    s->set_status(err.empty() ? "Invalid memory recall query." : err);
    return;
  }
  int code = 0;
  std::string res = s->http_call("POST", "/api/memory/recall", body, &code);
  set_text_view(s->trace_view, res.empty() ? "No recalled agent memory." : pretty_json(res));
  if (code == 401) {
    s->set_status("Unauthorized (check --api-key) recalling agent memory.");
    return;
  }
  if (code == 502) {
    s->set_status("nbase unreachable for /api/memory/recall (HTTP 502).");
    return;
  }
  s->set_status(code == 200 ? (std::string("Recalled agent memory on nbase: ") + q)
                            : ("Memory recall failed (HTTP " + std::to_string(code) + ")."));
}

inline void on_nbase_status(GtkButton *, gpointer data) {
  State *s = static_cast<State *>(data);
  int code = 0;
  std::string res = s->http_call("GET", "/api/nbase/status", "", &code);
  set_text_view(s->trace_view, res.empty() ? "No response from /api/nbase/status." : pretty_json(res));
  if (code == 401) {
    s->set_status("Unauthorized (check --api-key) probing /api/nbase/status.");
    return;
  }
  if (code != 200) {
    s->set_status("nbase status probe failed (HTTP " + std::to_string(code) + ").");
    return;
  }
  bool reachable = false;
  char nbh[128] = {0};
  int64_t nbp = 0;
  nflow_json_get_bool(res.c_str(), "reachable", &reachable);
  nflow_json_get_string(res.c_str(), "host", nbh, sizeof(nbh));
  nflow_json_get_i64(res.c_str(), "port", &nbp);
  s->set_status(std::string("nbase semantic backend ") + (reachable ? "ONLINE" : "OFFLINE") +
                (nbh[0] ? (std::string(" (") + nbh + ":" + std::to_string(nbp) + ")") : ""));
}

inline void on_clear_cache(GtkButton *, gpointer data) {
  State *s = static_cast<State *>(data);
  const auto confirm = nflow_studio_cli::confirm_clear_cache_copy();
  if (!ui::confirm_dialog(
          s->window, confirm.title.c_str(), confirm.message.c_str(), confirm.confirm_label, true)) {
    return;
  }
  int code = 0;
  (void)s->http_call("POST", "/api/cache/clear", "{}", &code);
  if (code == 401) {
    s->set_status("Unauthorized (check --api-key) clearing cache.");
    return;
  }
  if (code != 200) {
    s->set_status("Clear cache failed (HTTP " + std::to_string(code) + ").");
    return;
  }
  refresh_overview(*s);
  s->set_status("Cleared exact cache.");
}

inline void on_clear_traces(GtkButton *, gpointer data) {
  State *s = static_cast<State *>(data);
  const auto confirm = nflow_studio_cli::confirm_clear_traces_copy();
  if (!ui::confirm_dialog(
          s->window, confirm.title.c_str(), confirm.message.c_str(), confirm.confirm_label, true)) {
    return;
  }
  int code = 0;
  (void)s->http_call("POST", "/api/traces/clear", "{}", &code);
  if (code == 401) {
    s->set_status("Unauthorized (check --api-key) clearing traces.");
    return;
  }
  if (code != 200) {
    s->set_status("Clear traces failed (HTTP " + std::to_string(code) + ").");
    return;
  }
  s->trace_page = 0U;
  refresh_traces(*s);
  s->set_status("Cleared gateway traces.");
}

inline void on_copy_mcp_cfg(GtkButton *, gpointer data) {
  State *s = static_cast<State *>(data);
  if (!s) return;
  s->set_status("Copied nflow mcp.json snippet to clipboard.");
}

inline gboolean on_auto_refresh(gpointer data) {
  State *s = static_cast<State *>(data);
  if (s && s->window && gtk_widget_get_visible(s->window)) {
    refresh_overview(*s);
  }
  return G_SOURCE_CONTINUE;
}

inline void on_save_prompt(GtkButton *, gpointer data) {
  State *s = static_cast<State *>(data);
  const char *n = gtk_entry_get_text(GTK_ENTRY(s->prompt_name));
  const char *sys = gtk_entry_get_text(GTK_ENTRY(s->prompt_sys));
  std::string body, err;
  if (!nflow_studio_cli::build_prompt_upsert_json(n, sys, &body, &err)) {
    s->set_status(err.empty() ? "Invalid prompt inputs." : err);
    return;
  }
  int code = 0;
  (void)s->http_call("POST", "/api/prompts", body, &code);
  if (code == 401) {
    s->set_status("Unauthorized (check --api-key) saving prompt.");
    return;
  }
  if (code != 200 && code != 201) {
    s->set_status("Failed saving prompt (HTTP " + std::to_string(code) + ").");
    return;
  }
  refresh_prompts(*s);
  s->set_status(std::string("Saved prompt version: ") + n);
}

inline void on_delete_prompt(GtkButton *, gpointer data) {
  State *s = static_cast<State *>(data);
  const char *n = gtk_entry_get_text(GTK_ENTRY(s->prompt_name));
  if (!n || !n[0]) {
    s->set_status("Enter prompt name to delete.");
    return;
  }
  const auto confirm = nflow_studio_cli::confirm_delete_prompt_copy(n);
  if (!ui::confirm_dialog(
          s->window, confirm.title.c_str(), confirm.message.c_str(), confirm.confirm_label, true)) {
    return;
  }
  int code = 0;
  std::string path = "/api/prompts/" + nflow_studio_cli::url_encode_segment(n);
  (void)s->http_call("DELETE", path.c_str(), "", &code);
  if (code == 401) {
    s->set_status("Unauthorized (check --api-key) deleting prompt.");
    return;
  }
  if (code < 200 || code >= 300) {
    s->set_status("Delete prompt failed (HTTP " + std::to_string(code) + ").");
    return;
  }
  refresh_prompts(*s);
  s->set_status(std::string("Deleted prompt: ") + n);
}

inline void on_run_eval(GtkButton *, gpointer data) {
  State *s = static_cast<State *>(data);
  const char *m = gtk_entry_get_text(GTK_ENTRY(s->eval_model));
  const char *in = gtk_entry_get_text(GTK_ENTRY(s->eval_input));
  const char *ex = gtk_entry_get_text(GTK_ENTRY(s->eval_expect));
  std::string body, err;
  if (!nflow_studio_cli::build_eval_run_json("gtk-studio", m, in, ex, &body, &err)) {
    s->set_status(err.empty() ? "Invalid eval inputs." : err);
    return;
  }
  int code = 0;
  std::string res = s->http_call("POST", "/api/evals/run", body, &code);
  set_text_view(s->eval_out, res.empty() ? "No response from /api/evals/run" : pretty_json(res));
  if (code == 401) {
    s->set_status("Unauthorized (check --api-key) running eval.");
    return;
  }
  s->set_status(code == 200 ? "Eval finished." : ("Eval failed (HTTP " + std::to_string(code) + ")."));
}

inline void on_test_chat(GtkButton *, gpointer data) {
  State *s = static_cast<State *>(data);
  const char *m = gtk_entry_get_text(GTK_ENTRY(s->eval_model));
  const char *sys = s->prompt_sys ? gtk_entry_get_text(GTK_ENTRY(s->prompt_sys)) : "";
  const char *in = gtk_entry_get_text(GTK_ENTRY(s->eval_input));
  std::string body, err;
  if (!nflow_studio_cli::build_chat_completions_json(m, sys, in, &body, &err)) {
    s->set_status(err.empty() ? "Invalid chat completion inputs." : err);
    return;
  }
  int code = 0;
  auto t0 = std::chrono::steady_clock::now();
  std::string res = s->http_call("POST", "/v1/chat/completions", body, &code);
  double elapsed_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
  if (code == 401) {
    set_text_view(s->eval_out, res.empty() ? "No response from /v1/chat/completions" : pretty_json(res));
    s->set_status("Unauthorized (check --api-key) calling /v1/chat/completions.");
    return;
  }
  if (code == 402) {
    set_text_view(s->eval_out, res.empty() ? "No response from /v1/chat/completions" : pretty_json(res));
    s->set_status("Daily budget cap reached (HTTP 402) on /v1/chat/completions.");
    return;
  }
  if (code == 429) {
    set_text_view(s->eval_out, res.empty() ? "No response from /v1/chat/completions" : pretty_json(res));
    s->set_status("Rate limited (HTTP 429) on /v1/chat/completions.");
    return;
  }
  if (code == 200) {
    auto sum = nflow_studio_cli::summarize_chat_completion_response(res, m, elapsed_ms);
    std::string view = sum.detail_header;
    if (!view.empty()) view += "\n";
    view += res.empty() ? "No response from /v1/chat/completions" : pretty_json(res);
    set_text_view(s->eval_out, view);
    refresh_overview(*s);
    refresh_traces(*s);
    s->set_status(sum.status_line);
    return;
  }
  set_text_view(s->eval_out, res.empty() ? "No response from /v1/chat/completions" : pretty_json(res));
  refresh_overview(*s);
  refresh_traces(*s);
  s->set_status("Chat completion failed (HTTP " + std::to_string(code) + ").");
}

inline void on_compare_eval(GtkButton *, gpointer data) {
  State *s = static_cast<State *>(data);
  const char *ma = gtk_entry_get_text(GTK_ENTRY(s->eval_model));
  const char *mb = s->eval_model_b ? gtk_entry_get_text(GTK_ENTRY(s->eval_model_b)) : "";
  const char *in = gtk_entry_get_text(GTK_ENTRY(s->eval_input));
  const char *ex = gtk_entry_get_text(GTK_ENTRY(s->eval_expect));
  std::string body, err;
  if (!nflow_studio_cli::build_eval_compare_json(ma, mb, in, ex, &body, &err)) {
    s->set_status(err.empty() ? "Invalid A/B compare inputs." : err);
    return;
  }
  int code = 0;
  std::string res = s->http_call("POST", "/api/evals/compare", body, &code);
  set_text_view(s->eval_out, res.empty() ? "No response from /api/evals/compare" : pretty_json(res));
  if (code == 401) {
    s->set_status("Unauthorized (check --api-key) running A/B compare.");
    return;
  }
  if (code != 200) {
    s->set_status("A/B compare failed (HTTP " + std::to_string(code) + ").");
    return;
  }
  char winner[32] = {0};
  nflow_json_get_string(res.c_str(), "winner", winner, sizeof(winner));
  s->set_status(winner[0] ? (std::string("A/B Compare complete: winner=") + winner)
                          : "A/B Compare complete.");
}

inline void on_batch_eval(GtkButton *, gpointer data) {
  State *s = static_cast<State *>(data);
  if (!s || !s->window) return;
  GtkWidget *dlg = gtk_file_chooser_dialog_new(
      "Select Eval Batch Suite JSON",
      GTK_WINDOW(s->window),
      GTK_FILE_CHOOSER_ACTION_OPEN,
      "_Cancel", GTK_RESPONSE_CANCEL,
      "_Run Batch", GTK_RESPONSE_ACCEPT,
      nullptr);
  GtkFileFilter *flt = gtk_file_filter_new();
  gtk_file_filter_set_name(flt, "JSON Suites (*.json)");
  gtk_file_filter_add_pattern(flt, "*.json");
  gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(dlg), flt);
  std::string body, err;
  bool picked = false;
  if (gtk_dialog_run(GTK_DIALOG(dlg)) == GTK_RESPONSE_ACCEPT) {
    char *fname = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(dlg));
    if (fname && fname[0] != '\0') {
      picked = true;
      if (!nflow_studio_cli::read_eval_batch_suite_file(fname, &body, &err)) {
        g_free(fname);
        gtk_widget_destroy(dlg);
        s->set_status(err.empty() ? "Invalid eval suite JSON." : err);
        return;
      }
    }
    if (fname) g_free(fname);
  }
  gtk_widget_destroy(dlg);
  if (!picked) return;

  int code = 0;
  std::string res = s->http_call("POST", "/api/evals/batch", body, &code);
  set_text_view(s->eval_out, res.empty() ? "No response from /api/evals/batch" : pretty_json(res));
  if (code == 401) {
    s->set_status("Unauthorized (check --api-key) running batch eval.");
    return;
  }
  if (code != 200) {
    s->set_status("Batch eval failed (HTTP " + std::to_string(code) + ").");
    return;
  }
  int64_t passed = 0, total = 0;
  nflow_json_get_i64(res.c_str(), "passed", &passed);
  nflow_json_get_i64(res.c_str(), "total", &total);
  s->set_status("Batch eval complete: " + std::to_string(static_cast<long long>(passed)) + "/" +
                std::to_string(static_cast<long long>(total)) + " passed.");
}

inline void on_apply_cfg(GtkButton *, gpointer data) {
  State *s = static_cast<State *>(data);
  const char *raw_url = gtk_entry_get_text(GTK_ENTRY(s->cfg_url));
  if (!s->apply_url(raw_url ? raw_url : "")) {
    s->set_status("Invalid Gateway URL (expected http://host:port)");
    return;
  }
  bool ex = ui::get_switch_active(s->cfg_exact);
  bool sm = ui::get_switch_active(s->cfg_semantic);
  double th = gtk_range_get_value(GTK_RANGE(s->cfg_thresh));
  const char *rps_str = s->cfg_rate_limit ? gtk_entry_get_text(GTK_ENTRY(s->cfg_rate_limit)) : "0";
  const char *tmo_str = s->cfg_timeout_ms ? gtk_entry_get_text(GTK_ENTRY(s->cfg_timeout_ms)) : "30000";
  const char *bdg_str = s->cfg_budget_usd ? gtk_entry_get_text(GTK_ENTRY(s->cfg_budget_usd)) : "0";

  std::string body, err;
  if (!nflow_studio_cli::build_config_patch_json(ex, sm, th, rps_str, tmo_str, bdg_str, &body, &err)) {
    s->set_status(err);
    return;
  }
  int code = 0;
  (void)s->http_call("POST", "/api/config", body, &code);
  if (code == 401) {
    s->set_status("Unauthorized (check --api-key) applying config to " + s->url);
    return;
  }
  if (code != 200) {
    s->set_status(code == 0 ? ("Failed to reach " + s->url)
                            : ("Config rejected (HTTP " + std::to_string(code) + ")"));
    return;
  }
  s->cfg_synced = false;
  const std::string mcp_snippet = nflow_studio_cli::build_mcp_config_snippet(s->url);
  if (s->cfg_mcp_tv) {
    set_text_view(s->cfg_mcp_tv, mcp_snippet);
  }
  if (s->cfg_mcp_copy_btn) {
    ui::set_copy_button_text(s->cfg_mcp_copy_btn, mcp_snippet.c_str());
  }
  refresh_all(*s);
  s->set_status("Applied config to " + s->url);
}

inline int run_studio(int argc, char **argv) {
  nflow_studio_cli::StudioCliOptions opts;
  if (!nflow_studio_cli::parse_studio_args(argc, argv, &opts)) {
    return 1;
  }
  if (opts.show_help) {
    nflow_studio_cli::print_studio_usage(argv[0]);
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

  State s;
  s.url = opts.url;
  s.host = opts.host;
  s.port = opts.port;
  s.api_key = opts.api_key;

  gtk_init(&argc, &argv);
  s.dark_mode = load_dark_mode_pref();
  ui::register_bundled_fonts();
  ui::apply_theme_css();

  /* Instant branded GTK3 Splash screen */
  GtkWidget *splash = gtk_window_new(GTK_WINDOW_TOPLEVEL);
  gtk_window_set_title(GTK_WINDOW(splash), "nflow Studio");
  gtk_window_set_decorated(GTK_WINDOW(splash), FALSE);
  gtk_window_set_position(GTK_WINDOW(splash), GTK_WIN_POS_CENTER);
  gtk_window_set_default_size(GTK_WINDOW(splash), 420, 146);
  ui::set_dark_mode(splash, s.dark_mode);
  GtkWidget *sroot = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
  gtk_box_pack_start(GTK_BOX(sroot), ui::make_stripe(), FALSE, FALSE, 0);
  GtkWidget *sbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
  gtk_widget_set_margin_start(sbox, 24);
  gtk_widget_set_margin_end(sbox, 24);
  gtk_widget_set_margin_top(sbox, 18);
  gtk_widget_set_margin_bottom(sbox, 18);
  GtkWidget *stitle = gtk_label_new("nflow Studio");
  ui::add_class(stitle, "nb-title");
  GtkWidget *ssub = gtk_label_new("v" NFLOW_VERSION_STR "  |  " NFLOW_COMPANY_NAME "  |  C11 AI Gateway");
  ui::add_class(ssub, "nb-sub");
  GtkWidget *srow = ui::make_spinner("Connecting to nflowd AI Gateway...", 16, true);
  gtk_widget_set_halign(srow, GTK_ALIGN_CENTER);
  gtk_box_pack_start(GTK_BOX(sbox), stitle, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(sbox), ssub, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(sbox), srow, FALSE, FALSE, 4);
  gtk_box_pack_start(GTK_BOX(sroot), sbox, TRUE, TRUE, 0);
  gtk_container_add(GTK_CONTAINER(splash), sroot);
  gtk_widget_show_all(splash);
  while (gtk_events_pending()) gtk_main_iteration();

  s.window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
  gtk_window_set_title(GTK_WINDOW(s.window), "nflow Studio v" NFLOW_VERSION_STR " - " NFLOW_COMPANY_NAME);
  gtk_window_set_default_size(GTK_WINDOW(s.window), 980, 680);
  ui::set_dark_mode(s.window, s.dark_mode);
  {
    const char *home = std::getenv("HOME");
    std::string local_icon = home ? (std::string(home) + "/.local/share/icons/hicolor/256x256/apps/nflow-studio.png") : "";
    const char *candidates[] = {
        local_icon.c_str(),
        "assets/n2flowjs.png",
        "/usr/share/icons/hicolor/256x256/apps/nflow.png",
        "/usr/local/share/icons/hicolor/256x256/apps/nflow.png",
        nullptr};
    for (int i = 0; candidates[i]; i++) {
      if (candidates[i][0] != '\0' && access(candidates[i], R_OK) == 0) {
        gtk_window_set_icon_from_file(GTK_WINDOW(s.window), candidates[i], nullptr);
        break;
      }
    }
  }
  g_signal_connect(s.window, "destroy", G_CALLBACK(gtk_main_quit), nullptr);
  g_signal_connect(
      s.window,
      "key-press-event",
      G_CALLBACK(+[](GtkWidget *, GdkEventKey *ev, gpointer data) -> gboolean {
        auto *st = static_cast<State *>(data);
        if (!st || !ev) return FALSE;
        const bool ctrl = (ev->state & GDK_CONTROL_MASK) != 0;
        const bool is_f5 = (ev->keyval == GDK_KEY_F5);
        if (!ctrl && !is_f5) return FALSE;
        const unsigned int code = static_cast<unsigned int>(gdk_keyval_to_unicode(ev->keyval));
        const auto act = nflow_studio_cli::resolve_studio_shortcut(ctrl, code, is_f5);
        if (act == nflow_studio_cli::StudioShortcutAction::NONE) return FALSE;
        const int tab = nflow_studio_cli::shortcut_target_tab(act);
        if (tab >= 0) {
          if (st->notebook) gtk_notebook_set_current_page(GTK_NOTEBOOK(st->notebook), tab);
          if (act == nflow_studio_cli::StudioShortcutAction::FOCUS_TRACE_SEARCH && st->trace_query) {
            gtk_widget_grab_focus(st->trace_query);
            gtk_editable_select_region(GTK_EDITABLE(st->trace_query), 0, -1);
          }
          return TRUE;
        }
        if (act == nflow_studio_cli::StudioShortcutAction::REFRESH) {
          refresh_all(*st);
          return TRUE;
        }
        if (act == nflow_studio_cli::StudioShortcutAction::TOGGLE_THEME) {
          on_toggle_theme(nullptr, st);
          return TRUE;
        }
        return FALSE;
      }),
      &s);

  s.root_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
  gtk_container_add(GTK_CONTAINER(s.window), s.root_box);

  /* Top N2FlowJS tricolor stripe (matches nbase Studio) */
  gtk_box_pack_start(GTK_BOX(s.root_box), ui::make_stripe(), FALSE, FALSE, 0);

  /* Header (matching nbase Service Admin style) */
  GtkWidget *hdr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
  ui::add_class(hdr, "nb-header");
  GtkWidget *title_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 1);
  GtkWidget *title = gtk_label_new("nflow Studio");
  gtk_widget_set_halign(title, GTK_ALIGN_START);
  ui::add_class(title, "nb-title");
  GtkWidget *sub = gtk_label_new(("v" NFLOW_VERSION_STR "  |  " NFLOW_COMPANY_NAME "  |  C11 AI Gateway  |  " + s.url).c_str());
  gtk_widget_set_halign(sub, GTK_ALIGN_START);
  ui::add_class(sub, "nb-sub");
  gtk_box_pack_start(GTK_BOX(title_box), title, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(title_box), sub, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(hdr), title_box, FALSE, FALSE, 0);

  s.gw_avatar_slot = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
  gtk_widget_set_valign(s.gw_avatar_slot, GTK_ALIGN_CENTER);
  s.conn_badge_slot = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
  gtk_widget_set_valign(s.conn_badge_slot, GTK_ALIGN_CENTER);
  s.nbase_dot_slot = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
  gtk_widget_set_valign(s.nbase_dot_slot, GTK_ALIGN_CENTER);
  s.set_health_indicators(nflow_studio_cli::summarize_health_indicators(false, false, ""));
  gtk_box_pack_start(GTK_BOX(hdr), s.gw_avatar_slot, FALSE, FALSE, 2);
  gtk_box_pack_start(GTK_BOX(hdr), s.conn_badge_slot, FALSE, FALSE, 6);
  gtk_box_pack_start(GTK_BOX(hdr), s.nbase_dot_slot, FALSE, FALSE, 4);

  s.gw_btn = ui::make_button("Start Gateway", false);
  g_signal_connect(s.gw_btn, "clicked", G_CALLBACK(on_toggle_gateway), &s);
  gtk_box_pack_start(GTK_BOX(hdr), s.gw_btn, FALSE, FALSE, 0);

  GtkWidget *open_btn = ui::make_button("Open Web UI", true);
  g_signal_connect(open_btn, "clicked", G_CALLBACK(on_open_web), &s);
  gtk_box_pack_end(GTK_BOX(hdr), open_btn, FALSE, FALSE, 0);

  s.theme_btn = ui::make_button(s.dark_mode ? "Light" : "Dark", false);
  g_signal_connect(s.theme_btn, "clicked", G_CALLBACK(on_toggle_theme), &s);
  gtk_box_pack_end(GTK_BOX(hdr), s.theme_btn, FALSE, FALSE, 0);

  GtkWidget *ref_btn = ui::make_button("Refresh", false);
  g_signal_connect(ref_btn, "clicked", G_CALLBACK(on_refresh_all), &s);
  gtk_box_pack_end(GTK_BOX(hdr), ref_btn, FALSE, FALSE, 0);

  GtkWidget *upd_btn = ui::make_button("Check Update", false);
  g_signal_connect(upd_btn, "clicked", G_CALLBACK(on_check_update), &s);
  gtk_box_pack_end(GTK_BOX(hdr), upd_btn, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(s.root_box), hdr, FALSE, FALSE, 0);

  GtkWidget *bc_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
  gtk_container_set_border_width(GTK_CONTAINER(bc_row), 6);
  s.breadcrumb_slot = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
  update_studio_breadcrumbs(s, 0);
  gtk_box_pack_start(GTK_BOX(bc_row), s.breadcrumb_slot, FALSE, FALSE, 0);

  GtkWidget *kbd_bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
  const auto *kbd_hints = nflow_studio_cli::studio_shortcut_hints();
  const size_t n_kbd = nflow_studio_cli::studio_shortcut_hint_count();
  for (size_t i = 0U; i < n_kbd; ++i) {
    GtkWidget *item = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    gtk_box_pack_start(GTK_BOX(item),
                       ui::make_kbd_group(kbd_hints[i].keys, kbd_hints[i].key_count, "+"),
                       FALSE, FALSE, 0);
    GtkWidget *hlbl = gtk_label_new(kbd_hints[i].label);
    ui::add_class(hlbl, "nb-muted");
    gtk_box_pack_start(GTK_BOX(item), hlbl, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(kbd_bar), item, FALSE, FALSE, 0);
  }
  gtk_box_pack_end(GTK_BOX(bc_row), kbd_bar, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(s.root_box), bc_row, FALSE, FALSE, 0);

  s.notebook = gtk_notebook_new();
  g_signal_connect(
      s.notebook,
      "switch-page",
      G_CALLBACK(+[](GtkNotebook *, GtkWidget *, guint page_num, gpointer data) {
        auto *st = static_cast<State *>(data);
        if (st) update_studio_breadcrumbs(*st, static_cast<int>(page_num));
      }),
      &s);
  gtk_box_pack_start(GTK_BOX(s.root_box), s.notebook, TRUE, TRUE, 4);

  /* Tab 1: Overview */
  GtkWidget *t_ov = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
  gtk_container_set_border_width(GTK_CONTAINER(t_ov), 14);
  GtkWidget *krow = gtk_grid_new();
  gtk_grid_set_column_spacing(GTK_GRID(krow), 10);
  gtk_grid_set_column_homogeneous(GTK_GRID(krow), TRUE);
  gtk_grid_attach(GTK_GRID(krow), make_kpi_card("TOTAL REQUESTS", &s.kpi_reqs), 0, 0, 1, 1);
  gtk_grid_attach(GTK_GRID(krow), make_kpi_card("CACHE HIT (EX/SEM)", &s.kpi_hit), 1, 0, 1, 1);
  gtk_grid_attach(GTK_GRID(krow), make_kpi_card("AVG / P95 LATENCY", &s.kpi_lat), 2, 0, 1, 1);
  gtk_grid_attach(GTK_GRID(krow), make_kpi_card("DAILY SPEND / CAP", &s.kpi_spend), 3, 0, 1, 1);
  gtk_box_pack_start(GTK_BOX(t_ov), krow, FALSE, FALSE, 0);

  GtkWidget *ov_bars = gtk_grid_new();
  gtk_grid_set_column_spacing(GTK_GRID(ov_bars), 16);
  gtk_grid_set_column_homogeneous(GTK_GRID(ov_bars), TRUE);
  gtk_grid_attach(GTK_GRID(ov_bars), ui::make_progress_bar("Cache Hit Rate", 0.0, &s.ov_cache_bar, &s.ov_cache_val_lbl), 0, 0, 1, 1);
  gtk_grid_attach(GTK_GRID(ov_bars), ui::make_progress_bar("Daily Budget Usage", 0.0, &s.ov_budget_bar, &s.ov_budget_val_lbl), 1, 0, 1, 1);
  gtk_box_pack_start(GTK_BOX(t_ov), ov_bars, FALSE, FALSE, 0);

  GtkWidget *ov_kv_grid = gtk_grid_new();
  gtk_grid_set_column_spacing(GTK_GRID(ov_kv_grid), 10);
  gtk_grid_set_column_homogeneous(GTK_GRID(ov_kv_grid), TRUE);
  const char *kv_keys[4] = {"EXACT / SEMANTIC", "RATE LIMITED", "TOKENS SAVED", "AVG / P95 LATENCY"};
  for (int i = 0; i < 4; i++) {
    gtk_grid_attach(GTK_GRID(ov_kv_grid), ui::make_kv_item(kv_keys[i], "-", &s.ov_kv_val[i]), i, 0, 1, 1);
  }
  gtk_box_pack_start(GTK_BOX(t_ov), ov_kv_grid, FALSE, FALSE, 0);

  s.ov_alert_slot = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
  ui::set_alert(s.ov_alert_slot, "Connecting to nflowd", ("Polling gateway telemetry at " + s.url + "...").c_str(), "neutral");
  gtk_box_pack_start(GTK_BOX(t_ov), s.ov_alert_slot, FALSE, FALSE, 0);

  s.ov_skeleton_slot = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
  gtk_box_pack_start(GTK_BOX(s.ov_skeleton_slot), ui::make_skeleton_card(2U, 10), FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(t_ov), s.ov_skeleton_slot, FALSE, FALSE, 0);

  GtkWidget *ov_upd_btn = ui::make_button("Check Update", false);
  g_signal_connect(ov_upd_btn, "clicked", G_CALLBACK(on_check_update), &s);
  GtkWidget *ov_upd_card = ui::make_card("GITHUB RELEASE UPDATES (SHA-256 VERIFIED)", ov_upd_btn);
  s.ov_upd_stepper_slot = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
  s.ov_upd_spinner_slot = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
  update_overview_stepper(s);
  gtk_box_pack_start(GTK_BOX(ov_upd_card), s.ov_upd_stepper_slot, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(ov_upd_card), s.ov_upd_spinner_slot, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(t_ov), ov_upd_card, FALSE, FALSE, 0);

  GtkWidget *ov_bottom_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
  GtkWidget *ov_sw = make_readonly_text_view(200);
  s.ov_detail = gtk_bin_get_child(GTK_BIN(ov_sw));
  gtk_box_pack_start(GTK_BOX(ov_bottom_row), ov_sw, TRUE, TRUE, 0);
  GtkWidget *ov_tl_card = ui::make_card("GATEWAY TIMELINE");
  gtk_widget_set_size_request(ov_tl_card, 270, -1);
  s.ov_timeline_slot = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
  gtk_box_pack_start(GTK_BOX(ov_tl_card), s.ov_timeline_slot, TRUE, TRUE, 0);
  update_overview_timeline(s);
  gtk_box_pack_start(GTK_BOX(ov_bottom_row), ov_tl_card, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(t_ov), ov_bottom_row, TRUE, TRUE, 0);
  GtkWidget *clr_btn = ui::make_danger_button("Clear Exact Cache");
  g_signal_connect(clr_btn, "clicked", G_CALLBACK(on_clear_cache), &s);
  gtk_box_pack_start(GTK_BOX(t_ov), clr_btn, FALSE, FALSE, 0);
  gtk_notebook_append_page(GTK_NOTEBOOK(s.notebook), t_ov,
                           gtk_label_new(nflow_studio_cli::studio_tab_meta(0).gtk_label));

  /* Tab 2: Providers */
  GtkWidget *t_pv = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
  gtk_container_set_border_width(GTK_CONTAINER(t_pv), 14);
  GtkWidget *p_bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
  GtkWidget *probe_btn = ui::make_button("Probe Health", false);
  g_signal_connect(probe_btn, "clicked", G_CALLBACK(on_probe_providers), &s);
  GtkWidget *save_prov_btn = ui::make_button("Save Providers", false);
  g_signal_connect(save_prov_btn, "clicked", G_CALLBACK(on_save_providers), &s);
  s.reset_name = ui::make_input("provider name");
  GtkWidget *rst_btn = ui::make_button("Reset Circuit", false);
  g_signal_connect(rst_btn, "clicked", G_CALLBACK(on_reset_circuit), &s);
  gtk_box_pack_start(GTK_BOX(p_bar), probe_btn, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(p_bar), save_prov_btn, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(p_bar), s.reset_name, TRUE, TRUE, 0);
  gtk_box_pack_start(GTK_BOX(p_bar), rst_btn, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(t_pv), ui::make_toolbar(p_bar, nullptr), FALSE, FALSE, 0);

  GtkWidget *cards_sw = gtk_scrolled_window_new(nullptr, nullptr);
  gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(cards_sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
  gtk_widget_set_size_request(cards_sw, -1, 180);
  s.prov_cards = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
  gtk_container_add(GTK_CONTAINER(cards_sw), s.prov_cards);
  gtk_box_pack_start(GTK_BOX(t_pv), cards_sw, TRUE, TRUE, 0);

  GtkWidget *pv_sw = make_readonly_text_view(130);
  s.prov_view = gtk_bin_get_child(GTK_BIN(pv_sw));
  gtk_box_pack_start(GTK_BOX(t_pv), pv_sw, FALSE, TRUE, 0);
  GtkWidget *add_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
  s.prov_name = ui::make_input("name");
  s.prov_prefix = ui::make_input("prefix");
  s.prov_url = ui::make_input("http://127.0.0.1:11434/v1", nullptr, true);
  s.prov_key = ui::make_input("api key");
  GtkWidget *add_btn = ui::make_button("Add", true);
  g_signal_connect(add_btn, "clicked", G_CALLBACK(on_add_provider), &s);
  gtk_box_pack_start(GTK_BOX(add_row), s.prov_name, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(add_row), s.prov_prefix, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(add_row), s.prov_url, TRUE, TRUE, 0);
  gtk_box_pack_start(GTK_BOX(add_row), s.prov_key, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(add_row), add_btn, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(t_pv), add_row, FALSE, FALSE, 0);
  gtk_notebook_append_page(GTK_NOTEBOOK(s.notebook), t_pv,
                           gtk_label_new(nflow_studio_cli::studio_tab_meta(1).gtk_label));

  /* Tab 3: Traces & nbase */
  GtkWidget *t_tr = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
  gtk_container_set_border_width(GTK_CONTAINER(t_tr), 14);
  GtkWidget *qrow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
  s.trace_query = ui::make_search_input("Search traces or recall agent memory on nbase...");
  g_signal_connect(s.trace_query, "changed", G_CALLBACK(on_trace_query_changed), &s);
  g_signal_connect(s.trace_query, "activate", G_CALLBACK(on_search_traces_nbase), &s);
  GtkWidget *qbtn = ui::make_button("Search nbase", true);
  g_signal_connect(qbtn, "clicked", G_CALLBACK(on_search_traces_nbase), &s);
  GtkWidget *mem_btn = ui::make_button("Recall Memory", false);
  g_signal_connect(mem_btn, "clicked", G_CALLBACK(on_recall_memory_nbase), &s);
  GtkWidget *nb_btn = ui::make_button("nbase Status", false);
  g_signal_connect(nb_btn, "clicked", G_CALLBACK(on_nbase_status), &s);
  GtkWidget *tr_exp = ui::make_button("Export JSONL", false);
  g_signal_connect(tr_exp, "clicked", G_CALLBACK(on_export_traces_nbase), &s);
  GtkWidget *tr_save = ui::make_button("Save JSONL", false);
  g_signal_connect(tr_save, "clicked", G_CALLBACK(on_save_traces_nbase), &s);
  GtkWidget *tr_clr = ui::make_danger_button("Clear Traces");
  g_signal_connect(tr_clr, "clicked", G_CALLBACK(on_clear_traces), &s);
  gtk_box_pack_start(GTK_BOX(qrow), s.trace_query, TRUE, TRUE, 0);
  gtk_box_pack_start(GTK_BOX(qrow), qbtn, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(qrow), mem_btn, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(qrow), nb_btn, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(qrow), tr_exp, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(qrow), tr_save, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(qrow), tr_clr, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(t_tr), qrow, FALSE, FALSE, 0);
  GtkWidget *f_left = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
  GtkWidget *flbl = gtk_label_new("Trace Filter:");
  ui::add_class(flbl, "nb-muted");
  size_t n_flt = 0U;
  const char *const *flt_opts = nflow_studio_cli::trace_filter_options(&n_flt);
  s.trace_filter = ui::make_select(flt_opts, n_flt, 0);
  g_signal_connect(s.trace_filter, "changed", G_CALLBACK(on_filter_traces), &s);
  GtkWidget *fbtn = ui::make_button("Filter Local", false);
  g_signal_connect(fbtn, "clicked", G_CALLBACK(on_filter_traces), &s);
  s.trace_match_lbl = gtk_label_new("0 / 0 traces");
  ui::add_class(s.trace_match_lbl, "nb-muted");
  gtk_box_pack_start(GTK_BOX(f_left), flbl, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(f_left), s.trace_filter, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(f_left), fbtn, FALSE, FALSE, 0);
  const char *const chip_labels[4] = {
      nflow_studio_cli::trace_filter_chip_short_label(0),
      nflow_studio_cli::trace_filter_chip_short_label(1),
      nflow_studio_cli::trace_filter_chip_short_label(2),
      nflow_studio_cli::trace_filter_chip_short_label(3)};
  GtkWidget *chip_group = ui::make_chip_group(chip_labels, 4U, 0U, &s.trace_chips);
  for (size_t ci = 0U; ci < s.trace_chips.size(); ci++) {
    g_signal_connect(s.trace_chips[ci], "clicked", G_CALLBACK(on_trace_chip_clicked), &s);
  }
  sync_trace_filter_chips(s, 0, nullptr);
  gtk_box_pack_start(GTK_BOX(t_tr), ui::make_toolbar(f_left, s.trace_match_lbl), FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(t_tr), chip_group, FALSE, FALSE, 0);
  GtkWidget *tr_sw = make_readonly_text_view(340);
  s.trace_view = gtk_bin_get_child(GTK_BIN(tr_sw));
  gtk_box_pack_start(GTK_BOX(t_tr), tr_sw, TRUE, TRUE, 0);
  s.trace_pg_slot = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
  ui::set_pagination(
      s.trace_pg_slot,
      "Page 0 of 0  (0 traces)",
      false,
      false,
      G_CALLBACK(on_traces_prev),
      G_CALLBACK(on_traces_next),
      &s);
  gtk_box_pack_start(GTK_BOX(t_tr), s.trace_pg_slot, FALSE, FALSE, 0);
  gtk_notebook_append_page(GTK_NOTEBOOK(s.notebook), t_tr,
                           gtk_label_new(nflow_studio_cli::studio_tab_meta(2).gtk_label));

  /* Tab 4: Prompts & Evals */
  GtkWidget *t_pe = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
  gtk_container_set_border_width(GTK_CONTAINER(t_pe), 14);
  GtkWidget *pr_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
  s.prompt_name = ui::make_input("prompt name");
  s.prompt_sys = ui::make_input("system prompt");
  GtkWidget *ps_btn = ui::make_button("Save Prompt", false);
  g_signal_connect(ps_btn, "clicked", G_CALLBACK(on_save_prompt), &s);
  GtkWidget *pd_btn = ui::make_danger_button("Del Prompt");
  g_signal_connect(pd_btn, "clicked", G_CALLBACK(on_delete_prompt), &s);
  GtkWidget *be_btn = ui::make_button("Batch Suite", false);
  g_signal_connect(be_btn, "clicked", G_CALLBACK(on_batch_eval), &s);
  gtk_box_pack_start(GTK_BOX(pr_row), s.prompt_name, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(pr_row), s.prompt_sys, TRUE, TRUE, 0);
  gtk_box_pack_start(GTK_BOX(pr_row), ps_btn, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(pr_row), pd_btn, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(pr_row), be_btn, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(t_pe), pr_row, FALSE, FALSE, 0);
  GtkWidget *pv2_sw = make_readonly_text_view(140);
  s.prompt_view = gtk_bin_get_child(GTK_BIN(pv2_sw));
  gtk_box_pack_start(GTK_BOX(t_pe), pv2_sw, TRUE, TRUE, 0);
  GtkWidget *ev_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
  s.eval_model = ui::make_input("model A");
  s.eval_model_b = ui::make_input("model B (compare)");
  s.eval_input = ui::make_input("eval input");
  s.eval_expect = ui::make_input("expected contains");
  GtkWidget *chat_btn = ui::make_button("Test Chat", true);
  g_signal_connect(chat_btn, "clicked", G_CALLBACK(on_test_chat), &s);
  GtkWidget *ev_btn = ui::make_button("Run Eval", false);
  g_signal_connect(ev_btn, "clicked", G_CALLBACK(on_run_eval), &s);
  GtkWidget *cmp_btn = ui::make_button("Compare A/B", false);
  g_signal_connect(cmp_btn, "clicked", G_CALLBACK(on_compare_eval), &s);
  gtk_box_pack_start(GTK_BOX(ev_row), s.eval_model, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(ev_row), s.eval_model_b, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(ev_row), s.eval_input, TRUE, TRUE, 0);
  gtk_box_pack_start(GTK_BOX(ev_row), s.eval_expect, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(ev_row), chat_btn, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(ev_row), ev_btn, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(ev_row), cmp_btn, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(t_pe), ev_row, FALSE, FALSE, 0);
  GtkWidget *ev_sw = make_readonly_text_view(140);
  s.eval_out = gtk_bin_get_child(GTK_BIN(ev_sw));
  gtk_box_pack_start(GTK_BOX(t_pe), ev_sw, TRUE, TRUE, 0);
  gtk_notebook_append_page(GTK_NOTEBOOK(s.notebook), t_pe,
                           gtk_label_new(nflow_studio_cli::studio_tab_meta(3).gtk_label));

  /* Tab 5: Configuration */
  GtkWidget *t_cf = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
  gtk_container_set_border_width(GTK_CONTAINER(t_cf), 14);
  s.cfg_url = ui::make_input(nullptr, s.url.c_str(), true);
  GtkWidget *cfg_ex_row = ui::make_switch("Enable Exact In-Memory Cache", true, &s.cfg_exact);
  GtkWidget *cfg_sm_row = ui::make_switch("Enable Semantic Cache (nbase)", true, &s.cfg_semantic);
  GtkWidget *cfg_sw_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 18);
  gtk_box_pack_start(GTK_BOX(cfg_sw_row), cfg_ex_row, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(cfg_sw_row), cfg_sm_row, FALSE, FALSE, 0);
  s.cfg_cache_tag_slot = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
  {
    const auto tag = nflow_studio_cli::format_cache_mode_tag(true, true);
    ui::set_tag(s.cfg_cache_tag_slot, tag.label, tag.tone);
  }
  gtk_box_pack_end(GTK_BOX(cfg_sw_row), s.cfg_cache_tag_slot, FALSE, FALSE, 0);
  auto sync_cache_tag = +[](GObject *, GParamSpec *, gpointer data) {
    auto *st = static_cast<State *>(data);
    if (!st || !st->cfg_cache_tag_slot) return;
    const auto tag = nflow_studio_cli::format_cache_mode_tag(
        st->cfg_exact && ui::get_switch_active(st->cfg_exact),
        st->cfg_semantic && ui::get_switch_active(st->cfg_semantic));
    ui::set_tag(st->cfg_cache_tag_slot, tag.label, tag.tone);
    update_overview_timeline(*st);
  };
#ifdef NFLOW_HAS_NUI
  g_signal_connect(s.cfg_exact, "notify::active", G_CALLBACK(sync_cache_tag), &s);
  g_signal_connect(s.cfg_semantic, "notify::active", G_CALLBACK(sync_cache_tag), &s);
#else
  auto sync_cache_tag_toggle = +[](GtkToggleButton *, gpointer data) {
    auto *st = static_cast<State *>(data);
    if (!st || !st->cfg_cache_tag_slot) return;
    const auto tag = nflow_studio_cli::format_cache_mode_tag(
        st->cfg_exact && ui::get_switch_active(st->cfg_exact),
        st->cfg_semantic && ui::get_switch_active(st->cfg_semantic));
    ui::set_tag(st->cfg_cache_tag_slot, tag.label, tag.tone);
    update_overview_timeline(*st);
  };
  (void)sync_cache_tag;
  g_signal_connect(s.cfg_exact, "toggled", G_CALLBACK(sync_cache_tag_toggle), &s);
  g_signal_connect(s.cfg_semantic, "toggled", G_CALLBACK(sync_cache_tag_toggle), &s);
#endif
  s.cfg_thresh = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 0.5, 0.99, 0.01);
  gtk_range_set_value(GTK_RANGE(s.cfg_thresh), 0.92);
  s.cfg_rate_limit = ui::make_input(nullptr, "0", true);
  s.cfg_timeout_ms = ui::make_input(nullptr, "30000", true);
  s.cfg_budget_usd = ui::make_input(nullptr, "0.00", true);
  GtkWidget *cf_grid = gtk_grid_new();
  gtk_grid_set_column_spacing(GTK_GRID(cf_grid), 8);
  gtk_grid_set_row_spacing(GTK_GRID(cf_grid), 6);
  gtk_grid_set_column_homogeneous(GTK_GRID(cf_grid), TRUE);
  GtkWidget *l_rps = gtk_label_new("Rate Limit (req/s, 0 = unlimited):");
  gtk_widget_set_halign(l_rps, GTK_ALIGN_START);
  GtkWidget *l_tmo = gtk_label_new("Upstream Timeout (ms):");
  gtk_widget_set_halign(l_tmo, GTK_ALIGN_START);
  GtkWidget *l_bdg = gtk_label_new("Daily Budget Cap (USD, 0 = unlimited):");
  gtk_widget_set_halign(l_bdg, GTK_ALIGN_START);
  gtk_grid_attach(GTK_GRID(cf_grid), l_rps, 0, 0, 1, 1);
  gtk_grid_attach(GTK_GRID(cf_grid), l_tmo, 1, 0, 1, 1);
  gtk_grid_attach(GTK_GRID(cf_grid), l_bdg, 2, 0, 1, 1);
  gtk_grid_attach(GTK_GRID(cf_grid), s.cfg_rate_limit, 0, 1, 1, 1);
  gtk_grid_attach(GTK_GRID(cf_grid), s.cfg_timeout_ms, 1, 1, 1, 1);
  gtk_grid_attach(GTK_GRID(cf_grid), s.cfg_budget_usd, 2, 1, 1, 1);
  GtkWidget *cf_btns = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
  GtkWidget *ap_btn = ui::make_button("Apply Config", true);
  g_signal_connect(ap_btn, "clicked", G_CALLBACK(on_apply_cfg), &s);
  const std::string init_mcp_snippet = nflow_studio_cli::build_mcp_config_snippet(s.url);
  GtkWidget *mcp_btn = ui::make_copy_button(init_mcp_snippet.c_str(), "Copy MCP Config", "Copied!");
  s.cfg_mcp_copy_btn = mcp_btn;
  g_signal_connect(mcp_btn, "clicked", G_CALLBACK(on_copy_mcp_cfg), &s);
  GtkWidget *mcp_block = ui::make_code_block(
      "MCP Client Config (.mcp.json)",
      init_mcp_snippet.c_str(),
      mcp_btn,
      &s.cfg_mcp_tv);
  const auto mcp_callout = nflow_studio_cli::format_mcp_callout(s.url);
  GtkWidget *mcp_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
  gtk_box_pack_start(
      GTK_BOX(mcp_box),
      ui::make_callout(mcp_callout.title, mcp_callout.body, mcp_callout.tone),
      FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(mcp_box), mcp_block, FALSE, FALSE, 0);
  GtkWidget *mcp_acc = ui::make_accordion(
      nflow_studio_cli::format_mcp_accordion_copy(true).gtk_title,
      mcp_box,
      true);
  g_signal_connect(
      mcp_acc,
      "notify::expanded",
      G_CALLBACK(+[](GObject *obj, GParamSpec *, gpointer data) {
        auto *st = static_cast<State *>(data);
        if (!st || !obj) return;
        const bool exp = gtk_expander_get_expanded(GTK_EXPANDER(obj)) != FALSE;
        st->set_status(exp ? "Expanded .mcp.json client configuration."
                           : "Collapsed .mcp.json client configuration.",
                       "neutral");
      }),
      &s);
  gtk_box_pack_start(GTK_BOX(cf_btns), ap_btn, TRUE, TRUE, 0);
  gtk_box_pack_start(GTK_BOX(t_cf), gtk_label_new("nflowd Gateway URL:"), FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(t_cf), s.cfg_url, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(t_cf), cfg_sw_row, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(t_cf), gtk_label_new("Semantic Similarity Threshold:"), FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(t_cf), s.cfg_thresh, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(t_cf), cf_grid, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(t_cf), cf_btns, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(t_cf),
                     ui::make_divider(nflow_studio_cli::studio_section_copy().mcp_divider),
                     FALSE, FALSE, 2);
  gtk_box_pack_start(GTK_BOX(t_cf), mcp_acc, FALSE, FALSE, 2);
  gtk_notebook_append_page(GTK_NOTEBOOK(s.notebook), t_cf,
                           gtk_label_new(nflow_studio_cli::studio_tab_meta(4).gtk_label));

  /* Footer status toast (matches nbase & nhub Studio) */
  GtkWidget *ftr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
  ui::add_class(ftr, "nb-footer");
  s.status_toast_slot = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
  s.set_status("Ready.", "neutral");
  GtkWidget *ftr_dev = gtk_label_new(NFLOW_COMPANY_NAME "  |  " NFLOW_LICENSE_NAME);
  gtk_widget_set_halign(ftr_dev, GTK_ALIGN_END);
  gtk_box_pack_start(GTK_BOX(ftr), s.status_toast_slot, TRUE, TRUE, 0);
  gtk_box_pack_end(GTK_BOX(ftr), ftr_dev, FALSE, FALSE, 0);
  gtk_box_pack_end(GTK_BOX(s.root_box), ftr, FALSE, FALSE, 0);

  gtk_widget_destroy(splash);
  gtk_widget_show_all(s.window);
  g_idle_add([](gpointer data) -> gboolean {
    refresh_all(*static_cast<State *>(data));
    return G_SOURCE_REMOVE;
  }, &s);
  g_timeout_add_seconds(10, on_auto_refresh, &s);
  gtk_main();
  return 0;
}

}  // namespace linux_studio

int main(int argc, char **argv) {
  return linux_studio::run_studio(argc, argv);
}

#endif
#endif
