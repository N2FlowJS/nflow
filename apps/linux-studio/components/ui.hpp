#ifndef NBASE_LINUX_STUDIO_COMPONENTS_UI_HPP
#define NBASE_LINUX_STUDIO_COMPONENTS_UI_HPP

#ifndef _WIN32

#include <gtk/gtk.h>
#include <fontconfig/fontconfig.h>
#include <unistd.h>

#ifdef NFLOW_HAS_NUI
#include "nui_gtk3.hpp"
#endif

#include <cstdlib>
#include <string>
#include <vector>

namespace linux_studio::ui {

inline void register_bundled_fonts() {
  static bool loaded = false;
  if (loaded) return;
  loaded = true;
#ifdef NFLOW_HAS_NUI
  nui::gtk3::register_disk_fonts("nflow");
  return;
#else
  FcConfig *cfg = FcConfigGetCurrent();
  if (!cfg) return;

  std::vector<std::string> dirs = {
      "assets/fonts",
      "studio/fonts",
      "/usr/share/nflow/fonts",
      "/usr/local/share/nflow/fonts",
      "/usr/share/nbase/fonts",
      "/usr/local/share/nbase/fonts",
  };
  char exe[1024] = {0};
  ssize_t n = readlink("/proc/self/exe", exe, sizeof(exe) - 1U);
  if (n > 0) {
    exe[n] = '\0';
    std::string exepath(exe);
    size_t slash = exepath.find_last_of('/');
    if (slash != std::string::npos) {
      std::string exedir = exepath.substr(0, slash);
      dirs.push_back(exedir + "/fonts");
      dirs.push_back(exedir + "/../share/nflow/fonts");
      dirs.push_back(exedir + "/../share/nbase/fonts");
      dirs.push_back(exedir + "/../../assets/fonts");
    }
  }
  const char *files[2] = {"Prompt-Regular.ttf", "Prompt-Bold.ttf"};
  for (const auto &d : dirs) {
    for (const char *f : files) {
      std::string full = d + "/" + f;
      if (access(full.c_str(), R_OK) == 0) {
        FcConfigAppFontAddFile(cfg, reinterpret_cast<const FcChar8 *>(full.c_str()));
      }
    }
  }
#endif
}

inline void apply_theme_css() {
#ifdef NFLOW_HAS_NUI
  nui::gtk3::apply_studio_theme("nflow");
#else
  register_bundled_fonts();
#endif
  static const char *CSS =
      "window { background: #f3f5f8; font-family: 'Prompt', 'DejaVu Sans', sans-serif; color: #1e293b; }"
      "notebook, notebook > stack { background: #f3f5f8; color: #1e293b; }"
      "notebook > header { background: #ffffff; border-bottom: 1px solid #d5dce6; padding: 4px 12px 0 12px; }"
      "notebook > header tab { background: transparent; color: #475569; padding: 8px 14px; border: none; border-bottom: 2px solid transparent; font-weight: 600; }"
      "notebook > header tab:checked { color: #0b3c78; border-bottom: 2px solid #0b3c78; }"
      "button { background: #ffffff; background-image: none; border: 1px solid #cbd5e1; border-radius: 4px; color: #1e293b; padding: 5px 12px; font-weight: 600; box-shadow: none; }"
      "button:hover { background: #f1f5f9; }"
      "button label { color: #1e293b; }"
      "checkbutton label, scale value { color: #1e293b; }"
      "entry, textview, textview text { background: #ffffff; color: #0f172a; border: 1px solid #cbd5e1; border-radius: 4px; }"
      ".nb-stripe-navy { background: #0b3c78; min-height: 4px; }"
      ".nb-stripe-red { background: #dc2626; min-height: 4px; }"
      ".nb-header { background: #ffffff; border-bottom: 1px solid #d5dce6; padding: 10px 20px; }"
      ".nb-title { color: #0b3c78; font-size: 18px; font-weight: 700; }"
      ".nb-sub { color: #64748b; font-size: 11px; font-family: monospace; }"
      ".nb-page-title { color: #0b3c78; font-size: 17px; font-weight: 700; }"
      ".nb-page-sub { color: #64748b; font-size: 12px; }"
      ".nb-badge { background: #ecfdf5; border: 1px solid #6ee7b7; border-radius: 4px; color: #047857; font-size: 11px; font-weight: 700; padding: 4px 10px; }"
      ".nf-prov-card { background: #ffffff; border: 1px solid #d5dce6; border-left: 4px solid #0b3c78; border-radius: 4px; padding: 10px 14px; margin: 3px 0; }"
      ".nf-prov-open { border-left-color: #dc2626; }"
      ".nf-prov-name { color: #0b3c78; font-size: 13px; font-weight: 700; }"
      ".nf-pill-default { background: #e0f2fe; border: 1px solid #bae6fd; border-radius: 4px; color: #0369a1; font-size: 10px; font-weight: 700; padding: 1px 6px; }"
      ".nf-pill-closed { background: #ecfdf5; border: 1px solid #6ee7b7; border-radius: 4px; color: #047857; font-size: 10px; font-weight: 700; padding: 2px 8px; }"
      ".nf-pill-open { background: #fef2f2; border: 1px solid #fca5a5; border-radius: 4px; color: #b91c1c; font-size: 10px; font-weight: 700; padding: 2px 8px; }"
      ".nf-btn-danger { background: #fef2f2; background-image: none; border: 1px solid #fca5a5; border-radius: 4px; color: #b91c1c; padding: 3px 9px; font-size: 11px; font-weight: 600; }"
      ".nf-btn-danger label { color: #b91c1c; }"
      ".nb-tabbar { background: #ffffff; border-bottom: 1px solid #d5dce6; padding: 6px 20px; }"
      ".nb-tab { background: #ffffff; border: 1px solid #d5dce6; border-radius: 4px; color: #334155; padding: 5px 14px; font-size: 12px; font-weight: 600; }"
      ".nb-tab-active { background: #0b3c78; border: 1px solid #0b3c78; border-radius: 4px; color: #ffffff; padding: 5px 14px; font-size: 12px; font-weight: 700; }"
      ".nb-btn-primary { background: #0b3c78; background-image: none; border: 1px solid #0b3c78; border-radius: 4px; color: #ffffff; padding: 5px 12px; font-size: 12px; font-weight: 700; }"
      ".nb-btn-primary label { color: #ffffff; }"
      ".nb-btn { background: #ffffff; background-image: none; border: 1px solid #cbd5e1; border-radius: 4px; color: #1e293b; padding: 5px 10px; font-size: 12px; font-weight: 600; }"
      ".nb-card { background: #ffffff; border: 1px solid #d5dce6; border-left: 4px solid #0b3c78; border-radius: 4px; padding: 14px 16px; }"
      ".nb-card-title { color: #1e293b; font-size: 11px; font-weight: 700; }"
      ".nb-result-card { background: #f8fafc; border: 1px solid #e2e8f0; border-radius: 4px; padding: 8px 10px; margin: 3px 0; }"
      ".nb-result-id { color: #0b3c78; font-family: monospace; font-size: 13px; font-weight: 700; }"
      ".nb-score-badge { background: #e0f2fe; border: 1px solid #bae6fd; border-radius: 4px; color: #0b3c78; font-family: monospace; font-size: 11px; font-weight: 700; padding: 2px 8px; }"
      ".nb-result-text { color: #1e293b; font-size: 12px; }"
      ".nb-result-meta { color: #64748b; font-size: 11px; font-family: monospace; }"
      ".nb-footer { background: #ffffff; border-top: 1px solid #d5dce6; padding: 6px 20px; color: #475569; font-size: 11px; }"
      ".nb-mono { font-family: monospace; font-size: 12px; }"
      ".nb-kv-label, .nb-muted { color: #64748b; font-size: 11px; }"
      ".nb-kv-val { color: #0f172a; font-family: monospace; font-size: 12px; font-weight: 700; }"
      ".nb-stat-card { background: #ffffff; border: 1px solid #d5dce6; border-left: 4px solid #0b3c78; border-radius: 4px; padding: 10px 14px; }"
      ".nb-stat-label { color: #64748b; font-size: 10px; font-weight: 700; }"
      ".nb-stat-val { color: #0f172a; font-family: monospace; font-size: 20px; font-weight: 700; }"
      ".nb-stat-sub { color: #64748b; font-size: 10px; }"
      ".nb-lat-box { background: #f8fafc; border: 1px solid #e2e8f0; border-radius: 4px; padding: 8px 10px; }"
      "progressbar trough { min-height: 8px; border-radius: 4px; background: #e2e8f0; }"
      "progressbar progress { min-height: 8px; border-radius: 4px; background: #0b3c78; }"
      "window.nb-dark { background: #0b1120; color: #e2e8f0; }"
      "window.nb-dark notebook, window.nb-dark notebook > stack { background: #0b1120; color: #e2e8f0; border-color: #1e293b; }"
      "window.nb-dark notebook > header { background: #111827; border-bottom: 1px solid #1e293b; }"
      "window.nb-dark notebook > header tab { background: transparent; color: #94a3b8; border-bottom: 2px solid transparent; }"
      "window.nb-dark notebook > header tab:checked { color: #7dd3fc; border-bottom: 2px solid #38bdf8; }"
      "window.nb-dark label, window.nb-dark checkbutton label, window.nb-dark scale value { color: #e2e8f0; }"
      "window.nb-dark button { background: #1e293b; background-image: none; border: 1px solid #334155; color: #e2e8f0; box-shadow: none; }"
      "window.nb-dark button:hover { background: #334155; }"
      "window.nb-dark button label { color: #f1f5f9; }"
      "window.nb-dark scrolledwindow, window.nb-dark viewport { background: #0f172a; border-color: #1e293b; }"
      "window.nb-dark .nb-stat-card { background: #111827; border-color: #1e293b; border-left-color: #38bdf8; }"
      "window.nb-dark .nb-stat-val { color: #f1f5f9; }"
      "window.nb-dark .nb-stat-label, window.nb-dark .nb-stat-sub, window.nb-dark .nb-muted { color: #94a3b8; }"
      "window.nb-dark .nb-lat-box { background: #0f172a; border-color: #1e293b; }"
      "window.nb-dark progressbar trough { background: #1e293b; }"
      "window.nb-dark progressbar progress { background: #38bdf8; }"
      "window.nb-dark .nb-header, window.nb-dark .nb-tabbar, window.nb-dark .nb-footer { background: #111827; border-color: #1e293b; color: #cbd5e1; }"
      "window.nb-dark .nb-title, window.nb-dark .nb-page-title, window.nb-dark .nb-result-id { color: #7dd3fc; }"
      "window.nb-dark .nb-sub, window.nb-dark .nb-page-sub, window.nb-dark .nb-result-meta, window.nb-dark .nb-kv-label { color: #94a3b8; }"
      "window.nb-dark .nb-card { background: #111827; border-color: #1e293b; border-left-color: #38bdf8; }"
      "window.nb-dark .nb-card-title, window.nb-dark .nb-result-text, window.nb-dark .nb-kv-val { color: #f1f5f9; }"
      "window.nb-dark .nb-result-card { background: #0f172a; border-color: #1e293b; }"
      "window.nb-dark .nb-score-badge { background: #0c4a6e; border-color: #0369a1; color: #e0f2fe; }"
      "window.nb-dark .nb-tab, window.nb-dark .nb-btn { background: #1e293b; background-image: none; border-color: #334155; color: #e2e8f0; }"
      "window.nb-dark .nb-btn-primary { background: #0369a1; background-image: none; border-color: #0369a1; color: #ffffff; }"
      "window.nb-dark .nb-btn-primary label { color: #ffffff; }"
      "window.nb-dark .nb-badge { background: #064e3b; border-color: #059669; color: #6ee7b7; }"
      "window.nb-dark .nf-prov-card { background: #111827; border-color: #1e293b; border-left-color: #38bdf8; }"
      "window.nb-dark .nf-prov-open { border-left-color: #ef4444; }"
      "window.nb-dark .nf-prov-name { color: #7dd3fc; }"
      "window.nb-dark .nf-pill-default { background: #0c4a6e; border-color: #0369a1; color: #e0f2fe; }"
      "window.nb-dark .nf-pill-closed { background: #064e3b; border-color: #059669; color: #6ee7b7; }"
      "window.nb-dark .nf-pill-open { background: #450a0a; border-color: #dc2626; color: #fca5a5; }"
      "window.nb-dark .nf-btn-danger { background: #450a0a; background-image: none; border-color: #dc2626; color: #fca5a5; }"
      "window.nb-dark .nf-btn-danger label { color: #fca5a5; }"
      "window.nb-dark entry, window.nb-dark textview, window.nb-dark textview text { background: #0f172a; color: #f1f5f9; border-color: #334155; }";

  GtkCssProvider *provider = gtk_css_provider_new();
  gtk_css_provider_load_from_data(provider, CSS, -1, nullptr);
  GdkScreen *screen = gdk_screen_get_default();
  if (screen) {
    gtk_style_context_add_provider_for_screen(
        screen, GTK_STYLE_PROVIDER(provider), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
  }
  g_object_unref(provider);
}

inline void add_class(GtkWidget *w, const char *cls) {
  if (w && cls) {
    gtk_style_context_add_class(gtk_widget_get_style_context(w), cls);
  }
}

inline void set_dark_mode(GtkWidget *window, bool dark) {
  if (!window) return;
#ifdef NFLOW_HAS_NUI
  nui::gtk3::set_dark_mode(window, dark);
#endif
  GtkStyleContext *ctx = gtk_widget_get_style_context(window);
  if (dark) {
    gtk_style_context_add_class(ctx, "nb-dark");
  } else {
    gtk_style_context_remove_class(ctx, "nb-dark");
  }
}

inline GtkWidget *make_stripe() {
#ifdef NFLOW_HAS_NUI
  return nui::gtk3::make_stripe();
#else
  GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
  GtkWidget *s1 = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
  GtkWidget *s2 = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
  add_class(s1, "nb-stripe-navy");
  add_class(s2, "nb-stripe-red");
  gtk_widget_set_size_request(s2, 200, 4);
  gtk_box_pack_start(GTK_BOX(row), s1, TRUE, TRUE, 0);
  gtk_box_pack_end(GTK_BOX(row), s2, FALSE, FALSE, 0);
  return row;
#endif
}

inline void clear_container(GtkWidget *box) {
  if (!box) return;
  GList *children = gtk_container_get_children(GTK_CONTAINER(box));
  for (GList *it = children; it != nullptr; it = it->next) {
    gtk_widget_destroy(GTK_WIDGET(it->data));
  }
  g_list_free(children);
}

#ifdef NFLOW_HAS_NUI
inline nui_tone_t to_nui_tone(const char *tone) {
  if (!tone) return NUI_TONE_NEUTRAL;
  if (std::strcmp(tone, "ok") == 0) return NUI_TONE_OK;
  if (std::strcmp(tone, "err") == 0) return NUI_TONE_ERR;
  if (std::strcmp(tone, "warn") == 0) return NUI_TONE_WARN;
  return NUI_TONE_NEUTRAL;
}
#endif

inline GtkWidget *make_badge_tone(const char *text, const char *tone = "neutral") {
#ifdef NFLOW_HAS_NUI
  return nui::gtk3::make_badge_tone(text, to_nui_tone(tone));
#else
  (void)tone;
  GtkWidget *lbl = gtk_label_new(text ? text : "");
  add_class(lbl, "nb-badge");
  return lbl;
#endif
}

inline void set_badge(GtkWidget *slot, const char *text, const char *tone = "neutral") {
  if (!slot) return;
  clear_container(slot);
  GtkWidget *badge = make_badge_tone(text, tone);
  gtk_widget_set_valign(badge, GTK_ALIGN_CENTER);
  gtk_box_pack_start(GTK_BOX(slot), badge, FALSE, FALSE, 0);
  gtk_widget_show_all(slot);
}

inline void set_toast(GtkWidget *slot, const char *msg, const char *tone = "neutral") {
  if (!slot) return;
  clear_container(slot);
#ifdef NFLOW_HAS_NUI
  GtkWidget *toast = nui::gtk3::make_toast(msg ? msg : "", to_nui_tone(tone));
#else
  (void)tone;
  GtkWidget *toast = gtk_label_new(msg ? msg : "");
  gtk_widget_set_halign(toast, GTK_ALIGN_START);
#endif
  gtk_box_pack_start(GTK_BOX(slot), toast, TRUE, TRUE, 0);
  gtk_widget_show_all(slot);
}

inline void set_alert(
    GtkWidget *slot,
    const char *title,
    const char *description,
    const char *tone = "neutral") {
  if (!slot) return;
  clear_container(slot);
#ifdef NFLOW_HAS_NUI
  GtkWidget *alert = nui::gtk3::make_alert(
      title ? title : "", description ? description : "", to_nui_tone(tone));
#else
  (void)tone;
  GtkWidget *alert = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
  add_class(alert, "nb-card");
  GtkWidget *t_lbl = gtk_label_new(title ? title : "");
  gtk_widget_set_halign(t_lbl, GTK_ALIGN_START);
  add_class(t_lbl, "nb-card-title");
  gtk_box_pack_start(GTK_BOX(alert), t_lbl, FALSE, FALSE, 0);
  if (description && description[0] != '\0') {
    GtkWidget *d_lbl = gtk_label_new(description);
    gtk_widget_set_halign(d_lbl, GTK_ALIGN_START);
    gtk_label_set_line_wrap(GTK_LABEL(d_lbl), TRUE);
    add_class(d_lbl, "nb-muted");
    gtk_box_pack_start(GTK_BOX(alert), d_lbl, FALSE, FALSE, 0);
  }
#endif
  gtk_box_pack_start(GTK_BOX(slot), alert, TRUE, TRUE, 0);
  gtk_widget_show_all(slot);
}

inline GtkWidget *make_empty_state(
    const char *title,
    const char *description = nullptr,
    GtkWidget *action_widget = nullptr) {
#ifdef NFLOW_HAS_NUI
  GtkWidget *box = nui::gtk3::make_empty_state(title, description, action_widget);
  gtk_widget_show_all(box);
  return box;
#else
  GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
  add_class(box, "nb-card");
  GtkWidget *t = gtk_label_new(title ? title : "");
  gtk_widget_set_halign(t, GTK_ALIGN_CENTER);
  add_class(t, "nb-card-title");
  gtk_box_pack_start(GTK_BOX(box), t, FALSE, FALSE, 0);
  if (description && description[0] != '\0') {
    GtkWidget *d = gtk_label_new(description);
    gtk_widget_set_halign(d, GTK_ALIGN_CENTER);
    add_class(d, "nb-muted");
    gtk_box_pack_start(GTK_BOX(box), d, FALSE, FALSE, 0);
  }
  if (action_widget) {
    gtk_widget_set_halign(action_widget, GTK_ALIGN_CENTER);
    gtk_box_pack_start(GTK_BOX(box), action_widget, FALSE, FALSE, 4);
  }
  gtk_widget_show_all(box);
  return box;
#endif
}

inline GtkWidget *make_card(const char *title, GtkWidget *header_right = nullptr) {
  GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
  add_class(box, "nb-card");
#ifdef NFLOW_HAS_NUI
  add_class(box, "nui-card");
#endif
  if (title && title[0]) {
    GtkWidget *hdr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget *lbl = gtk_label_new(title);
    gtk_widget_set_halign(lbl, GTK_ALIGN_START);
    add_class(lbl, "nb-card-title");
    gtk_box_pack_start(GTK_BOX(hdr), lbl, TRUE, TRUE, 0);
    if (header_right) {
      gtk_box_pack_end(GTK_BOX(hdr), header_right, FALSE, FALSE, 0);
    }
    gtk_box_pack_start(GTK_BOX(box), hdr, FALSE, FALSE, 0);
  }
  return box;
}

inline GtkWidget *make_divider(const char *label = nullptr) {
#ifdef NFLOW_HAS_NUI
  return nui::gtk3::make_divider(label);
#else
  if (!label || label[0] == '\0') {
    return gtk_separator_new(GTK_ORIENTATION_HORIZONTAL);
  }
  GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
  GtkWidget *left = gtk_separator_new(GTK_ORIENTATION_HORIZONTAL);
  GtkWidget *lbl = gtk_label_new(label);
  add_class(lbl, "nb-muted");
  GtkWidget *right = gtk_separator_new(GTK_ORIENTATION_HORIZONTAL);
  gtk_widget_set_valign(left, GTK_ALIGN_CENTER);
  gtk_widget_set_valign(right, GTK_ALIGN_CENTER);
  gtk_box_pack_start(GTK_BOX(row), left, TRUE, TRUE, 0);
  gtk_box_pack_start(GTK_BOX(row), lbl, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(row), right, TRUE, TRUE, 0);
  return row;
#endif
}

inline GtkWidget *make_toolbar(GtkWidget *left_box = nullptr, GtkWidget *right_box = nullptr) {
#ifdef NFLOW_HAS_NUI
  return nui::gtk3::make_toolbar(left_box, right_box);
#else
  GtkWidget *bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
  add_class(bar, "nb-card");
  if (left_box) gtk_box_pack_start(GTK_BOX(bar), left_box, TRUE, TRUE, 0);
  if (right_box) gtk_box_pack_end(GTK_BOX(bar), right_box, FALSE, FALSE, 0);
  return bar;
#endif
}

inline GtkWidget *make_list_item(
    const char *title,
    const char *subtitle = nullptr,
    const char *badge_text = nullptr,
    const char *tone = "neutral",
    bool selected = false) {
#ifdef NFLOW_HAS_NUI
  return nui::gtk3::make_list_item(title, subtitle, badge_text, to_nui_tone(tone), selected);
#else
  (void)selected;
  GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
  add_class(row, "nb-card");
  GtkWidget *left = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
  GtkWidget *t = gtk_label_new(title ? title : "");
  gtk_widget_set_halign(t, GTK_ALIGN_START);
  add_class(t, "nb-title");
  gtk_box_pack_start(GTK_BOX(left), t, FALSE, FALSE, 0);
  if (subtitle && subtitle[0] != '\0') {
    GtkWidget *s = gtk_label_new(subtitle);
    gtk_widget_set_halign(s, GTK_ALIGN_START);
    add_class(s, "nb-sub");
    gtk_box_pack_start(GTK_BOX(left), s, FALSE, FALSE, 0);
  }
  gtk_box_pack_start(GTK_BOX(row), left, TRUE, TRUE, 0);
  if (badge_text && badge_text[0] != '\0') {
    GtkWidget *b = make_badge_tone(badge_text, tone);
    gtk_widget_set_valign(b, GTK_ALIGN_CENTER);
    gtk_box_pack_end(GTK_BOX(row), b, FALSE, FALSE, 0);
  }
  return row;
#endif
}

inline GtkWidget *make_button(const char *label, bool primary = false) {
#ifdef NFLOW_HAS_NUI
  GtkWidget *btn = nui::gtk3::make_button(label, primary ? NUI_BTN_PRIMARY : NUI_BTN_SECONDARY);
#else
  GtkWidget *btn = gtk_button_new_with_label(label);
#endif
  add_class(btn, primary ? "nb-btn-primary" : "nb-btn");
  return btn;
}

inline GtkWidget *make_danger_button(const char *label) {
#ifdef NFLOW_HAS_NUI
  GtkWidget *btn = nui::gtk3::make_button(label, NUI_BTN_DANGER);
#else
  GtkWidget *btn = gtk_button_new_with_label(label);
  add_class(btn, "nb-btn");
#endif
  add_class(btn, "nf-btn-danger");
  return btn;
}

inline GtkWidget *make_pagination(
    const char *info_text,
    bool can_prev,
    bool can_next,
    GtkWidget **out_prev_btn = nullptr,
    GtkWidget **out_next_btn = nullptr) {
#ifdef NFLOW_HAS_NUI
  return nui::gtk3::make_pagination(info_text, can_prev, can_next, out_prev_btn, out_next_btn);
#else
  GtkWidget *bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
  add_class(bar, "nb-card");
  GtkWidget *info = gtk_label_new(info_text ? info_text : "");
  gtk_widget_set_halign(info, GTK_ALIGN_START);
  add_class(info, "nb-muted");
  gtk_box_pack_start(GTK_BOX(bar), info, TRUE, TRUE, 0);

  GtkWidget *prev = make_button("Prev", false);
  gtk_widget_set_sensitive(prev, can_prev ? TRUE : FALSE);
  GtkWidget *next = make_button("Next", false);
  gtk_widget_set_sensitive(next, can_next ? TRUE : FALSE);
  gtk_box_pack_end(GTK_BOX(bar), next, FALSE, FALSE, 0);
  gtk_box_pack_end(GTK_BOX(bar), prev, FALSE, FALSE, 0);

  if (out_prev_btn) *out_prev_btn = prev;
  if (out_next_btn) *out_next_btn = next;
  return bar;
#endif
}

inline void set_pagination(
    GtkWidget *slot,
    const char *info_text,
    bool can_prev,
    bool can_next,
    GCallback on_prev,
    GCallback on_next,
    gpointer user_data) {
  if (!slot) return;
  clear_container(slot);
  GtkWidget *prev_btn = nullptr;
  GtkWidget *next_btn = nullptr;
  GtkWidget *bar = make_pagination(info_text, can_prev, can_next, &prev_btn, &next_btn);
  if (prev_btn && on_prev) g_signal_connect(prev_btn, "clicked", on_prev, user_data);
  if (next_btn && on_next) g_signal_connect(next_btn, "clicked", on_next, user_data);
  gtk_box_pack_start(GTK_BOX(slot), bar, TRUE, TRUE, 0);
  gtk_widget_show_all(slot);
}

inline GtkWidget *make_input(
    const char *placeholder = nullptr,
    const char *initial_text = nullptr,
    bool monospace = false) {
#ifdef NFLOW_HAS_NUI
  GtkWidget *entry = nui::gtk3::make_input(placeholder, initial_text);
#else
  GtkWidget *entry = gtk_entry_new();
  if (placeholder && placeholder[0] != '\0') {
    gtk_entry_set_placeholder_text(GTK_ENTRY(entry), placeholder);
  }
  if (initial_text && initial_text[0] != '\0') {
    gtk_entry_set_text(GTK_ENTRY(entry), initial_text);
  }
#endif
  if (monospace) add_class(entry, "nb-mono");
  return entry;
}

inline GtkWidget *make_search_input(
    const char *placeholder = nullptr,
    const char *initial_text = nullptr,
    bool monospace = false) {
#ifdef NFLOW_HAS_NUI
  GtkWidget *entry = nui::gtk3::make_search_input(placeholder, initial_text);
  if (monospace) add_class(entry, "nb-mono");
  return entry;
#else
  return make_input(placeholder, initial_text, monospace);
#endif
}

inline GtkWidget *make_select(
    const char *const *options,
    size_t count,
    int active_index = 0) {
#ifdef NFLOW_HAS_NUI
  return nui::gtk3::make_select(options, count, active_index);
#else
  GtkWidget *combo = gtk_combo_box_text_new();
  if (options) {
    for (size_t i = 0U; i < count; i++) {
      if (options[i]) {
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(combo), options[i]);
      }
    }
    if (count > 0U) {
      int idx = (active_index >= 0 && static_cast<size_t>(active_index) < count) ? active_index : 0;
      gtk_combo_box_set_active(GTK_COMBO_BOX(combo), idx);
    }
  }
  return combo;
#endif
}

inline GtkWidget *make_textarea(
    const char *initial_text = nullptr,
    bool monospace = true,
    int min_height = 84,
    bool readonly = false,
    GtkWidget **out_text_view = nullptr) {
#ifdef NFLOW_HAS_NUI
  GtkWidget *tv = nullptr;
  GtkWidget *scroll = nui::gtk3::make_textarea(initial_text, monospace, min_height, &tv);
  if (tv && readonly) {
    gtk_text_view_set_editable(GTK_TEXT_VIEW(tv), FALSE);
    gtk_text_view_set_cursor_visible(GTK_TEXT_VIEW(tv), FALSE);
  }
  if (out_text_view) *out_text_view = tv;
  return scroll;
#else
  GtkWidget *scroll = gtk_scrolled_window_new(nullptr, nullptr);
  gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_AUTOMATIC, GTK_POLICY_AUTOMATIC);
  gtk_widget_set_size_request(scroll, -1, min_height > 0 ? min_height : 84);
  GtkWidget *tv = gtk_text_view_new();
  gtk_text_view_set_editable(GTK_TEXT_VIEW(tv), readonly ? FALSE : TRUE);
  gtk_text_view_set_cursor_visible(GTK_TEXT_VIEW(tv), readonly ? FALSE : TRUE);
  gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(tv), GTK_WRAP_WORD_CHAR);
  if (monospace) add_class(tv, "nb-mono");
  if (initial_text && initial_text[0] != '\0') {
    gtk_text_buffer_set_text(gtk_text_view_get_buffer(GTK_TEXT_VIEW(tv)), initial_text, -1);
  }
  gtk_container_add(GTK_CONTAINER(scroll), tv);
  if (out_text_view) *out_text_view = tv;
  return scroll;
#endif
}

inline GtkWidget *make_checkbox(const char *label, bool checked = false) {
#ifdef NFLOW_HAS_NUI
  return nui::gtk3::make_checkbox(label, checked);
#else
  GtkWidget *chk = gtk_check_button_new_with_label(label ? label : "");
  gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(chk), checked ? TRUE : FALSE);
  return chk;
#endif
}

inline GtkWidget *make_progress_bar(
    const char *label,
    double percent,
    GtkWidget **out_bar,
    GtkWidget **out_val_lbl) {
#ifdef NFLOW_HAS_NUI
  return nui::gtk3::make_progress_bar(label, percent, out_bar, out_val_lbl);
#else
  double clamped = percent;
  if (!(clamped == clamped)) clamped = 0.0;
  if (clamped < 0.0) clamped = 0.0;
  if (clamped > 100.0) clamped = 100.0;
  GtkWidget *wrap = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
  GtkWidget *head = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
  GtkWidget *lbl = gtk_label_new(label ? label : "");
  gtk_widget_set_halign(lbl, GTK_ALIGN_START);
  add_class(lbl, "nb-muted");
  char pct_buf[16];
  std::snprintf(pct_buf, sizeof(pct_buf), "%d%%", static_cast<int>(clamped + 0.5));
  GtkWidget *val = gtk_label_new(pct_buf);
  gtk_widget_set_halign(val, GTK_ALIGN_END);
  add_class(val, "nb-mono");
  gtk_box_pack_start(GTK_BOX(head), lbl, TRUE, TRUE, 0);
  gtk_box_pack_end(GTK_BOX(head), val, FALSE, FALSE, 0);
  GtkWidget *bar = gtk_progress_bar_new();
  gtk_progress_bar_set_show_text(GTK_PROGRESS_BAR(bar), FALSE);
  gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(bar), clamped / 100.0);
  gtk_box_pack_start(GTK_BOX(wrap), head, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(wrap), bar, FALSE, FALSE, 0);
  if (out_bar) *out_bar = bar;
  if (out_val_lbl) *out_val_lbl = val;
  return wrap;
#endif
}

inline void set_progress_bar(GtkWidget *bar, GtkWidget *val_lbl, double percent) {
#ifdef NFLOW_HAS_NUI
  nui::gtk3::set_progress_bar(bar, val_lbl, percent);
#else
  double clamped = percent;
  if (!(clamped == clamped)) clamped = 0.0;
  if (clamped < 0.0) clamped = 0.0;
  if (clamped > 100.0) clamped = 100.0;
  if (bar) gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(bar), clamped / 100.0);
  if (val_lbl) {
    char pct_buf[16];
    std::snprintf(pct_buf, sizeof(pct_buf), "%d%%", static_cast<int>(clamped + 0.5));
    gtk_label_set_text(GTK_LABEL(val_lbl), pct_buf);
  }
#endif
}

inline GtkWidget *make_kv_item(const char *key, const char *value, GtkWidget **out_val_lbl = nullptr) {
#ifdef NFLOW_HAS_NUI
  return nui::gtk3::make_kv_item(key, value, out_val_lbl);
#else
  GtkWidget *lb = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
  add_class(lb, "nb-card");
  GtkWidget *ll = gtk_label_new(key ? key : "");
  gtk_widget_set_halign(ll, GTK_ALIGN_START);
  add_class(ll, "nb-muted");
  GtkWidget *vl = gtk_label_new((value && value[0]) ? value : "\xE2\x80\x94");
  gtk_widget_set_halign(vl, GTK_ALIGN_START);
  add_class(vl, "nb-mono");
  gtk_box_pack_start(GTK_BOX(lb), ll, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(lb), vl, FALSE, FALSE, 0);
  if (out_val_lbl) *out_val_lbl = vl;
  return lb;
#endif
}

inline GtkWidget *make_code_block(
    const char *title,
    const char *code,
    GtkWidget *action_widget = nullptr,
    GtkWidget **out_text_view = nullptr) {
#ifdef NFLOW_HAS_NUI
  return nui::gtk3::make_code_block(title, code, action_widget, out_text_view);
#else
  GtkWidget *wrap = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
  add_class(wrap, "nb-card");
  if ((title && title[0] != '\0') || action_widget) {
    GtkWidget *head = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    if (title && title[0] != '\0') {
      GtkWidget *t = gtk_label_new(title);
      gtk_widget_set_halign(t, GTK_ALIGN_START);
      add_class(t, "nb-card-title");
      gtk_box_pack_start(GTK_BOX(head), t, TRUE, TRUE, 0);
    }
    if (action_widget) gtk_box_pack_end(GTK_BOX(head), action_widget, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(wrap), head, FALSE, FALSE, 0);
  }
  GtkWidget *tv = gtk_text_view_new();
  gtk_text_view_set_editable(GTK_TEXT_VIEW(tv), FALSE);
  gtk_text_view_set_cursor_visible(GTK_TEXT_VIEW(tv), FALSE);
  add_class(tv, "nb-mono");
  if (code) gtk_text_buffer_set_text(gtk_text_view_get_buffer(GTK_TEXT_VIEW(tv)), code, -1);
  gtk_box_pack_start(GTK_BOX(wrap), tv, TRUE, TRUE, 0);
  if (out_text_view) *out_text_view = tv;
  return wrap;
#endif
}

inline void copy_to_clipboard(const std::string &text) {
  GtkClipboard *cb = gtk_clipboard_get(GDK_SELECTION_CLIPBOARD);
  if (cb) {
    gtk_clipboard_set_text(cb, text.c_str(), static_cast<gint>(text.size()));
    gtk_clipboard_store(cb);
  }
}

inline void set_copy_button_text(GtkWidget *btn, const char *text_to_copy) {
  if (!btn) return;
  g_object_set_data_full(
      G_OBJECT(btn),
      "nui-copy-text",
      g_strdup(text_to_copy ? text_to_copy : ""),
      g_free);
}

inline GtkWidget *make_copy_button(
    const char *text_to_copy,
    const char *label = "Copy",
    const char *copied_label = "Copied!") {
#ifdef NFLOW_HAS_NUI
  return nui::gtk3::make_copy_button(text_to_copy, label, copied_label);
#else
  const char *lbl = (label && label[0] != '\0') ? label : "Copy";
  const char *clbl = (copied_label && copied_label[0] != '\0') ? copied_label : "Copied!";
  GtkWidget *btn = gtk_button_new_with_label(lbl);
  gtk_style_context_add_class(gtk_widget_get_style_context(btn), "nui-btn");
  gtk_style_context_add_class(gtk_widget_get_style_context(btn), "nui-copy-btn");
  set_copy_button_text(btn, text_to_copy);
  g_object_set_data_full(G_OBJECT(btn), "nui-copy-label", g_strdup(lbl), g_free);
  g_object_set_data_full(G_OBJECT(btn), "nui-copy-copied-label", g_strdup(clbl), g_free);
  g_signal_connect(
      btn,
      "clicked",
      G_CALLBACK(+[](GtkButton *b, gpointer) {
        if (!b) return;
        const char *txt = static_cast<const char *>(g_object_get_data(G_OBJECT(b), "nui-copy-text"));
        const char *cl = static_cast<const char *>(g_object_get_data(G_OBJECT(b), "nui-copy-copied-label"));
        if (txt) copy_to_clipboard(txt);
        gtk_button_set_label(b, (cl && cl[0] != '\0') ? cl : "Copied!");
        gtk_style_context_add_class(gtk_widget_get_style_context(GTK_WIDGET(b)), "nui-copy-btn-copied");
        guint old_tid = GPOINTER_TO_UINT(g_object_get_data(G_OBJECT(b), "nui-copy-timer"));
        if (old_tid != 0U) g_source_remove(old_tid);
        guint tid = g_timeout_add(
            1500U,
            +[](gpointer data) -> gboolean {
              GtkWidget *w = GTK_WIDGET(data);
              const char *il = static_cast<const char *>(g_object_get_data(G_OBJECT(w), "nui-copy-label"));
              gtk_button_set_label(GTK_BUTTON(w), (il && il[0] != '\0') ? il : "Copy");
              gtk_style_context_remove_class(gtk_widget_get_style_context(w), "nui-copy-btn-copied");
              g_object_set_data(G_OBJECT(w), "nui-copy-timer", GUINT_TO_POINTER(0U));
              return G_SOURCE_REMOVE;
            },
            b);
        g_object_set_data(G_OBJECT(b), "nui-copy-timer", GUINT_TO_POINTER(tid));
      }),
      nullptr);
  g_signal_connect(
      btn,
      "destroy",
      G_CALLBACK(+[](GtkWidget *w, gpointer) {
        guint tid = GPOINTER_TO_UINT(g_object_get_data(G_OBJECT(w), "nui-copy-timer"));
        if (tid != 0U) {
          g_source_remove(tid);
          g_object_set_data(G_OBJECT(w), "nui-copy-timer", GUINT_TO_POINTER(0U));
        }
      }),
      nullptr);
  return btn;
#endif
}

inline void show_info_dialog(GtkWidget *parent, const char *title, const std::string &body) {
  GtkWidget *dlg = gtk_dialog_new_with_buttons(
      title, parent ? GTK_WINDOW(parent) : nullptr,
      static_cast<GtkDialogFlags>(GTK_DIALOG_MODAL | GTK_DIALOG_DESTROY_WITH_PARENT),
      "_Close", GTK_RESPONSE_CLOSE, nullptr);
  gtk_window_set_default_size(GTK_WINDOW(dlg), 620, 360);
  GtkWidget *content = gtk_dialog_get_content_area(GTK_DIALOG(dlg));
  GtkWidget *copy_btn = make_copy_button(body.c_str(), "Copy", "Copied!");
  GtkWidget *block = make_code_block(title, body.c_str(), copy_btn);
  gtk_box_pack_start(GTK_BOX(content), block, TRUE, TRUE, 6);
  gtk_widget_show_all(dlg);
  gtk_dialog_run(GTK_DIALOG(dlg));
  gtk_widget_destroy(dlg);
}

inline bool confirm_dialog(
    GtkWidget *parent,
    const char *title,
    const char *message,
    const char *confirm_label = "Confirm",
    bool danger = false) {
#ifdef NFLOW_HAS_NUI
  return nui::gtk3::confirm_dialog(
      parent ? GTK_WINDOW(parent) : nullptr, title, message, confirm_label, danger);
#else
  GtkWidget *dlg = gtk_dialog_new();
  gtk_window_set_title(GTK_WINDOW(dlg), (title && title[0] != '\0') ? title : "Confirm");
  if (parent) gtk_window_set_transient_for(GTK_WINDOW(dlg), GTK_WINDOW(parent));
  gtk_window_set_modal(GTK_WINDOW(dlg), TRUE);
  gtk_window_set_destroy_with_parent(GTK_WINDOW(dlg), TRUE);
  GtkWidget *cancel_btn = make_button("Cancel", false);
  const char *ok_lbl = (confirm_label && confirm_label[0] != '\0') ? confirm_label : "Confirm";
  GtkWidget *ok_btn = danger ? make_danger_button(ok_lbl) : make_button(ok_lbl, true);
  gtk_dialog_add_action_widget(GTK_DIALOG(dlg), cancel_btn, GTK_RESPONSE_CANCEL);
  gtk_dialog_add_action_widget(GTK_DIALOG(dlg), ok_btn, GTK_RESPONSE_ACCEPT);
  gtk_dialog_set_default_response(GTK_DIALOG(dlg), danger ? GTK_RESPONSE_CANCEL : GTK_RESPONSE_ACCEPT);
  GtkWidget *area = gtk_dialog_get_content_area(GTK_DIALOG(dlg));
  gtk_container_set_border_width(GTK_CONTAINER(area), 12);
  GtkWidget *lbl = gtk_label_new(message ? message : "");
  gtk_label_set_line_wrap(GTK_LABEL(lbl), TRUE);
  gtk_box_pack_start(GTK_BOX(area), lbl, TRUE, TRUE, 0);
  gtk_widget_show_all(dlg);
  const gint resp = gtk_dialog_run(GTK_DIALOG(dlg));
  gtk_widget_destroy(dlg);
  return resp == GTK_RESPONSE_ACCEPT;
#endif
}

inline void open_url(const std::string &target) {
#ifdef NFLOW_HAS_NUI
  nui::gtk3::open_url_safe(target.c_str());
#else
  (void)gtk_show_uri_on_window(nullptr, target.c_str(), GDK_CURRENT_TIME, nullptr);
#endif
}

inline GtkWidget *make_chip_group(
    const char *const *labels,
    size_t count,
    size_t active_idx,
    std::vector<GtkWidget *> *out_chips) {
#ifdef NFLOW_HAS_NUI
  return nui::gtk3::make_chip_group(labels, count, active_idx, out_chips);
#else
  GtkWidget *bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
  if (out_chips) out_chips->clear();
  for (size_t i = 0U; i < count; i++) {
    GtkWidget *chip = make_button((labels && labels[i]) ? labels[i] : "", i == active_idx);
    gtk_box_pack_start(GTK_BOX(bar), chip, FALSE, FALSE, 0);
    if (out_chips) out_chips->push_back(chip);
  }
  return bar;
#endif
}

inline void set_active_chip(GtkWidget *const *chips, size_t count, size_t active_idx) {
#ifdef NFLOW_HAS_NUI
  nui::gtk3::set_active_chip(chips, count, active_idx);
#else
  if (!chips) return;
  for (size_t i = 0U; i < count; i++) {
    if (!chips[i]) continue;
    GtkStyleContext *ctx = gtk_widget_get_style_context(chips[i]);
    if (i == active_idx) {
      gtk_style_context_add_class(ctx, "nb-btn-primary");
    } else {
      gtk_style_context_remove_class(ctx, "nb-btn-primary");
    }
  }
#endif
}

inline void set_chip_text(GtkWidget *chip, const char *label, size_t count) {
  if (!chip) return;
  std::string text = (label && label[0] != '\0') ? label : "";
  text += "  (";
  text += std::to_string(static_cast<unsigned long long>(count));
  text += ")";
  gtk_button_set_label(GTK_BUTTON(chip), text.c_str());
}

inline GtkWidget *make_switch(
    const char *label = nullptr,
    bool checked = false,
    GtkWidget **out_switch = nullptr) {
#ifdef NFLOW_HAS_NUI
  return nui::gtk3::make_switch(label, checked, out_switch);
#else
  GtkWidget *chk = make_checkbox(label, checked);
  if (out_switch) *out_switch = chk;
  return chk;
#endif
}

inline bool get_switch_active(GtkWidget *sw) {
  if (!sw) return false;
#ifdef NFLOW_HAS_NUI
  return gtk_switch_get_active(GTK_SWITCH(sw)) != FALSE;
#else
  return gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(sw)) != FALSE;
#endif
}

inline void set_switch_active(GtkWidget *sw, bool active) {
  if (!sw) return;
#ifdef NFLOW_HAS_NUI
  gtk_switch_set_active(GTK_SWITCH(sw), active ? TRUE : FALSE);
#else
  gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(sw), active ? TRUE : FALSE);
#endif
}

inline GtkWidget *make_status_dot(
    const char *label = nullptr,
    const char *tone = "neutral") {
#ifdef NFLOW_HAS_NUI
  return nui::gtk3::make_status_dot(label, to_nui_tone(tone));
#else
  GtkWidget *box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
  const char *dot_markup = "<span foreground='#64748b'>&#9679;</span>";
  if (tone && std::strcmp(tone, "ok") == 0) {
    dot_markup = "<span foreground='#047857'>&#9679;</span>";
  } else if (tone && std::strcmp(tone, "warn") == 0) {
    dot_markup = "<span foreground='#b45309'>&#9679;</span>";
  } else if (tone && std::strcmp(tone, "err") == 0) {
    dot_markup = "<span foreground='#b91c1c'>&#9679;</span>";
  }
  GtkWidget *dot = gtk_label_new(nullptr);
  gtk_label_set_markup(GTK_LABEL(dot), dot_markup);
  gtk_widget_set_valign(dot, GTK_ALIGN_CENTER);
  gtk_box_pack_start(GTK_BOX(box), dot, FALSE, FALSE, 0);
  if (label && label[0] != '\0') {
    GtkWidget *lbl = gtk_label_new(label);
    gtk_widget_set_valign(lbl, GTK_ALIGN_CENTER);
    add_class(lbl, "nb-muted");
    gtk_box_pack_start(GTK_BOX(box), lbl, FALSE, FALSE, 0);
  }
  return box;
#endif
}

inline void set_status_dot(GtkWidget *slot, const char *label, const char *tone = "neutral") {
  if (!slot) return;
  clear_container(slot);
  GtkWidget *dot = make_status_dot(label, tone);
  gtk_widget_set_valign(dot, GTK_ALIGN_CENTER);
  gtk_box_pack_start(GTK_BOX(slot), dot, FALSE, FALSE, 0);
  gtk_widget_show_all(slot);
}

inline GtkWidget *make_accordion(
    const char *title,
    GtkWidget *child = nullptr,
    bool expanded = false) {
#ifdef NFLOW_HAS_NUI
  return nui::gtk3::make_accordion(title, child, expanded);
#else
  GtkWidget *exp = gtk_expander_new(title ? title : "");
  gtk_expander_set_expanded(GTK_EXPANDER(exp), expanded ? TRUE : FALSE);
  if (child) {
    gtk_container_add(GTK_CONTAINER(exp), child);
  }
  return exp;
#endif
}

inline GtkWidget *make_skeleton_line(int height_px = 14, int width_px = -1) {
#ifdef NFLOW_HAS_NUI
  return nui::gtk3::make_skeleton_line(height_px, width_px);
#else
  GtkWidget *box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
  gtk_widget_set_size_request(box, width_px > 0 ? width_px : -1, height_px > 4 ? height_px : 4);
  return box;
#endif
}

inline GtkWidget *make_skeleton_card(size_t lines = 3U, int line_height_px = 12) {
#ifdef NFLOW_HAS_NUI
  return nui::gtk3::make_skeleton_card(lines, line_height_px);
#else
  GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
  for (size_t i = 0U; i < lines; ++i) {
    gtk_box_pack_start(GTK_BOX(box), make_skeleton_line(line_height_px, -1), FALSE, FALSE, 0);
  }
  return box;
#endif
}

inline GtkWidget *make_breadcrumbs(const char *root_label, const char *section_label) {
#ifdef NFLOW_HAS_NUI
  const nui::gtk3::BreadcrumbItem items[2] = {
      {root_label ? root_label : "nflow-studio", false},
      {section_label ? section_label : "Overview", true},
  };
  return nui::gtk3::make_breadcrumbs(items, 2U);
#else
  std::string txt = std::string(root_label ? root_label : "nflow-studio") + "  /  " +
                    (section_label ? section_label : "Overview");
  GtkWidget *lbl = gtk_label_new(txt.c_str());
  gtk_widget_set_halign(lbl, GTK_ALIGN_START);
  return lbl;
#endif
}

inline GtkWidget *make_stepper(
    const char *const *labels,
    const int *states,
    size_t count) {
#ifdef NFLOW_HAS_NUI
  std::vector<nui::gtk3::StepperItem> items;
  items.reserve(count);
  for (size_t i = 0U; i < count; ++i) {
    nui::gtk3::StepperItem it;
    it.label = (labels && labels[i]) ? labels[i] : "";
    const int st = states ? states[i] : 0;
    it.state = (st == 2) ? nui::gtk3::STEP_DONE
                         : ((st == 1) ? nui::gtk3::STEP_ACTIVE : nui::gtk3::STEP_PENDING);
    items.push_back(it);
  }
  return nui::gtk3::make_stepper(items.data(), items.size());
#else
  std::string txt;
  for (size_t i = 0U; i < count; ++i) {
    if (i > 0U) txt += "  ->  ";
    const int st = states ? states[i] : 0;
    txt += (st == 2) ? "[ok] " : ((st == 1) ? "[*] " : "[ ] ");
    if (labels && labels[i]) txt += labels[i];
  }
  GtkWidget *lbl = gtk_label_new(txt.c_str());
  gtk_widget_set_halign(lbl, GTK_ALIGN_START);
  add_class(lbl, "nb-muted");
  return lbl;
#endif
}

inline void set_stepper(
    GtkWidget *slot,
    const char *const *labels,
    const int *states,
    size_t count) {
  if (!slot) return;
  clear_container(slot);
  GtkWidget *stepper = make_stepper(labels, states, count);
  gtk_box_pack_start(GTK_BOX(slot), stepper, FALSE, FALSE, 0);
  gtk_widget_show_all(slot);
}

inline GtkWidget *make_spinner(
    const char *label = nullptr,
    int size_px = 16,
    bool spinning = true) {
#ifdef NFLOW_HAS_NUI
  return nui::gtk3::make_spinner(label, size_px, spinning);
#else
  GtkWidget *box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
  const int sz = (size_px > 0) ? size_px : 16;
  GtkWidget *sp = gtk_spinner_new();
  gtk_widget_set_size_request(sp, sz, sz);
  if (spinning) {
    gtk_spinner_start(GTK_SPINNER(sp));
  } else {
    gtk_spinner_stop(GTK_SPINNER(sp));
  }
  gtk_box_pack_start(GTK_BOX(box), sp, FALSE, FALSE, 0);
  if (label && label[0] != '\0') {
    GtkWidget *lbl = gtk_label_new(label);
    add_class(lbl, "nb-muted");
    gtk_box_pack_start(GTK_BOX(box), lbl, FALSE, FALSE, 0);
  }
  return box;
#endif
}

inline void set_spinner(
    GtkWidget *slot,
    const char *label,
    bool active,
    int size_px = 16) {
  if (!slot) return;
  clear_container(slot);
  if (!active) {
    gtk_widget_set_no_show_all(slot, TRUE);
    gtk_widget_hide(slot);
    return;
  }
  gtk_widget_set_no_show_all(slot, FALSE);
  GtkWidget *sp = make_spinner(label, size_px, true);
  gtk_box_pack_start(GTK_BOX(slot), sp, FALSE, FALSE, 0);
  gtk_widget_show_all(slot);
}

inline GtkWidget *make_kbd_group(
    const char *const *keys,
    size_t count,
    const char *sep = "+") {
#ifdef NFLOW_HAS_NUI
  return nui::gtk3::make_kbd_group(keys, count, sep);
#else
  GtkWidget *box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
  if (!keys || count == 0U) return box;
  const char *separator = (sep && sep[0] != '\0') ? sep : "+";
  for (size_t i = 0U; i < count; ++i) {
    if (i > 0U) {
      GtkWidget *s = gtk_label_new(separator);
      add_class(s, "nb-muted");
      gtk_box_pack_start(GTK_BOX(box), s, FALSE, FALSE, 0);
    }
    const std::string txt = std::string("[") + (keys[i] ? keys[i] : "") + "]";
    GtkWidget *k = gtk_label_new(txt.c_str());
    add_class(k, "nb-sub");
    gtk_box_pack_start(GTK_BOX(box), k, FALSE, FALSE, 0);
  }
  return box;
#endif
}

inline GtkWidget *make_tag(
    const char *label,
    const char *tone = "neutral",
    bool removable = false,
    GtkWidget **out_remove_btn = nullptr) {
#ifdef NFLOW_HAS_NUI
  return nui::gtk3::make_tag(label, to_nui_tone(tone), removable, out_remove_btn);
#else
  GtkWidget *box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
  const std::string txt = std::string("[") + (label ? label : "") + "]";
  GtkWidget *lbl = gtk_label_new(txt.c_str());
  add_class(lbl, (tone && std::strcmp(tone, "ok") == 0) ? "nb-badge-ok"
                 : ((tone && std::strcmp(tone, "warn") == 0) ? "nb-badge-warn"
                    : ((tone && std::strcmp(tone, "err") == 0) ? "nb-badge-err" : "nb-muted")));
  gtk_box_pack_start(GTK_BOX(box), lbl, FALSE, FALSE, 0);
  if (removable) {
    GtkWidget *rm = gtk_button_new_with_label("\xC3\x97");
    gtk_button_set_relief(GTK_BUTTON(rm), GTK_RELIEF_NONE);
    gtk_box_pack_start(GTK_BOX(box), rm, FALSE, FALSE, 0);
    if (out_remove_btn) *out_remove_btn = rm;
  } else if (out_remove_btn) {
    *out_remove_btn = nullptr;
  }
  return box;
#endif
}

inline void set_tag(GtkWidget *slot, const char *label, const char *tone = "neutral") {
  if (!slot) return;
  clear_container(slot);
  GtkWidget *tag = make_tag(label, tone, false, nullptr);
  gtk_widget_set_valign(tag, GTK_ALIGN_CENTER);
  gtk_box_pack_start(GTK_BOX(slot), tag, FALSE, FALSE, 0);
  gtk_widget_show_all(slot);
}

inline GtkWidget *make_avatar(
    const char *label,
    const char *tone = "neutral",
    int size_px = 30,
    const char *tooltip = nullptr) {
#ifdef NFLOW_HAS_NUI
  GtkWidget *av = nui::gtk3::make_avatar(label, to_nui_tone(tone), size_px);
  if (av && tooltip && tooltip[0] != '\0') {
    gtk_widget_set_tooltip_text(av, tooltip);
  }
  return av;
#else
  std::string initials;
  bool take_next = true;
  if (label) {
    for (const unsigned char *p = reinterpret_cast<const unsigned char *>(label); *p != '\0'; ++p) {
      if (*p == ' ' || *p == '\t' || *p == '-' || *p == '_') {
        take_next = true;
        continue;
      }
      if (take_next && initials.size() < 2U) {
        char c = static_cast<char>(*p);
        if (c >= 'a' && c <= 'z') c = static_cast<char>(c - ('a' - 'A'));
        initials.push_back(c);
        take_next = false;
      }
    }
  }
  if (initials.empty()) initials = "?";
  GtkWidget *lbl = gtk_label_new(initials.c_str());
  const int sz = (size_px >= 16) ? size_px : 30;
  gtk_widget_set_size_request(lbl, sz, sz);
  gtk_widget_set_halign(lbl, GTK_ALIGN_CENTER);
  gtk_widget_set_valign(lbl, GTK_ALIGN_CENTER);
  add_class(lbl, (tone && std::strcmp(tone, "ok") == 0) ? "nb-badge-ok"
                 : ((tone && std::strcmp(tone, "warn") == 0) ? "nb-badge-warn"
                    : ((tone && std::strcmp(tone, "err") == 0) ? "nb-badge-err" : "nb-muted")));
  if (tooltip && tooltip[0] != '\0') {
    gtk_widget_set_tooltip_text(lbl, tooltip);
  } else if (label && label[0] != '\0') {
    gtk_widget_set_tooltip_text(lbl, label);
  }
  return lbl;
#endif
}

inline void set_avatar(
    GtkWidget *slot,
    const char *label,
    const char *tone = "neutral",
    int size_px = 30,
    const char *tooltip = nullptr) {
  if (!slot) return;
  clear_container(slot);
  GtkWidget *av = make_avatar(label, tone, size_px, tooltip);
  gtk_widget_set_valign(av, GTK_ALIGN_CENTER);
  gtk_box_pack_start(GTK_BOX(slot), av, FALSE, FALSE, 0);
  gtk_widget_show_all(slot);
}

struct TimelineEntry {
  const char *title = nullptr;
  const char *desc = nullptr;
  const char *meta = nullptr;
  const char *tone = "neutral";
};

inline GtkWidget *make_timeline(const TimelineEntry *items, size_t count) {
#ifdef NFLOW_HAS_NUI
  std::vector<nui::gtk3::TimelineItem> nitems;
  nitems.reserve(count);
  for (size_t i = 0U; items && i < count; ++i) {
    nui::gtk3::TimelineItem it;
    it.title = items[i].title;
    it.desc = items[i].desc;
    it.meta = items[i].meta;
    it.tone = to_nui_tone(items[i].tone);
    nitems.push_back(it);
  }
  return nui::gtk3::make_timeline(nitems.data(), nitems.size());
#else
  GtkWidget *list = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
  for (size_t i = 0U; items && i < count; ++i) {
    const TimelineEntry &it = items[i];
    GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    const char *cls = (it.tone && std::strcmp(it.tone, "ok") == 0) ? "nb-badge-ok"
                      : ((it.tone && std::strcmp(it.tone, "warn") == 0) ? "nb-badge-warn"
                         : ((it.tone && std::strcmp(it.tone, "err") == 0) ? "nb-badge-err" : "nb-muted"));
    GtkWidget *dot = gtk_label_new("\xe2\x97\x8f");
    gtk_widget_set_valign(dot, GTK_ALIGN_START);
    add_class(dot, cls);
    gtk_box_pack_start(GTK_BOX(row), dot, FALSE, FALSE, 0);

    GtkWidget *body = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    GtkWidget *tlbl = gtk_label_new((it.title && it.title[0] != '\0') ? it.title : "");
    gtk_widget_set_halign(tlbl, GTK_ALIGN_START);
    gtk_label_set_line_wrap(GTK_LABEL(tlbl), TRUE);
    add_class(tlbl, "nb-section");
    gtk_box_pack_start(GTK_BOX(body), tlbl, FALSE, FALSE, 0);

    if (it.meta && it.meta[0] != '\0') {
      GtkWidget *mlbl = gtk_label_new(it.meta);
      gtk_widget_set_halign(mlbl, GTK_ALIGN_START);
      gtk_label_set_line_wrap(GTK_LABEL(mlbl), TRUE);
      add_class(mlbl, "nb-muted");
      gtk_box_pack_start(GTK_BOX(body), mlbl, FALSE, FALSE, 0);
    }
    if (it.desc && it.desc[0] != '\0') {
      GtkWidget *dlbl = gtk_label_new(it.desc);
      gtk_widget_set_halign(dlbl, GTK_ALIGN_START);
      gtk_label_set_line_wrap(GTK_LABEL(dlbl), TRUE);
      add_class(dlbl, "nb-muted");
      gtk_box_pack_start(GTK_BOX(body), dlbl, FALSE, FALSE, 0);
    }
    gtk_box_pack_start(GTK_BOX(row), body, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(list), row, FALSE, FALSE, 0);
  }
  return list;
#endif
}

inline void set_timeline(GtkWidget *slot, const TimelineEntry *items, size_t count) {
  if (!slot) return;
  clear_container(slot);
  GtkWidget *tl = make_timeline(items, count);
  gtk_box_pack_start(GTK_BOX(slot), tl, TRUE, TRUE, 0);
  gtk_widget_show_all(slot);
}

inline GtkWidget *make_callout(
    const char *title,
    const char *body,
    const char *tone = "neutral") {
#ifdef NFLOW_HAS_NUI
  return nui::gtk3::make_callout(
      title ? title : "", body ? body : "", to_nui_tone(tone));
#else
  (void)tone;
  GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
  add_class(box, "nb-card");
  if (title && title[0] != '\0') {
    GtkWidget *tlbl = gtk_label_new(title);
    gtk_widget_set_halign(tlbl, GTK_ALIGN_START);
    gtk_label_set_line_wrap(GTK_LABEL(tlbl), TRUE);
    add_class(tlbl, "nb-card-title");
    gtk_box_pack_start(GTK_BOX(box), tlbl, FALSE, FALSE, 0);
  }
  if (body && body[0] != '\0') {
    GtkWidget *blbl = gtk_label_new(body);
    gtk_widget_set_halign(blbl, GTK_ALIGN_START);
    gtk_label_set_line_wrap(GTK_LABEL(blbl), TRUE);
    add_class(blbl, "nb-muted");
    gtk_box_pack_start(GTK_BOX(box), blbl, FALSE, FALSE, 0);
  }
  return box;
#endif
}

inline GtkWidget *make_segmented(
    const char *const *labels,
    size_t count,
    int active_index = 0,
    std::vector<GtkWidget *> *out_buttons = nullptr,
    bool small = false) {
#ifdef NFLOW_HAS_NUI
  return nui::gtk3::make_segmented(labels, count, active_index, out_buttons, small);
#else
  GtkWidget *bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, small ? 2 : 4);
  if (out_buttons) out_buttons->clear();
  if (!labels || count == 0U) return bar;
  for (size_t i = 0U; i < count; ++i) {
    GtkWidget *btn = gtk_button_new_with_label(labels[i] ? labels[i] : "");
    add_class(btn, (static_cast<int>(i) == active_index) ? "nb-tab-active" : "nb-tab");
    gtk_box_pack_start(GTK_BOX(bar), btn, FALSE, FALSE, 0);
    if (out_buttons) out_buttons->push_back(btn);
  }
  return bar;
#endif
}

inline void set_segmented_active(GtkWidget *const *buttons, size_t count, int active_index) {
#ifdef NFLOW_HAS_NUI
  nui::gtk3::set_segmented_active(buttons, count, active_index);
#else
  if (!buttons) return;
  for (size_t i = 0U; i < count; ++i) {
    if (!buttons[i]) continue;
    GtkStyleContext *ctx = gtk_widget_get_style_context(buttons[i]);
    if (static_cast<int>(i) == active_index) {
      gtk_style_context_remove_class(ctx, "nb-tab");
      gtk_style_context_add_class(ctx, "nb-tab-active");
    } else {
      gtk_style_context_remove_class(ctx, "nb-tab-active");
      gtk_style_context_add_class(ctx, "nb-tab");
    }
  }
#endif
}

}  // namespace linux_studio::ui

#endif  // !_WIN32
#endif  // NBASE_LINUX_STUDIO_COMPONENTS_UI_HPP
