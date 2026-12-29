#include "shortcut_map.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>
#include <algorithm>

namespace cel {
namespace {
constexpr auto settingsKey="shortcuts/overrides";

// These commands are enabled in mutually exclusive editor modes. Temporary
// conditions such as an empty clipboard should never hide other conflicts.
bool separateModes(const QString &a,const QString &b) {
    const auto pair=[&](const char *draw,const char *motion) {
        return (a==draw && b==motion) || (b==draw && a==motion);
    };
    return pair("Copy pixels","Copy keys") || pair("Paste as artwork","Paste keys") ||
           pair("Delete drawing","Delete keys");
}

bool modifier(Qt::Key code) {
    return (code>=Qt::Key_Shift && code<=Qt::Key_ScrollLock) ||
           code==Qt::Key_AltGr || code==Qt::Key_Mode_switch ||
           code==Qt::Key_Super_L || code==Qt::Key_Super_R ||
           code==Qt::Key_Hyper_L || code==Qt::Key_Hyper_R;
}
} // namespace

void ShortcutMap::add(QString id,QString category,QAction *action) {
    if (!action || id.isEmpty() || indexOf(id)>=0) return;
    const auto keys=action->shortcuts();
    commands.append({std::move(id),std::move(category),keys,keys});
    actions.append(action);
}

int ShortcutMap::indexOf(const QString &id) const {
    for (int i=0;i<commands.size();++i)
        if (commands.at(i).id==id) return i;
    return -1;
}

QString ShortcutMap::problem(int index,const QKeySequence &key) const {
    if (index<0 || index>=commands.size()) return "Choose a command first.";
    if (key.isEmpty()) return {};
    if (key.count()!=1) return "Use one key combination.";
    const auto code=key[0].key();
    const auto mods=key[0].keyboardModifiers();
    if (modifier(code)) return "Press another key with the modifier.";
    if (mods==Qt::NoModifier && code==Qt::Key_Escape) return "Escape cancels the current edit.";
    if ((mods & ~Qt::KeypadModifier)==Qt::NoModifier && code>=Qt::Key_1 && code<=Qt::Key_9)
        return "Keys 1–9 are reserved for poses and drawing tools.";
    const QString text=key.toString(QKeySequence::PortableText);
    if (code<=0 || code==Qt::Key_unknown || text.isEmpty() ||
        QKeySequence::fromString(text,QKeySequence::PortableText)!=key)
        return "Choose a different key combination.";
    return {};
}

QStringList ShortcutMap::conflicts(int index,const QKeySequence &key) const {
    QStringList result;
    if (index<0 || index>=commands.size() || key.isEmpty()) return result;
    const auto &id=commands.at(index).id;
    for (const auto &other:commands)
        if (other.id!=id && other.keys.contains(key) && !separateModes(id,other.id))
            result.append(other.id);
    return result;
}

bool ShortcutMap::update(int index,const Bindings &keys) {
    if (commands.at(index).keys==keys) return false;
    commands[index].keys=keys;
    if (auto *action=actions.at(index).data()) action->setShortcuts(keys);
    return true;
}

bool ShortcutMap::set(int index,const Bindings &keys,bool replace) {
    const auto id=commands.at(index).id;
    // Restore can claim more than one key. Check every alias before editing,
    // then transfer just those keys and send a single preference notification.
    if (!replace) {
        for (const auto &key:keys)
            if (!conflicts(index,key).isEmpty()) return false;
    }
    bool modified=false;
    if (replace) {
        for (int i=0;i<commands.size();++i) {
            if (i==index || separateModes(id,commands.at(i).id)) continue;
            auto remaining=commands.at(i).keys;
            for (const auto &key:keys) remaining.removeAll(key);
            modified|=update(i,remaining);
        }
    }
    modified|=update(index,keys);
    if (modified && changed) changed();
    return true;
}

bool ShortcutMap::assign(int index,const QKeySequence &key,bool replace) {
    if (!problem(index,key).isEmpty()) return false;
    return set(index,key.isEmpty() ? Bindings{} : Bindings{key},replace);
}

bool ShortcutMap::reset(int index,bool replace) {
    if (index<0 || index>=commands.size()) return false;
    return set(index,commands.at(index).defaults,replace);
}

void ShortcutMap::resetAll() {
    bool modified=false;
    for (int i=0;i<commands.size();++i) modified|=update(i,commands.at(i).defaults);
    if (modified && changed) changed();
}

void ShortcutMap::save(QSettings &prefs) const {
    QJsonObject overrides;
    for (const auto &command:commands) {
        if (command.keys==command.defaults) continue;
        QJsonArray keys;
        for (const auto &key:command.keys) keys.append(key.toString(QKeySequence::PortableText));
        // An empty array is a deliberate unbinding, distinct from no override.
        overrides.insert(command.id,keys);
    }
    if (overrides.isEmpty()) prefs.remove(settingsKey);
    else prefs.setValue(settingsKey,QJsonDocument(overrides).toJson(QJsonDocument::Compact));
}

void ShortcutMap::load(QSettings &prefs) {
    const auto overrides=QJsonDocument::fromJson(prefs.value(settingsKey).toByteArray()).object();
    QVector<Bindings> next;
    for (int i=0;i<commands.size();++i) {
        const auto &command=commands.at(i);
        next.append(command.defaults);
        auto stored=overrides.value(command.id);
        if (stored.isUndefined() && command.id=="Export transparent video…")
            stored=overrides.value("Export transparent MOV…");
        if (!stored.isArray()) continue;
        const auto array=stored.toArray();
        if (array.size()>std::max<qsizetype>(1,command.defaults.size())) continue;
        Bindings keys;
        for (const auto item:array) {
            const auto text=item.toString();
            const auto key=QKeySequence::fromString(text,QKeySequence::PortableText);
            if (text.isEmpty() || key.toString(QKeySequence::PortableText)!=text ||
                !problem(i,key).isEmpty() || keys.contains(key) ||
                (array.size()>1 && !command.defaults.contains(key))) break;
            keys.append(key);
        }
        if (keys.size()==array.size()) next[i]=keys;
    }

    // Before Navigator existed, N was available to custom bindings. Defer
    // its new default until stale overrides have been resolved. An explicit
    // unbinding or a different Navigator shortcut still takes precedence.
    const int nav=indexOf("Navigator");
    const QKeySequence navKey(Qt::Key_N);
    const bool deferNav=nav>=0 && next.at(nav)==Bindings{navKey} && next.at(nav)==commands.at(nav).defaults;
    if (deferNav) next[nav].clear();

    // Resolve the complete proposed map so swaps survive a restart in any
    // registration order. A stale or conflicting override falls back to its
    // default, which can in turn reveal another stale override.
    bool restored;
    do {
        restored=false;
        for (int i=0;i<commands.size();++i) {
            if (next.at(i)==commands.at(i).defaults) continue;
            for (int j=0;j<commands.size();++j) {
                if (j==i || separateModes(commands.at(i).id,commands.at(j).id)) continue;
                const auto &other=next.at(j);
                if (std::any_of(next.at(i).cbegin(),next.at(i).cend(),
                                [&](const auto &key){return other.contains(key);})) {
                    next[i]=commands.at(i).defaults;
                    next[j]=commands.at(j).defaults;
                    restored=true;
                    break;
                }
            }
        }
    } while (restored);

    if (deferNav && std::none_of(next.cbegin(),next.cend(),[&](const Bindings &keys){return keys.contains(navKey);}))
        next[nav]=commands.at(nav).defaults;

    bool modified=false;
    for (int i=0;i<commands.size();++i) modified|=update(i,next.at(i));
    if (modified && changed) changed();
}

} // namespace cel
