#include "project_folders.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <sqlite3.h>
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
    const auto top=folders.top();
    const auto store=library+"/Pluto Library",db=store+"/catalog.sqlite3",pool=store+"/Projects";
    CHECK(ProjectFolders().root()==library && ProjectFolders().top()==top && folders.accessible(top));
    CHECK(QFileInfo(db).isFile() && QDir(pool).exists());
    CHECK(!folders.setRoot(store,error) && !folders.setRoot(pool,error) && folders.top()==top);
    CHECK(!folders.accessible(other) && !folders.accessible(library+"/../Library"));
    CHECK(folders.createFolder(other,"Escaped",error).isEmpty() && !error.isEmpty());
    for (const auto &name:{"","   ",".","..",".hidden","a/b","a\\b","a:b","../bad","bad\nfile",
                           "Aux.txt","bad.","art.celproj","art.CELPROJ"})
        CHECK(folders.createFolder(top,name,error).isEmpty() && !error.isEmpty());

    const auto season=folders.createFolder(top,"  Season 1  ",error);
    CHECK(!season.isEmpty() && !QFileInfo::exists(library+"/Season 1") && error.isEmpty());
    CHECK(folders.createFolder(top,"season 1",error).isEmpty());
    const auto episode=folders.createFolder(season,"夜",error);
    CHECK(folders.accessible(episode) && folders.displayFolder(episode)=="Projects / Season 1 / 夜");
    CHECK(folders.parentFolder(episode)==season && folders.folderName(season)=="Season 1");
    CHECK(folders.destinations(season).size()==1 && folders.destinations().size()==3);
    CHECK(!folders.removeFolder(top,error) && !folders.removeFolder(season,error));
    CHECK(!folders.renameFolder(top,"Root",error));
    auto first=folders.contents(top,error).first();
    CHECK(!folders.moveItem(first,episode,error) && !folders.moveItem(first,season,error));
    CHECK(folders.renameFolder(season,"S'01",error));
    CHECK(folders.displayFolder(episode)=="Projects / S'01 / 夜");

    Project project{Document::create(false,{240,160},24,"Shot.CELPROJ",24),{},0};
    const auto path=folders.createProject(episode,project,error);
    CHECK(path==pool+"/"+project.id+".celproj" && error.isEmpty() && project.doc.name=="Shot");
    CHECK(project.revision==1 && !project.id.isEmpty() && matchesSavedManifest(path,project.manifestHash));
    CHECK(save(path,project,error) && project.revision==2);
    const auto hash=project.manifestHash;
    CHECK(folders.createProject(episode,project,error).isEmpty() && !error.isEmpty());
    CHECK(project.manifestHash==hash && project.revision==2 && matchesSavedManifest(path,hash));
    CHECK(!folders.accessible(path) && !folders.accessible(path+"/objects"));
    CHECK(!folders.setRoot(path+"/objects",error) && ProjectFolders().root()==library);
    CHECK(folders.createFolder(path,"Nested",error).isEmpty());
    CHECK(!folders.removeFolder(episode,error));
    CHECK(!folders.projectNameError(episode,"SHOT").isEmpty());
    CHECK(folders.suggestedName(episode,"Shot")=="Shot 2");
    const auto item=folders.contents(episode,error).first();
    CHECK(item.path==path && item.manifestHash==hash && item.folderId==episode);
    CHECK(folders.moveItem(item,top,error) && folders.folderForProject(path)==top);
    CHECK(!folders.moveItem(item,season,error)); // A stale row cannot move it again.
    CHECK(folders.contents(episode,error).isEmpty() && matchesSavedManifest(path,hash));
    const auto second=folders.createFolder(top,"Season 2",error);
    const auto clash=folders.createFolder(second,"Shot",error);
    CHECK(!folders.moveItem(folders.contents(top,error).last(),second,error));
    CHECK(folders.removeFolder(clash,error));
    CHECK(folders.moveItem(folders.contents(top,error).last(),second,error));
    CHECK(folders.moveItem(folders.contents(top,error).last(),episode,error));
    CHECK(ProjectFolders().displayFolder(second)=="Projects / S'01 / 夜 / Season 2");
    CHECK(folders.folderForProject(path)==second && matchesSavedManifest(path,hash));
    CHECK(QDir(pool).entryList(QDir::Dirs|QDir::NoDotAndDotDot).size()==1);
    CHECK(!QFileInfo::exists(library+"/S'01") && !QFileInfo::exists(store+"/Season 2"));

    // Real files, subdirectories and aliases supplied by the user are outside
    // the library namespace and must not be changed, shown or traversed.
    QFile existingFile(library+"/File.celproj");
    CHECK(existingFile.open(QIODevice::WriteOnly|QIODevice::NewOnly) && existingFile.write("original")==8);
    existingFile.close();
    CHECK(folders.contents(top,error).size()==1 && !folders.createFolder(top,"File",error).isEmpty());
    CHECK(existingFile.open(QIODevice::ReadOnly) && existingFile.readAll()=="original");
    existingFile.close();
    for (const auto &name:{"../Escape","Shot.celproj.celproj",".celproj"}) {
        project.doc.name=name;
        CHECK(folders.createProject(episode,project,error).isEmpty() && !error.isEmpty());
    }
    project.doc.name="Invalid";
    project.doc.fps=0;
    const auto entries=[&]{return QDir(pool).entryList(QDir::AllEntries|QDir::NoDotAndDotDot|QDir::Hidden);};
    const auto before=entries();
    CHECK(folders.createProject(episode,project,error).isEmpty() && !error.isEmpty());
    CHECK(before==entries() && project.manifestHash==hash && folders.contents(episode,error).size()==1);
#ifdef Q_OS_UNIX
    CHECK(QFile::link(other,library+"/Link"));
    CHECK(!folders.accessible(library+"/Link") && !folders.accessible(library+"/Link/Child"));
    CHECK(folders.createFolder(library+"/Link/Child","Escaped",error).isEmpty());
    CHECK(QDir().rename(pool,pool+"-old") && QFile::link(other,pool));
    CHECK(!folders.accessible(top) && folders.createFolder(top,"Escaped",error).isEmpty());
    CHECK(QFile::remove(pool) && QDir().rename(pool+"-old",pool));
    CHECK(QFile::rename(db,db+"-old") && QFile::link(db+"-old",db));
    CHECK(!folders.accessible(top) && !folders.setRoot(library,error));
    CHECK(QFile::remove(db) && QFile::rename(db+"-old",db));
#endif
    CHECK(fixture.rename("Library","Detached"));
    ProjectFolders offline;
    CHECK(offline.root()==library && !offline.accessible(top));
    CHECK(offline.createFolder(top,"Fail",error).isEmpty() && !QFileInfo::exists(library));
#ifdef Q_OS_UNIX
    CHECK(QFile::link(other,library));
    CHECK(!offline.accessible(top) && offline.createFolder(top,"Fail",error).isEmpty());
    CHECK(QFile::remove(library));
#endif
    CHECK(fixture.rename("Detached","Library") && offline.accessible(top));
    CHECK(offline.setRoot(other,error) && ProjectFolders().root()==other && !offline.accessible(episode));
    CHECK(!QFileInfo::exists(other+"/Season 1") && offline.contents(offline.top(),error).isEmpty());
    CHECK(fixture.rename("LibraryBackup","NewDrive") && fixture.rename("Library","LibraryBackup"));
    CHECK(!offline.accessible(offline.top())); // A different drive took the original path.
    CHECK(offline.setRoot(other,error) && offline.top()==top);
    const auto moved=offline.contents(second,error).first().path;
    CHECK(moved==other+path.mid(library.size()) && offline.folderForProject(moved)==second);
    const auto loaded=load(moved,error);
    CHECK(loaded && loaded->id==project.id && loaded->revision==2 && loaded->manifestHash==hash);
    const auto relocated=other+"/Pluto Library/catalog.sqlite3";
    sqlite3 *handle=nullptr;
    CHECK(sqlite3_open_v2(relocated.toUtf8().constData(),&handle,SQLITE_OPEN_READONLY,nullptr)==SQLITE_OK);
    sqlite3_stmt *statement=nullptr;
    CHECK(sqlite3_prepare_v2(handle,"SELECT count(*) FROM items WHERE folder=0 AND width=240 AND fps=24",-1,&statement,nullptr)==SQLITE_OK);
    CHECK(sqlite3_step(statement)==SQLITE_ROW && sqlite3_column_int(statement,0)==1);
    sqlite3_finalize(statement);
    sqlite3_close(handle);
    CHECK(QFile::rename(relocated,relocated+".backup"));
    CHECK(!offline.accessible(top) && !QFileInfo::exists(relocated)); // No silent reset.
    CHECK(offline.setRoot(other,error) && offline.top()!=top);
    CHECK(offline.contents(offline.top(),error).size()==1 && matchesSavedManifest(moved,hash));
    CHECK(offline.folderForProject(moved)==offline.top());
    CHECK(QFile::rename(relocated,relocated+".rebuilt"));
    QFile damaged(relocated);
    CHECK(damaged.open(QIODevice::WriteOnly) && damaged.write("invalid catalog")==15);
    damaged.close();
    CHECK(!offline.setRoot(other,error) && !error.isEmpty() && matchesSavedManifest(moved,hash));
    CHECK(damaged.open(QIODevice::ReadOnly) && damaged.readAll()=="invalid catalog");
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
