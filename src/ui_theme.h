#pragma once
#include <QColor>
#include <QString>

// Editor chrome only. Document colors, brushes and export pixels are independent.
namespace cel::ui {
inline constexpr const char *bg = "#202225";
inline constexpr const char *panel = "#282A2D";
inline constexpr const char *bar = "#303236";
inline constexpr const char *well = "#1D1F22";
inline constexpr const char *control = "#383B40";
inline constexpr const char *hover = "#43474D";
inline constexpr const char *line = "#45494F";
inline constexpr const char *text = "#EBEDF0";
inline constexpr const char *muted = "#B3B8C0";
inline constexpr const char *dim = "#898F99";
inline constexpr const char *accent = "#8CBDF2";
inline constexpr const char *selected = "#344D67";
inline constexpr const char *edge = "#5379A0";
inline constexpr const char *onSelected = "#E3F0FF";
inline constexpr const char *playhead = "#E9B36D";
inline constexpr const char *danger = "#E9968C";
inline constexpr const char *celFill = "#454D57";
inline constexpr const char *waveform = "#ACC8DB";

inline QColor alpha(QColor color, int opacity) {
    color.setAlpha(opacity);
    return color;
}

inline QString style(QString css) {
    css.replace(QStringLiteral("@bg"), QLatin1String(bg));
    css.replace(QStringLiteral("@panel"), QLatin1String(panel));
    css.replace(QStringLiteral("@bar"), QLatin1String(bar));
    css.replace(QStringLiteral("@well"), QLatin1String(well));
    css.replace(QStringLiteral("@control"), QLatin1String(control));
    css.replace(QStringLiteral("@hover"), QLatin1String(hover));
    css.replace(QStringLiteral("@line"), QLatin1String(line));
    css.replace(QStringLiteral("@text"), QLatin1String(text));
    css.replace(QStringLiteral("@muted"), QLatin1String(muted));
    css.replace(QStringLiteral("@dim"), QLatin1String(dim));
    css.replace(QStringLiteral("@accent"), QLatin1String(accent));
    css.replace(QStringLiteral("@selected"), QLatin1String(selected));
    css.replace(QStringLiteral("@edge"), QLatin1String(edge));
    css.replace(QStringLiteral("@onSelected"), QLatin1String(onSelected));
    css.replace(QStringLiteral("@playhead"), QLatin1String(playhead));
    css.replace(QStringLiteral("@danger"), QLatin1String(danger));
    css.replace(QStringLiteral("@celFill"), QLatin1String(celFill));
    css.replace(QStringLiteral("@waveform"), QLatin1String(waveform));
    return css;
}
} // namespace cel::ui
