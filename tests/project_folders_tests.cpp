#include "project_folders.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <iostream>
#include <stdexcept>

using namespace cel;
namespace {
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error("Line "+std::to_string(__LINE__)+" " #expr); } while(false)

void exerciseFolders(QDir fixture) {
    QString error;
    const auto library=fixture.filePath("Library");
    const auto other=fixture.filePath("LibraryBackup");
    CHECK(fixture.mkdir("Library") && fixture.mkpath("LibraryBackup/Child"));
    ProjectFolders folders;
    CHECK(folders.root()==ProjectFolders::defaultRoot());
    CHECK(!folders.setRoot("Library",error) && !error.isEmpty());
    CHECK(!folders.setRoot(fixture.filePath("Missing"),error));
    CHECK(folders.setRoot(library,error) && error.isEmpty());
    CHECK(ProjectFolders().root()==library && folders.accessible(library));
    CHECK(!folders.accessible(other) && !folders.accessible(library+"/../Library"));
    CHECK(folders.createFolder(other,"Escaped",error).isEmpty() && !error.isEmpty());
    for (const auto &name:{"","   ",".","..",".hidden","a/b","a\\b","a:b","../bad","bad\nfile",
                           "Aux.txt","bad.","art.celproj","art.CELPROJ"})
        CHECK(folders.createFolder(library,name,error).isEmpty() && !error.isEmpty());

    const auto season=folders.createFolder(library,"  Season 1  ",error);
    CHECK(season==library+"/Season 1" && error.isEmpty());
    CHECK(folders.createFolder(library,"Season 1",error).isEmpty());
    const auto episode=folders.createFolder(season,"夜",error);
    CHECK(episode==season+"/夜" && folders.accessible(episode));
    Project project{Document::create(false,{240,160},24,"Shot.CELPROJ",24),{},0};
    const auto path=folders.createProject(episode,project,error);
    CHECK(path==episode+"/Shot.celproj" && error.isEmpty() && project.doc.name=="Shot");
    CHECK(project.revision==1 && !project.id.isEmpty() && matchesSavedManifest(path,project.manifestHash));
    CHECK(save(path,project,error) && project.revision==2);
    const auto hash=project.manifestHash;
    CHECK(folders.createProject(episode,project,error).isEmpty() && !error.isEmpty());
    CHECK(project.manifestHash==hash && project.revision==2 && matchesSavedManifest(path,hash));
    CHECK(!folders.accessible(path) && !folders.accessible(path+"/objects"));
    CHECK(!folders.setRoot(path+"/objects",error) && ProjectFolders().root()==library);
    CHECK(folders.createFolder(path,"Nested",error).isEmpty());

    CHECK(QDir(episode).mkdir("Existing.celproj"));
    QFile existingFile(episode+"/File.celproj");
    CHECK(existingFile.open(QIODevice::WriteOnly|QIODevice::NewOnly));
    CHECK(existingFile.write("original")==8);
    existingFile.close();
    for (const auto &name:{"Existing","File","../Escape","Shot.celproj.celproj",".celproj"}) {
        project.doc.name=name;
        CHECK(folders.createProject(episode,project,error).isEmpty() && !error.isEmpty());
    }
    CHECK(existingFile.open(QIODevice::ReadOnly) && existingFile.readAll()=="original");
    existingFile.close();
    CHECK(QDir(episode+"/Existing.celproj").isEmpty());
    project.doc.name="Invalid";
    project.doc.fps=0;
    const auto entries=[&]{return QDir(episode).entryList(QDir::AllEntries|QDir::NoDotAndDotDot|QDir::Hidden);};
    const auto before=entries();
    CHECK(folders.createProject(episode,project,error).isEmpty() && !error.isEmpty());
    CHECK(before==entries() && project.manifestHash==hash);

#ifdef Q_OS_UNIX
    CHECK(QFile::link(other,library+"/Link"));
    CHECK(!folders.accessible(library+"/Link") && !folders.accessible(library+"/Link/Child"));
    CHECK(folders.createFolder(library+"/Link/Child","Escaped",error).isEmpty());
    CHECK(QFile::link(other+"/Missing",library+"/Dangling"));
    CHECK(folders.createFolder(library,"Dangling",error).isEmpty());
#endif
    CHECK(fixture.rename("Library","Detached"));
    ProjectFolders offline;
    CHECK(offline.root()==library && !offline.accessible(library));
    CHECK(offline.createFolder(library,"Fail",error).isEmpty() && !QFileInfo::exists(library));
#ifdef Q_OS_UNIX
    CHECK(QFile::link(other,library));
    CHECK(!offline.accessible(library) && offline.createFolder(library,"Fail",error).isEmpty());
    CHECK(QFile::remove(library));
#endif
    CHECK(fixture.rename("Detached","Library") && offline.accessible(library));
    CHECK(offline.setRoot(other,error) && ProjectFolders().root()==other);
    CHECK(!offline.accessible(episode) && !QFileInfo::exists(other+"/Season 1"));
    const auto loaded=load(path,error);
    CHECK(loaded && loaded->id==project.id && loaded->revision==2 && loaded->manifestHash==hash);
}
}

int main(int argc,char **argv) {
    QCoreApplication app(argc,argv);
    QStandardPaths::setTestModeEnabled(true);
    try {
        QTemporaryDir temp;
        CHECK(temp.isValid());
        QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,temp.filePath("settings"));
        exerciseFolders(QDir(QFileInfo(temp.path()).canonicalFilePath()));
        return 0;
    } catch (const std::exception &error) {
        std::cerr<<error.what()<<'\n';
        return 1;
    }
}
