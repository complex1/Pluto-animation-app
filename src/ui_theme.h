#pragma once
#include <QColor>
#include <QString>

// Editor chrome only. Document colors, brushes and export pixels are independent.
namespace cel::ui {
// Named roles are shared by style sheets, pixmap icons and custom-painted
// tracks. A workspace change only affects editor chrome.
inline bool lightMode=false;
struct Role {
    const char *dark,*light;
    const char *value;
    QColor color;
    Role(const char *dark,const char *light):dark(dark),light(light),value(dark),color(dark) {}
};
inline Role bgRole{"#202225","#E8EDF2"};
inline const char *&bg=bgRole.value;
inline Role panelRole{"#282A2D","#F5F7FA"};
inline const char *&panel=panelRole.value;
inline Role barRole{"#303236","#DEE5EC"};
inline const char *&bar=barRole.value;
inline Role wellRole{"#1D1F22","#FFFFFF"};
inline const char *&well=wellRole.value;
inline Role controlRole{"#383B40","#E1E7EE"};
inline const char *&control=controlRole.value;
inline Role hoverRole{"#43474D","#C9D8E8"};
inline const char *&hover=hoverRole.value;
inline Role lineRole{"#45494F","#B2C0CE"};
inline const char *&line=lineRole.value;
inline Role textRole{"#EBEDF0","#152337"};
inline const char *&text=textRole.value;
inline Role mutedRole{"#B3B8C0","#344965"};
inline const char *&muted=mutedRole.value;
inline Role dimRole{"#898F99","#5C6D7F"};
inline const char *&dim=dimRole.value;
inline Role accentRole{"#8CBDF2","#115CA4"};
inline const char *&accent=accentRole.value;
inline Role selectedRole{"#344D67","#BDD9F6"};
inline const char *&selected=selectedRole.value;
inline Role edgeRole{"#5379A0","#5985B4"};
inline const char *&edge=edgeRole.value;
inline Role onSelectedRole{"#E3F0FF","#102F51"};
inline const char *&onSelected=onSelectedRole.value;
inline Role playheadRole{"#E9B36D","#A44B02"};
inline const char *&playhead=playheadRole.value;
inline Role dangerRole{"#E9968C","#B1372E"};
inline const char *&danger=dangerRole.value;
inline Role celFillRole{"#454D57","#C5D3E0"};
inline const char *&celFill=celFillRole.value;
inline Role waveformRole{"#ACC8DB","#286486"};
inline const char *&waveform=waveformRole.value;
inline Role glyphRole{"#D5D9DF","#2F4259"};
inline const char *&glyph=glyphRole.value;
inline Role audioFillRole{"#30414D","#D0E6EF"};
inline const char *&audioFill=audioFillRole.value;
inline Role playheadRowRole{"#3D3730","#F6E7D3"};
inline const char *&playheadRow=playheadRowRole.value;
inline Role currentColumnRole{"#282F37","#E2EEF9"};
inline const char *&currentColumn=currentColumnRole.value;
inline Role bandEdgeRole{"#68717C","#748FA8"};
inline const char *&bandEdge=bandEdgeRole.value;
inline Role *roles[]={
    &bgRole,&panelRole,&barRole,&wellRole,&controlRole,
    &hoverRole,&lineRole,&textRole,&mutedRole,&dimRole,
    &accentRole,&selectedRole,&edgeRole,&onSelectedRole,&playheadRole,
    &dangerRole,&celFillRole,&waveformRole,&glyphRole,&audioFillRole,
    &playheadRowRole,&currentColumnRole,&bandEdgeRole
};
inline void setLight(bool on) {
    lightMode=on;
    for (auto *role:roles) {
        role->value=on ? role->light : role->dark;
        role->color=QColor(role->value);
    }
}
inline QString refreshStyle(QString css) {
    if (!css.startsWith("/*Pluto*/")) return css;
    for (auto *role:roles)
        css.replace(QLatin1String(lightMode ? role->dark : role->light),QLatin1String(role->value));
    return css;
}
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
    return QStringLiteral("/*Pluto*/")+css;
}
} // namespace cel::ui
