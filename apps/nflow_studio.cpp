/*
 * nflow Studio — cross-platform native desktop dispatcher.
 *   Windows: apps/win-studio/   (pure Win32 GDI Unicode, reusing nbase UI components)
 *   Linux:   apps/linux-studio/ (pure GTK3, reusing nbase UI components)
 *   Web:     src/dashboard.h    (embedded zero-dep 5-tab SPA served by nflowd)
 */
#ifdef _WIN32
#include "win-studio/main.hpp"
#else
#include "linux-studio/main.hpp"
#endif
