// Exercise the same conversion path as the editor against external PSDs.
#include "psd_document.h"
#include "store.h"
#include <QFileInfo>
#include <QGuiApplication>
#include <QTextStream>
using namespace cel;

int main(int argc,char **argv) {
    QGuiApplication app(argc,argv);
    const auto args=app.arguments();
    QTextStream out(stdout),err(stderr);
    if (args.size()<3 || args.size()>4) {
        err<<"Usage  psd_probe project.celproj output.psd [frame]  or  psd_probe input.psd layers.png\n";
        return 2;
    }
    const auto &input=args[1],&output=args[2];
    const bool importing=input.endsWith(".psd",Qt::CaseInsensitive);
    QString error;
    auto fail=[&](QString msg){err<<msg<<'\n';return 1;};
    if (QFileInfo::exists(output)) return fail("Choose a new output file.");
    if (!importing) {
        const auto project=load(input,error);
        if (!project || project->recovered) return fail(error);
        const int frame=args.value(3,"1").toInt()-1;
        auto encoded=psdFrame(project->doc,frame);
        out<<"Frame "<<frame+1<<"  "<<encoded.warnings.join("  ")<<'\n';
        if (encoded.layers.isEmpty()) return fail(encoded.layersError);
        if (!writePsd(output,encoded,error)) return fail(error);
    }
    const auto file=readPsd(importing?input:output,error);
    if (!file) return fail(error);
    const auto project=psdDocument(*file,false,"PSD check",error);
    if (!project) return fail(error);
    out<<file->size.width()<<" × "<<file->size.height()<<"  "<<file->layers.size()<<" rows\n";
    for (const auto &row:file->layers) {
        out<<QString(row.stack.depth*2,' ')<<row.name<<(row.stack.group?" /":"")<<"  "
           <<blendName(row.stack.blend)<<"  "<<qRound(row.opacity*100)<<"%"
           <<(row.visible?"":"  hidden")<<(row.locked?"  locked":"")<<(row.stack.clipped?"  clip":"")<<'\n';
    }
    for (const auto &notice:file->warnings) out<<notice<<'\n';
    auto layers=project->image(0);
    auto diff=comparePsd(layers,file->composite);
    out<<"Differences above 2/255  "<<diff.changed<<" pixels, maximum "<<diff.maximum<<"/255\n";
    if (importing && !layers.save(output,"PNG")) return fail("Unable to write PNG.");
    return 0;
}
