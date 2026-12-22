void checkRateMedia() {
    const FrameScale up{12,24,36},down{24,12,72};
    QString error;
    auto shot=Document::create(false,{32,32},12,"Dialogue",36);
    auto mouth=Document::create(false,shot.size,12,"Mouth",12);
    mouth.audio.append({"Voice",QByteArray(2*SampleRate,char(1)),0,0,SampleRate});
    shot.symbols.append({"mouth",mouth,shot.size,12});
    Layer link{shot.nextId++,"Face",true,false,{}};
    link.instance={"mouth",2,1,Playback::Loop,true};
    link.instance.inFrame=4;
    link.instance.outFrame=24;
    CHECK(placeTime(link.instance,{"Open",2,3},6,12,12));
    CHECK(placeTime(link.instance,{"Call",3,7,true},10,12,12));
    CHECK(placeTime(link.instance,{"Rest",0,1},12,12,12));
    CHECK(placeTime(link.instance,{"Blink",1,7},17,12,12));
    shot.layers.prepend(link);
    CHECK(shot.valid());
    const auto converted=changeFrameRate(shot,24,true,error);
    CHECK(converted && converted->valid() && converted->symbols.first().fps==12);
    const auto &clip=converted->layers.first().instance;
    CHECK(!clip.matchFrames && clip.offset==1 && clip.start==4 && clip.inFrame==8 && clip.outFrame==48);
    CHECK(validTime(clip) && clip.time.value(12).duration==1);
    CHECK(clip.time.value(20).duration==8 && clip.time.value(20).loop && !clip.time.contains(27));
    CHECK(actionFrame(clip,24)==0 && clip.time.value(45).endpoint && actionFrame(clip,45)==6);
    auto restored=clip;
    CHECK(removeTime(restored,24) && restored.time.value(27).endpoint && validTime(restored));
    CHECK(shot.mix(12)==converted->mix(24));
    CHECK(converted->mixRange(24,frameSample(8,24),1)==QByteArray(2,char(1)));

    // Changing the host cannot silently change an intentional speed override.
    auto other=shot.symbols.first();
    other.fps=24;
    CHECK(!retimeLayerMedia(link,up,error,&other) && !error.isEmpty());
    link.instance.mode=Playback::Freeze;
    CHECK(retimeLayerMedia(link,up,error,&other));
    link.instance={"mouth",0,0,Playback::Loop,true};
    other.scene.length=1;
    CHECK(retimeLayerMedia(link,up,error,&other) && link.audioMuted);

    link.instance={"mouth",0,0,Playback::Loop,false};
    CHECK(placeTime(link.instance,{"Start",0,1},0,24,24));
    CHECK(placeTime(link.instance,{"A",0,1},1,24,24));
    CHECK(placeTime(link.instance,{"B",1,2},2,24,24));
    const auto original=link.instance;
    CHECK(!retimeLayerMedia(link,down,error) && !error.isEmpty() && link.instance==original);

    Layer group{1,"Cycle",true,false,{}};
    group.stack.group=true;
    group.playback=GroupPlayback{2,6,20,Playback::Loop};
    CHECK(retimeLayerMedia(group,up,error));
    CHECK(group.playback->begin==4 && group.playback->end==12 && group.playback->until==40);
    group.playback=GroupPlayback{2,6,0,Playback::PingPong};
    CHECK(retimeLayerMedia(group,up,error));
    CHECK(group.playback->begin==4 && group.playback->end==11 && !group.playback->until);

    Layer movie{1,"Reference",true,false,{}};
    movie.video=VideoTrack{{16,16},{"a","b","c"},{3,5}};
    const auto frames=movie.video->frames;
    CHECK(retimeLayerMedia(movie,up,error) && movie.video->frames.size()==6);
    for (int f=0;f<6;++f) CHECK(movie.video->frames.at(f)==frames.at(f/2));
    CHECK(retimeLayerMedia(movie,down,error) && movie.video->frames==frames && movie.video->offset==QPoint(3,5));
    movie.video->frames.fill("same",MaxVideoFrames);
    CHECK(!retimeLayerMedia(movie,up,error) && !error.isEmpty());
}
