// SPDX-FileCopyrightText: 2026 Yann Parot
// SPDX-License-Identifier: LGPL-3.0-or-later
// Developed with generative AI assistance; see NOTICE.md.

#pragma once

#include <QGuiApplication>
#include <QScreen>
#include <QWidget>

#include <algorithm>

namespace pbt::presentation {

inline void ensureWindowOnAvailableScreen(QWidget *window) {
  const QRect frame = window->frameGeometry();
  for (const auto *screen : QGuiApplication::screens())
    if (screen->availableGeometry().intersects(frame))
      return;
  if (const auto *screen = QGuiApplication::primaryScreen()) {
    const QRect available = screen->availableGeometry();
    window->resize(std::min(window->width(), available.width()),
                   std::min(window->height(), available.height()));
    window->move(available.topLeft() + QPoint(40, 40));
  }
}

} // namespace pbt::presentation
