#pragma once
namespace {
inline void rigRendering() {
    const QSize size(320,256);
    auto doc=Document::create(false,size,24,"Sleeve test",48);
    Bone pivot{1,0,"Elbow",{140,96},{204,96}};
    pivot.rotation.keys={{0,Key{0}},{12,Key{90}}};
    Layer group{doc.nextId++,"Sleeve",true,false,{}};
    group.stack.group=true;
    group.skeleton=Skeleton{{pivot},{}};
    group.playback=GroupPlayback{0,13,0,Playback::Loop};
    Layer sleeve{doc.nextId++,"Cuff",true,false,{}};
    sleeve.stack.depth=1;
    VectorShape patch;
    patch.path.addRect(182,90,12,12);
    patch.fill=Qt::red;
    patch.stroke=Qt::transparent;
    sleeve.vectorArt=VectorArt{{patch}};
    sleeve.binding={BindMode::Smooth,{1}};
    sleeve.mesh=gridMesh({156,64,64,64},2,2);
    sleeve.mesh->offsets[4]={{0,{{0,0},Ease::Linear}},{12,{{12,0},Ease::Hold}}};
    doc.layers.prepend(sleeve);
    doc.layers.prepend(group);
    CHECK(doc.valid());
    const auto rest=doc.image(0),bent=doc.image(12);
    CHECK(rest.pixelColor(188,96)==Qt::red);
    // The rest center moves 12 px along the bone before turning 90 degrees.
    // Applying the same transform twice would put it to the left of the elbow.
    CHECK(bent.pixelColor(140,156)==Qt::red);
    for (auto point : {QPoint(140,144),QPoint(188,96),QPoint(80,96),QPoint(152,144)})
        CHECK(!bent.pixelColor(point).alpha());
    const auto scaled=doc.imageAtSize(12,size*2);
    CHECK(scaled.pixelColor(280,312)==Qt::red && !scaled.pixelColor(280,288).alpha());
    const auto middle=doc.image(6);
    CHECK(middle!=rest && middle!=bent);
    for (int f : {25,32,13,6,38,0,26,19,12}) {
        CHECK(rigFrame(doc,0,f)==f%13);
        CHECK(doc.image(f)==(f%13==0 ? rest : f%13==6 ? middle : bent));
    }
    // The parent transform is applied once after the local mesh and pose.
    auto shifted=doc;
    shifted.layers[0].motion.tracks[PositionX].base=23;
    CHECK(shifted.image(12).pixelColor(163,156)==Qt::red);
    CHECK(!shifted.image(12).pixelColor(140,156).alpha());
    auto invalid=doc;
    invalid.layers[1].binding.bones={77};
    CHECK(!invalid.valid());
    invalid.layers[1].binding.bones={1,1};
    CHECK(!invalid.valid());
    invalid=doc;
    invalid.layers[0].skeleton.reset();
    CHECK(!invalid.valid());
    invalid=doc;
    invalid.layers[0].mesh=sleeve.mesh;
    CHECK(!invalid.valid());
    invalid=doc;
    invalid.layers[1].mesh->triangles.front()[0]=74;
    CHECK(!invalid.valid());

    auto stage=Document::create(false,size,24,"Stage",48);
    stage.symbols.append({"arm",doc,size,24});
    Layer instance{stage.nextId++,"Arm",true,false,{}};
    instance.instance.source="arm";
    stage.layers.prepend(instance);
    CHECK(stage.valid() && stage.image(12)==bent && stage.image(32)==middle);
    QTemporaryDir dir;
    QString error;
    Project project{stage,{},0};
    CHECK(dir.isValid() && save(dir.path(),project,error));
    const auto reopened=load(dir.path(),error);
    CHECK(reopened && !reopened->legacy && !reopened->recovered);
    const auto &rows=reopened->doc.symbols.first().scene.layers;
    CHECK(rows[0].skeleton==group.skeleton && rows[1].binding==sleeve.binding && rows[1].mesh==sleeve.mesh);
    for (int f : {37,1,25,19,0,12,4,47}) CHECK(reopened->doc.image(f)==doc.image(f));

    // The nearest bone at the silhouette center is fixed. A rigid attachment
    // stays still while direct skinning lets the far end follow the second bone.
    auto two=Document::create(false,size,24,"Binding",24);
    Bone fixed{1,0,"Fixed",{80,64},{80,112}},drop{2,0,"Drop",{210,64},{210,112}};
    fixed.radius=drop.radius=30;
    drop.translation={{0,{{0,0}}},{12,{{0,60}}}};
    Layer ribbon{two.nextId++,"Ribbon",true,false,{}};
    patch.path=QPainterPath{};
    patch.path.addRect(72,80,136,16);
    ribbon.vectorArt=VectorArt{{patch}};
    ribbon.skeleton=Skeleton{{fixed,drop},{}};
    ribbon.binding.mode=BindMode::Rigid;
    two.layers.prepend(ribbon);
    CHECK(two.valid() && two.image(0)==two.image(12));
    const auto straight=two.image(0);
    two.layers[0].binding.mode=BindMode::Smooth;
    const auto curved=two.image(12);
    CHECK(curved.pixelColor(80,88)==Qt::red && curved.pixelColor(200,145)==Qt::red);
    CHECK(!curved.pixelColor(200,88).alpha() && curved!=straight);
    two.layers[0].binding.bones={1};
    CHECK(two.image(12)==straight);
    two.layers[0].binding={BindMode::Off,{}};
    CHECK(two.image(12)==straight);
}
}
