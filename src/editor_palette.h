#pragma once
#include "ui_theme.h"
#include <QApplication>
#include <QPalette>

namespace cel {
inline void setEditorPalette(QApplication &app) {
    // Native popups and unstyled controls should match the editor even on a light desktop.
    auto palette=app.palette();
    palette.setColor(QPalette::Window,QColor(ui::panel));
    palette.setColor(QPalette::Base,QColor(ui::well));
    palette.setColor(QPalette::AlternateBase,QColor(ui::bar));
    palette.setColor(QPalette::Button,QColor(ui::control));
    palette.setColor(QPalette::Highlight,QColor(ui::selected));
    palette.setColor(QPalette::HighlightedText,QColor(ui::onSelected));
    palette.setColor(QPalette::PlaceholderText,QColor(ui::dim));
    palette.setColor(QPalette::Link,QColor(ui::accent));
    for (auto role : {QPalette::WindowText,QPalette::ButtonText,QPalette::Text}) {
        palette.setColor(role,QColor(ui::text));
        palette.setColor(QPalette::Disabled,role,QColor(ui::dim));
    }
    app.setPalette(palette);
}
}
