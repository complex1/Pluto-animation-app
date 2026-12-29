#include "codex_bridge.h"
#include "codex_actions.h"
#include "symbols.h"
#include <QBuffer>
#include <QCryptographicHash>
#include <QDir>
#include <QTemporaryDir>
#include <QUuid>

namespace cel {
namespace {
QJsonObject failure(const QString &message) {
    return {{"ok",false},{"error",message}};
}

QDir workspace() {
    return QDir(qEnvironmentVariable("PLUTO_WORKSPACE",QDir::home().filePath("Pluto Studio")));
}

QString workspaceHash() {
    const auto path=workspace().canonicalPath().normalized(QString::NormalizationForm_C);
    return QString::fromLatin1(QCryptographicHash::hash(path.toUtf8(),QCryptographicHash::Sha256).toHex());
}

bool usableDirectory(const QString &path) {
    const QFileInfo entry(path);
    return entry.isAbsolute() && !entry.isSymLink() && QDir().mkpath(path);
}

bool usableWorkspace() {
    const auto root=workspace();
    return root.isAbsolute() && usableDirectory(root.absolutePath()) && usableDirectory(root.filePath("Projects")) &&
           usableDirectory(root.filePath("Assets"));
}

bool validProjectName(const QString &name) {
    return name.size()<=160 && name.size()>8 && name==name.trimmed() &&
           !name.startsWith('.') && name.endsWith(".celproj",Qt::CaseInsensitive) &&
           !name.contains('/') && !name.contains('\\') && !name.contains(':') &&
           std::none_of(name.cbegin(),name.cend(),[](QChar c){return c.category()==QChar::Other_Control;});
}

// Storage reads only manifest.json, previous.json and the objects directory.
// Refuse linked entries even if a workspace changes after the initial list.
bool safeToRead(const QString &path) {
    const QDir project(path), objects(project.filePath("objects"));
    if (!project.exists() || QFileInfo(path).isSymLink()) return false;
    for (auto file : {"manifest.json","previous.json"}) {
        QFileInfo entry(project.filePath(file));
        if (entry.isSymLink() || (entry.exists() && !entry.isFile())) return false;
    }
    if (QFileInfo(objects.path()).isSymLink()) return false;
    for (const auto &item:objects.entryInfoList(QDir::AllEntries|QDir::System|QDir::Hidden|QDir::NoDotAndDotDot))
        if (item.isSymLink() || !item.isFile()) return false;
    return true;
}

QJsonObject listWorkspace() {
    const auto root=workspace();
    QJsonArray projects;
    for (const auto &name:QDir(root.filePath("Projects")).entryList(QDir::Dirs|QDir::NoSymLinks|QDir::NoDotAndDotDot))
        if (validProjectName(name)) projects.append(name);
    const auto images=QDir(root.filePath("Assets")).entryList(
        {"*.png","*.jpg","*.jpeg"},QDir::Files|QDir::Readable|QDir::NoSymLinks);
    return {{"ok",true},{"workspaceHash",workspaceHash()},
            {"projects",projects},{"assets",QJsonArray::fromStringList(images)}};
}
}

bool CodexBridge::start(QString &error) {
    if (!usableWorkspace()) {
        error="Create a writable Pluto Studio folder with Projects and Assets subfolders, without symbolic links.";
        return false;
    }
    invalidate();
    return socket.start([this](const QJsonObject &request){return handle(request);},error);
}

void CodexBridge::invalidate() {
    epoch=QUuid::createUuid().toString(QUuid::WithoutBraces);
}

QString CodexBridge::token() const {
    // sequence also changes on an edit followed by Undo. A freshly installed
    // document has a new epoch even if the name and history counters match.
    return epoch+QString("/%1/%2/%3/%4/%5/%6/%7").arg(s.version).arg(s.sequence).arg(s.saved)
        .arg(s.project.doc.activeScene).arg(s.target.frame).arg(s.row().id).arg(s.target.art);
}

QJsonObject CodexBridge::result(bool details,int preview,const Document *draft) const {
    const auto &doc=draft?*draft:s.project.doc;
    auto answer=details ? codexSceneInfo(doc) : QJsonObject{};
    answer["ok"]=true;
    answer["token"]=token();
    answer["name"]=doc.name;
    answer["project"]=QFileInfo(s.path).fileName();
    answer["dirty"]=s.dirty();
    answer["frame"]=s.target.frame+1;
    answer["selectedLayer"]=s.row().id;
    answer["canUndo"]=!s.before.isEmpty();
    answer["canRedo"]=!s.after.isEmpty();
    if (details) answer["workspaceHash"]=workspaceHash();
    if (preview>=0) {
        auto size=doc.outputSize();
        if (size.width()>960 || size.height()>720)
            size=size.scaled(960,720,Qt::KeepAspectRatio).expandedTo({1,1});
        QBuffer png;
        png.open(QIODevice::WriteOnly);
        if (doc.imageAtSize(preview,size).save(&png,"PNG")) {
            answer["png"]=QString::fromLatin1(png.data().toBase64());
            answer["previewFrame"]=preview+1;
        } else {
            // A committed edit must never look like a failed transaction.
            answer["warning"]="Preview unavailable. Check the canvas before requesting more changes.";
        }
    }
    return answer;
}

QJsonObject CodexBridge::handle(const QJsonObject &q) {
    const auto op=q["op"].toString();
    if (op=="list" || op=="open" || op=="save_copy") {
        if (!usableWorkspace()) return failure("The Pluto Studio workspace is unavailable.");
        if (op=="list") return listWorkspace();
    }
    const auto reason=blocked();
    if (!reason.isEmpty()) return failure(reason);
    const auto &doc=s.project.doc;
    if (op=="status") return result(true);
    if (op!="preview" && q["token"].toString()!=token())
        return failure("The live canvas changed. Read status again and review the current scene before editing.");

    if (op=="preview" || op=="show" || op=="apply" || op=="rehearse") {
        const int frame=q.contains("frame") || op=="show" ? q["frame"].toInt() : s.target.frame+1;
        if (frame<1 || frame>doc.extent()) return failure("Frame is outside the active timeline.");
        if (op=="preview") return result(false,frame-1);
        if (op=="show") {
            showFrame(frame-1);
        } else {
            auto draft=doc;
            QString error;
            auto actions=q["actions"].toArray();
            if (q.contains("makeUnique")) {
                // Duplicate the enclosing rig first, then redirect only its
                // pose changes. Never commit a copy if any cue fails.
                const int id=q["makeUnique"].toInt(-1);
                int row=-1;
                for (int i=0;i<draft.layers.size();++i)
                    if (draft.layers.at(i).id==id) { row=i;break; }
                if (row<0) return failure("Choose a character placement in the active scene.");
                const auto source=draft.layers.at(row).instance.source;
                // A parent can start later than F1. Use a writable source
                // frame for isolation without changing the scene playhead.
                int authored=0;
                for (int parent=stackParent(draft.layers,row);parent>=0;parent=stackParent(draft.layers,parent))
                    if (const auto &loop=draft.layers.at(parent).playback)
                        authored=std::max(authored,loop->begin);
                Session temp{Project{draft,{},0},{row,authored,0},{},{},{},{}};
                const auto copy=symbolops::independent(temp);
                if (!copy) return failure(copy.error);
                for (int i=0;i<actions.size();++i) {
                    auto cue=actions.at(i).toObject();
                    if (cue["op"]!="set_pose" || cue["source"].toString()!=source)
                        return failure("All cues must target the selected character.");
                    cue["source"]=copy.id;
                    actions[i]=cue;
                }
                draft=std::move(temp.project.doc);
            }
            if (!applyCodexActions(draft,actions,error)) return failure(error);
            if (op=="rehearse") {
                auto reply=result(false,frame-1,&draft);
                reply["previewOnly"]=true;
                return reply;
            }
            // New artwork is inserted above the old rows. Keep the selected
            // layer by ID and give the whole request exactly one undo entry.
            auto dest=s.target;
            dest.frame=frame-1;
            for (int i=0;i<draft.layers.size();++i)
                if (draft.layers.at(i).id==s.row().id) {dest.row=i;break;}
            if (!s.commit(std::move(draft),dest)) return failure("Pluto rejected the edited document.");
            changed();
        }
    } else if (op=="undo" || op=="redo") {
        const bool back=op=="undo";
        if (back ? s.before.isEmpty() : s.after.isEmpty()) return failure("No history in that direction.");
        history(back);
    } else if (op=="new" || op=="open" || op=="save_copy") {
        if (op!="save_copy" && s.dirty())
            return failure("The canvas has unsaved work. Save it in Pluto or save a new copy before switching projects.");
        const auto name=q["project"].toString();
        if (op!="new" && !validProjectName(name))
            return failure("Use a project folder name ending in .celproj, without a path.");
        const QDir projects(workspace().filePath("Projects"));
        const auto path=projects.filePath(name);
        QString error;
        if (op=="new") {
            const auto title=q["name"].toString().trimmed();
            const QSize size(q["width"].toInt(),q["height"].toInt());
            const int fps=q["fps"].toInt(),frames=q["frames"].toInt();
            if (title.isEmpty() || title.size()>128 || !Document::supports(size,fps) || frames<1 || frames>MaxFrames)
                return failure("Use a project name, dimensions of 1–4096, 1–36 fps and 1–100000 frames.");
            install({Document::create(false,size,fps,title,frames),{},0}, {},true);
        } else if (op=="open") {
            if (!safeToRead(path)) return failure("Missing or linked project. Choose a local project from Projects.");
            auto project=load(path,error);
            if (!project) return failure(error);
            if (project->recovered) return failure("Open this recovery copy manually in Pluto.");
            install(std::move(*project),path,false);
        } else {
            if (QFileInfo::exists(path) || QFileInfo(path).isSymLink())
                return failure("Project already exists. Choose a new name for the copy.");
            QTemporaryDir temp(projects.filePath(".draft-XXXXXX"));
            if (!temp.isValid()) return failure(temp.errorString());
            Project project{doc,{},0};
            if (!save(temp.path(),project,error)) return failure(error);
            if (!QDir().rename(temp.path(),path)) return failure("Could not publish a new project folder.");
            temp.setAutoRemove(false);
            saved(std::move(project),path);
        }
    } else return failure("Unknown Pluto command.");
    invalidate();
    return result(false,s.target.frame);
}
}
