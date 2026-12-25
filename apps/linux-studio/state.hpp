#ifndef NFLOW_LINUX_STUDIO_STATE_HPP
#define NFLOW_LINUX_STUDIO_STATE_HPP

#ifndef _WIN32

#include <gtk/gtk.h>
#include <cstdio>
#include <cstring>
#include <string>

#include "nflow.h"
extern "C" {
#include "http.h"
#include "json.h"
}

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
  GtkWidget *status_label = nullptr;
  GtkWidget *conn_badge = nullptr;

  /* Overview widgets */
  GtkWidget *kpi_reqs = nullptr;
  GtkWidget *kpi_hit = nullptr;
  GtkWidget *kpi_lat = nullptr;
  GtkWidget *kpi_spend = nullptr;
  GtkWidget *ov_detail = nullptr;

  /* Providers widgets */
  GtkWidget *prov_view = nullptr;
  GtkWidget *prov_name = nullptr;
  GtkWidget *prov_prefix = nullptr;
  GtkWidget *prov_url = nullptr;
  GtkWidget *prov_key = nullptr;
  GtkWidget *reset_name = nullptr;

  /* Traces widgets */
  GtkWidget *trace_query = nullptr;
  GtkWidget *trace_view = nullptr;

  /* Prompts & Evals widgets */
  GtkWidget *prompt_name = nullptr;
  GtkWidget *prompt_sys = nullptr;
  GtkWidget *prompt_view = nullptr;
  GtkWidget *eval_model = nullptr;
  GtkWidget *eval_input = nullptr;
  GtkWidget *eval_expect = nullptr;
  GtkWidget *eval_out = nullptr;

  /* Config widgets */
  GtkWidget *cfg_url = nullptr;
  GtkWidget *cfg_exact = nullptr;
  GtkWidget *cfg_semantic = nullptr;
  GtkWidget *cfg_thresh = nullptr;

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

  void set_status(const std::string &msg) {
    if (status_label) gtk_label_set_text(GTK_LABEL(status_label), msg.c_str());
  }

  void apply_url(const std::string &new_url) {
    char h[128] = "127.0.0.1";
    uint16_t p = 8787;
    if (nflow_parse_http_url(new_url.c_str(), h, sizeof(h), &p, nullptr, 0)) {
      url = new_url;
      host = h;
      port = p;
    }
  }
};

inline void set_text_view(GtkWidget *tv, const std::string &text) {
  if (!tv) return;
  GtkTextBuffer *buf = gtk_text_view_get_buffer(GTK_TEXT_VIEW(tv));
  gtk_text_buffer_set_text(buf, text.c_str(), -1);
}

inline GtkWidget *make_readonly_text_view(int min_h = 180) {
  GtkWidget *sw = gtk_scrolled_window_new(nullptr, nullptr);
  gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_AUTOMATIC, GTK_POLICY_AUTOMATIC);
  gtk_widget_set_size_request(sw, -1, min_h);
  GtkWidget *tv = gtk_text_view_new();
  gtk_text_view_set_editable(GTK_TEXT_VIEW(tv), FALSE);
  gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(tv), GTK_WRAP_WORD_CHAR);
  gtk_container_add(GTK_CONTAINER(sw), tv);
  return sw;
}

}  // namespace linux_studio

#endif
#endif
