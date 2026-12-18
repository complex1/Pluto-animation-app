// Original vector scenery and paper lamps for the Lanterns example.
// All positions are in page pixels. The pan starts 72 px left of center.
void moonrise(Document &d) {
    Art a;
    a.box(-180,-120,1640,760,night);
    a.tint({0,0},{0,540},QColor("#0c1535"),QColor("#f4a77d"),
        {{.28,QColor("#174466")},{.61,QColor("#198ba1")},{.81,QColor("#69ced1")}});
    a.glow(912,192,500,alpha(frost,136));
    for (int i=0;i<180;++i) {
        const double x=r(0,1280),y=r(0,360),w=r(.35,1.65);
        if (i%10==0) {a.glow(x,y,14,alpha(frost,70));a.star(x,y,w*5,ivory);}
        else a.oval(x,y,w,w,alpha(i%3 ? frost : honey,r(65,236)));
    }
    const double x=919,y=185;
    a.glow(x,y,209,alpha(frost,138));
    a.glow(x,y,129,alpha(frost,168));
    a.oval(x,y,87,87,ivory);
    a.tint({x,y-76},{x+36,y+99},ivory,QColor("#8af2f0"),{{.58,QColor("#defff4")}});
    for(int i=0;i<28;++i) {
        const double t=r(-pi,pi),b=r(30,75),w=r(2,85-b);
        a.oval(x+std::cos(t)*b,y+std::sin(t)*b,w*.59,w*.51,alpha(QColor("#60bec5"),r(9,41)));
    }
    a.curve({836,210},{820,124},{902,73},{965,111},ivory,2.3);
    depth(add(d,"Moon · Winter pearl",std::move(a)),100);
    // Long illuminated clouds, drifting independently across the disk.
    Art cloud;
    auto wisp=[&](double x,double y,double w,double h) {
        cloud.place(x,y);
        Path path({0,0});
        path.cubicTo(w*.4,-h*.09,w*.24,-h*.79,w*.45,-h*.66);
        path.cubicTo(w*.63,-h*1.75,w*.78,0,w,0);
        cloud.draw(path,alpha(teal,90));
        cloud.tint({0,-h},{0,1},alpha(roof,172),alpha(frost,114));
        cloud.curve({.39*w,-.63*h},{.56*w,-.52*h},{.58*w,-1.5*h},{.7*w,-.58*h},alpha(frost,96),1.6);
        for(int k=0;k<4;++k) cloud.oval(r(.23,.82)*w,r(1,15),r(.05,.47)*w,r(.4,2.),alpha(frost,73));
    };
    wisp(580,214,323,13);wisp(930,243,521,40);wisp(35,286,344,24);
    wisp(-187,240,384,31);wisp(390,337,344,17);wisp(1058,130,456,28);
    auto &l=add(d,"Moonlit veils",std::move(cloud));
    depth(l,93);travel(l,PositionX,-37,37);

    // Distant crags. Broken contour catches cool rim light.
    Art cliffs;
    for(int i=0;i<2;++i) {
        Path p({-158,557});
        for(int j=-8;j<=73;++j) {
            const double x=j*20;
            const double y=397+i*44+std::sin(j*.52+i*5)*22+std::cos(j*.33)*21-
                std::pow(std::abs(x-650)/706,1.3)*103+r(-19,19);
            p.lineTo(x,y);
        }
        p.lineTo(1460,565);
        cliffs.draw(p,teal);
        cliffs.tint({0,283+i*45.},{0,526},i ? QColor("#164664") : QColor("#267f90"),
                    i ? QColor("#4396a6") : QColor("#95d9d0"));
    }
    for(int i=0;i<36;++i) {
        const double x=r(-87,1400),y=r(408,470);
        cliffs.oval(x,y,r(16,192),r(.9,3),alpha(frost,30));
    }
    depth(add(d,"Blue peaks",std::move(cliffs)),79);
}

void eaves(Art &a,double x,double y,double w,double h,QColor c) {
    // Upturned ends, curved ridge and a reflected sliver at the lip.
    Path p({x-w,y-h*.31});
    p.quadTo({x-w*.42,y-h*.04},{x-w*.28,y-h});
    p.lineTo(x+w*.28,y-h);
    p.quadTo({x+w*.42,y-h*.04},{x+w,y-h*.31});
    p.quadTo({x+w*.93,y+h*.10},{x+w*.42,y+h*.08});
    p.lineTo(x-w*.42,y+h*.08);
    p.quadTo({x-w*.93,y+h*.10},{x-w,y-h*.31});
    a.draw(p,c);
    a.curve({x-w,y-h*.31},{x-w*.43,y-h*.18},{x-w*.37,y-h*.68},{x-w*.28,y-h},alpha(teal,129),1.7);
    a.curve({x-w,y-h*.3},{x-w*.73,y+h*.17},{x+w*.73,y+h*.17},{x+w,y-h*.3},alpha(peach,144),1.);
}

void pagoda(Art &a,double x,double y,double width,int stories,QColor c) {
    a.place(x,y,width/100);
    a.box(-60,-80,120,82,c);
    for(int i=0;i<stories;++i) {
        const double w=96-i*9,b=-50-i*43;
        if (i+1<stories) a.box(-w*.54,b-31,w*1.08,34,c);
        for(int j=-3;j<=3;++j) {
            const double x=j*w*.124;
            a.box(x-w*.046,b+7,w*.09,15,r()>.18 ? honey : red);
            a.line({x,b+7},{x,b+22},alpha(wine,153),1.);
        }
        a.glow(0,b+9,w*.74,alpha(peach,64));
        a.box(-w*.68,b+28,w*1.36,2,peach);
        eaves(a,0,b,w,36,c);
        for(double side : {-1.,1.}) {
            a.line({side*w*.85,b-2},{side*w*.85,b+13},red,1.8);
            a.oval(side*w*.85,b+12,2,4,honey);
        }
    }
    const double top=-50-(stories-1)*43;
    a.poly({{-22,top-30},{0,top-79},{22,top-30}},c);
    a.line({-18.,top-36},{18.,top-36},peach,1.2);
    a.line({0,top-53},{0,top-103},c,3);
    for(int i=0;i<4;++i) a.oval(0,top-95+i*7,3+i,2,peach);
    a.matrix={};
}

void shore(Art &a,double start,double end,double base,double scale,QColor c) {
    for (double x=start;x<end;) {
        const double w=r(17,33)*scale,h=r(17,68)*scale,y=base-h;
        a.box(x-w,y,w*2,h,c);
        a.poly({{x-w*1.37,y},{x-w*.51,y-w*.54},{x+w*.6,y-w*.54},{x+w*1.27,y}},c);
        if (r()>.58) a.glow(x,y+9,w*1.38,alpha(peach,93));
        for (int j=-2;j<=2;++j) if(r()>.2) a.box(x+j*w*.34,y+4*scale,3*scale,6*scale,r()>.5 ? honey : peach);
        x+=w*1.77;
    }
}

void harbor(Document &d) {
    Art far;
    far.box(-150,493,1580,78,roof);
    shore(far,-150,1420,503,.69,roof);
    pagoda(far,708,503,39,3,roof);
    depth(add(d,"Old town",std::move(far)),63);
    Art sea;
    sea.box(-144,496,1580,332,teal);
    sea.tint({0,496},{0,752},QColor("#5cb3b3"),QColor("#101832"),
        {{.18,QColor("#257186")},{.57,QColor("#154262")}});
    sea.glow(927,514,196,alpha(frost,92));
    for(int i=0;i<228;++i) {
        const double y=r(499,760),x=r(-130,1410);
        sea.oval(x,y,r(5,63)*(y-390)/262,r(.45,1.9),alpha(i%3 ? ink : frost,r(17,77)));
    }
    for(int i=0;i<92;++i) {
        const double y=r(496,738),w=(y-439)/7;
        sea.oval(925+r(-w,w)*2.,y,r(3,w*1.21),r(.55,2.4),alpha(i%7 ? frost : ivory,315-y*.33));
    }
    depth(add(d,"Jade water",std::move(sea)),58);

    Art town;
    // A bridge with three open arches frames the silver water behind it.
    town.curve({-33,564},{172,543},{244,561},{452,528},ink,14);
    for (int i=0;i<3;++i) {
        const double x=i*142,y=556-i*7;
        town.curve({x,y+29},{x+13,y-15},{x+105,y-27},{x+142,y+19},ink,12);
        town.line({x,y},{x,y+38},ink,24);
    }
    town.box(419,526,165,18,ink);
    town.box(414,530,25,38,ink);
    town.curve({278,526},{348,512},{372,526},{425,508},wine,3);
    for(int i=0;i<10;++i) town.line({280.+i*16,526.-i*1.65},{280.+i*16,547.-i*1.65},ink,3);
    shore(town,441,584,529,.74,night);
    town.poly({{997,526},{1400,490},{1400,599},{991,551}},night);
    town.line({996,549},{1398,585},alpha(teal,120),3);
    shore(town,1035,1430,535,1.14,night);
    pagoda(town,1128,547,82,5,night);
    town.poly({{-145,486},{309,528},{336,577},{-145,646}},ink);
    shore(town,-135,305,567,1.25,ink);
    pagoda(town,187,570,96,4,ink);
    shore(town,-132,97,597,1.31,ink);
    for (int i=0;i<46;++i) {
        const double x=-150+i*32;
        if (x>610 && x<1040) continue;
        const double y=536+std::abs(x-723)*.00013*std::abs(x-723);
        town.oval(x,y,r(2,5),r(2,4),honey);
        town.glow(x,y,16,alpha(peach,146));
        for(int j=0;j<5;++j) town.oval(x+r(-10,10),y+r(5,116),r(3,15),r(.6,2),alpha(j%3 ? peach : honey,r(30,161)));
    }
    depth(add(d,"Pavilions · Copper roofs",std::move(town)),30);

    Art boats;
    for(int i=0;i<3;++i) {
        boats.place(i==0?700:i==1?396:899,i==0?614:i==1?654:549,i==0?1:i==1?.65:.4);
        boats.poly({{-85,-20},{-41,-12},{39,-12},{90,-22},{53,-1},{-46,2}},ink);
        boats.box(-35,-30,72,18,red);boats.box(-27,-30,54,15,honey);
        for(int j=-2;j<=2;++j) boats.line({j*11.,-34},{j*11.,-12},ink,2.5);
        eaves(boats,0,-31,49,14,ink);
        boats.curve({44,-13},{44,-48},{60,-52},{64,-34},ink,2.5);
        boats.oval(64,-28,5,8,honey);boats.glow(64,-28,30,alpha(peach,160));
        boats.oval(0,6,72,3,alpha(ink,142));boats.oval(50,2,58,1,frost);
        for(int j=0;j<18;++j) boats.oval(r(-29,34),r(8,60),r(1,16),r(.4,1.8),alpha(j%2 ? peach : honey,r(66,185)));
    }
    auto &river=add(d,"Ferries",std::move(boats));
    travel(river,PositionX,30,-30);
    depth(river,27);
}

void blossom(Art &a,double x,double y,double s) {
    Path petals;
    const double start=r(0,pi);
    for (int i=0;i<5;++i) {
        const P v(std::cos(start+i*2*pi/5),std::sin(start+i*2*pi/5));
        const auto z=P(-v.y(),v.x());
        Path p({x,y});
        p.cubicTo(P(x,y)+(v-z)*s*.58,P(x,y)+v*s+z*s*.63,P(x,y));
        petals.addPath(p);
    }
    petals.setFillRule(Qt::WindingFill);
    a.draw(petals,r()>.55 ? QColor("#dd5472") : QColor("#ff947a"));
    a.oval(x,y,s*.14,s*.14,honey);
}

void boughs(Document &d) {
    Art a;
    a.poly({{-156,-85},{279,-74},{130,21},{28,74},{-24,182},{-134,296}},ink);
    a.curve({-43,112},{74,0},{223,125},{360,-67},ink,22);
    a.curve({27,72},{165,33},{236,112},{346,-44},roof,3);
    a.curve({-97,133},{34,47},{68,126},{144,143},ink,10);
    a.curve({203,38},{218,97},{325,112},{410,10},ink,5);
    const P clusters[]={{-36,203},{75,125},{113,22},{188,77},{260,23},{320,61},{376,6}};
    for (auto p : clusters) {
        for(int i=0;i<24;++i) {
            const double x=p.x()+r(-91,61),y=p.y()+r(-46,46);
            const P tip(x+r(-40,40),y+r(-27,26));
            Path leaf({x,y});
            leaf.quadTo({x,tip.y()},tip);
            leaf.quadTo({tip.x(),y},{x,y});
            if (!leaf.isEmpty()) a.draw(leaf,r()>.81 ? roof : ink);
        }
        for(int j=0;j<13;++j) blossom(a,p.x()+r(-79,62),p.y()+r(-25,65),r(5,23));
    }
    // A nearer roof and strings of festival bulbs at the bottom edge.
    a.place(1304,710,1.35);
    a.box(-85,-88,211,200,ink);
    for(int i=0;i<5;++i) a.box(-73+i*29,-76,18,70,r()>.5 ? peach : fire);
    eaves(a,0,-100,214,80,ink);
    a.curve({-91,-116},{-139,-100},{-186,-117},{-215,-125},teal,3);
    for(int i=0;i<12;++i) a.line({i*14.-79,-110},{i*8.-46,-170},alpha(teal,68),1.4);
    for(double x : {-182.,-139.,-103.}) {
        a.line({x,-102},{x,-43},wine,3);
        a.oval(x,-64,10,15,fire);
        a.oval(x,-64,5,14,honey);
        a.glow(x,-64,35,alpha(peach,186));
    }
    a.matrix={};
    a.curve({-160,568},{53,674},{196,761},{490,754},ink,5);
    for(int j=0;j<11;++j) {
        const double x=-120+j*43.,y=748-.00068*(x-355)*(x-355);
        a.line({x,y-12},{x,y+16},ink,3.2);
        a.glow(x,y+23,35,alpha(peach,180));
        a.oval(x,y+21,8,13,peach);
        a.oval(x,y+24,6,9,ivory);
        a.line({x,y+33},{x,y+61},red,2);
    }
    add(d,"Plum bough · Eaves",std::move(a));
}

void floating(Art &a,double x,double y,double scale,double tilt) {
    a.place(x,y,scale,tilt);
    a.glow(0,0,122,alpha(peach,82));
    a.glow(0,16,70,alpha(fire,173));
    Path paper({-33,-36});
    paper.cubicTo({-33,-53},{33,-53},{33,-36});
    paper.quadTo({36,-2},{23,34});
    paper.quadTo({0,42},{-23,34});
    paper.quadTo({-36,-2},{-33,-36});
    a.draw(paper,peach,honey,1.5);
    a.tint({0,34},{0,-47},ivory,red,{{.35,honey},{.72,fire}});
    a.oval(0,34,23,5,fire);
    a.oval(0,34,21,4,ivory);
    if (scale>.35) {
        a.curve({-33,-36},{-28,-31},{28,-31},{33,-36},peach,1.8);
        for(double k : {-1.,1.}) {
            a.curve({k*20,-41},{k*24,-26},{k*17,27},{k*13,34},alpha(red,112),2);
            a.curve({k*18,35},{k*26,43},{k*14,48},{k*20,59},peach,2);
        }
        a.glow(0,26,40,alpha(honey,180));
        a.star(0,-10,12,ivory);
    }
    a.matrix={};
}

void distantLights(Document &d) {
    for(int j=0;j<3;++j) {
        Art lamps;
        for(int i=0;i<(j==0 ? 6 : 16);++i) {
            double x=r(83,1297),y=r(26,442);
            if (x>306 && x<580) x+=248;
            if (j==0) {x=104+x*.18;y=131+y*.35;}
            if (std::hypot(x-915,y-180)<117) y+=204;
            floating(lamps,x,y,r(.057,.195),r(-12,12));
        }
        if (j==0) {
            floating(lamps,252,237,.44,-11);
            floating(lamps,314,162,.23,7);
            floating(lamps,167,231,.31,-5);
        } else if (j==1) {
            floating(lamps,755,104,.52,-14);
            floating(lamps,92,330,.51,3);
            floating(lamps,1062,91,.49,-5);
            floating(lamps,681,269,.35,7);
            floating(lamps,568,444,.33,7);
        } else {
            floating(lamps,836,342,.87,8);
            floating(lamps,1206,185,.61,6);
            floating(lamps,622,145,.44,6);
        }
        auto &layer=add(d,QStringList{"Faint wishes","Island lights","Crosswind"}.at(j),std::move(lamps));
        travel(layer,PositionX,-47.-j*14,47.+j*14);
        travel(layer,PositionY,26.+j*26,-26.-j*26);
        depth(layer,57-j*16);
        if (!j) {
            auto blur=makeEffect(Fx::Blur);
            blur.name="Far focus";
            blur.params[0].keys={{0,Key{4,Ease::Sine}},{47,Key{1.8,Ease::Sine}},{N-1,Key{3}}};
            layer.effects.append(blur);
        }
    }
}

void print(Art &a) {
    // Waves in the lower third, clipped with the paper silhouette.
    for (int j=0;j<2;++j) for(int i=0;i<6;++i) {
        double x=-109+i*41.+21*j,y=58+j*16.;
        for(int k=0;k<4;++k) {
            const double w=20-k*4.;
            a.curve({x-w,y},{x-w,y-w*1.35},{x+w,y-w*1.35},{x+w,y},
                    alpha(k%2 ? honey : red,149),1.5);
        }
    }
    // A swept ivory crane with an extended neck and splayed pinions.
    const QColor feather("#fff6bf"),shadow("#fdb44a");
    a.oval(-7,-16,49,49,alpha(peach,110));
    Path wing({3,2});
    wing.cubicTo(-3,-19,-21,-39,-11,-76);
    wing.cubicTo(-25,-53,-27,-35,-18,-16);
    wing.quadTo(-32,-34,-29,-62);
    wing.quadTo(-41,-28,-11,-4);
    a.draw(wing,shadow);
    Path bird({52,-22});
    bird.cubicTo(40,-28,35,-27,30,-18);
    bird.cubicTo(24,-9,16,-4,5,-3);
    bird.cubicTo(-10,-38,-39,-34,-62,-61);
    bird.quadTo(-58,-44,-29,-30);
    bird.quadTo(-51,-38,-69,-48);
    bird.quadTo(-52,-25,-28,-23);
    bird.quadTo(-49,-27,-62,-31);
    bird.quadTo(-44,-13,-22,-15);
    bird.quadTo(-44,-15,-51,-19);
    bird.quadTo(-33,-4,-16,-7);
    bird.lineTo(-41,21);
    bird.lineTo(-19,13);
    bird.lineTo(-27,23);
    bird.quadTo(-14,16,-5,13);
    bird.cubicTo(19,10,29,-1,35,-16);
    bird.quadTo(38,-21,52,-22);
    a.draw(bird,feather);
    a.poly({{46,-24},{67,-21},{46,-20}},wine);
    a.oval(39,-22,1.6,1.6,ink);
    a.curve({32,-21},{35,-26},{40,-27},{45,-25},red,2.5);
    a.curve({3,-1},{-4,-13},{-15,-23},{-32,-30},shadow,1.2);
    for (P s : {P(36,-50),P(-34,26),P(17,16),P(50,3)}) a.star(s.x(),s.y(),6,ivory);
}

void hero(Document &d) {
    const P pivot{450,262};
    Art back;
    back.place(pivot.x(),pivot.y());
    back.glow(0,11,154,alpha(fire,59));
    back.glow(0,50,132,alpha(honey,72));
    for(int i=0;i<45;++i) {
        double x=r(-129,138),y=r(-108,187);
        if (i%9==0) back.star(x,y,r(3,11),ivory);
        else back.oval(x,y,1.2,r(1.2,3.7),alpha(honey,r(86,230)));
    }
    add(d,"Embers",std::move(back),1);
    Art paper;
    paper.place(pivot.x(),pivot.y());
    Path skin({-85,-86});
    skin.cubicTo(-87,-121,87,-121,85,-86);
    skin.cubicTo(91,-25,79,50,59,92);
    skin.cubicTo(20,103,-20,103,-59,92);
    skin.cubicTo(-79,50,-91,-25,-85,-86);
    paper.draw(skin,peach);
    paper.tint({0,89},{8,-112},ivory,QColor("#b5193f"),
        {{.25,honey},{.52,peach},{.78,fire}});
    add(d,"Silk · Clipping base",std::move(paper),1);

    Art design;
    design.place(pivot.x(),pivot.y());
    design.box(-90,-113,180,214,none);
    design.tint({-86,0},{86,0},alpha(wine,195),alpha(red,213),
        {{.19,alpha(red,80)},{.42,alpha(honey,12)},{.67,alpha(honey,15)},{.8,alpha(fire,95)}});
    for(int i=0;i<22;++i) {
        const double y=-82+i*8.;
        design.curve({-88,y},{-47,y+11},{47,y+11},{88,y},alpha(red,58),1.1);
    }
    for(double k : {-1.,1.}) {
        design.curve({k*66,-112},{k*74,-55},{k*68,45},{k*42,100},alpha(wine,126),4);
        design.curve({k*62,-112},{k*70,-55},{k*64,45},{k*38,100},alpha(honey,189),2);
        design.poly({{k*16,-113},{k*18,-20},{k*12,100},{k*10,100},{k*15,-110}},alpha(fire,48));
    }
    print(design);
    design.glow(0,92,82,alpha(ivory,222));
    design.curve({-90,-92},{-58,-68},{58,-68},{90,-92},alpha(honey,190),3.6);
    design.curve({-90,-98},{-58,-74},{58,-74},{90,-98},alpha(wine,117),3);
    design.curve({-88,65},{-24,83},{24,83},{88,65},alpha(red,150),3.4);
    add(d,"Gilded crane · Stencil",std::move(design),1).stack.clipped=true;

    Art trim;
    trim.place(pivot.x(),pivot.y());
    trim.draw(skin,none,peach,2.4);
    trim.oval(0,91,59,10,wine);
    trim.oval(0,92,55,8,peach);
    trim.oval(0,92,49,6,ivory);
    trim.line({-41,94},{0,107},wine,2);
    trim.line({41,94},{0,107},wine,2);
    trim.oval(0,106,12,4,fire);
    trim.glow(0,100,61,alpha(peach,226));
    trim.glow(0,100,32,ivory);
    Path flame({-5,104});flame.quadTo({-9,91},{5,77});flame.quadTo({3,90},{6,103});
    trim.draw(flame,ivory);
    for (double k : {-1.,1.}) {
        trim.curve({k*51,93},{k*61,119},{k*31,128},{k*43,163},red,4.7);
        trim.curve({k*50,95},{k*60,118},{k*30,128},{k*42,161},honey,1.8);
        trim.oval(k*45,126,5,7,peach);
        trim.oval(k*45,126,3,4,honey);
        trim.poly({{k*43,153},{k*47,176},{k*41,169},{k*39,178},{k*38,154}},fire);
    }
    add(d,"Flame · Silk knots",std::move(trim),1);
    Layer group{d.nextId++,"Crane · Paper lantern",true,false,{}};
    group.stack.group=true;
    group.motion.tracks[PivotX].base=pivot.x()-640;
    group.motion.tracks[PivotY].base=pivot.y()-360;
    travel(group,PositionX,-150,150);
    travel(group,PositionY,136,-136);
    group.motion.tracks[Rotation].keys={{0,Key{-8,Ease::Sine}},{32,Key{5,Ease::Sine}},
        {62,Key{-10,Ease::Sine}},{N-1,Key{4}}};
    auto grade=makeEffect(Fx::Adjustments);
    grade.name="Firelight";
    grade.params[0].keys={{0,Key{-11,Ease::Sine}},{47,Key{3,Ease::Sine}},{N-1,Key{14}}};
    grade.params[1].base=12;
    grade.params[2].keys={{0,Key{-9,Ease::Sine}},{23,Key{3,Ease::Sine}},
        {47,Key{0,Ease::Sine}},{76,Key{7,Ease::Sine}},{N-1,Key{2}}};
    auto glow=makeEffect(Fx::Shadow);
    glow.name="Amber halo";
    glow.color=QColor("#ff6c29");
    glow.params[0].base=0;glow.params[1].base=4;
    glow.params[2].base=32;
    glow.params[3].keys={{0,Key{42,Ease::Sine}},{47,Key{82,Ease::Sine}},{N-1,Key{58}}};
    group.effects={grade,glow};
    d.layers.prepend(group);
}
void festival(Document &d) {
    distantLights(d);
    boughs(d);
    hero(d);
}
