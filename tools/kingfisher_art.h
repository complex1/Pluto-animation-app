// Original Morning on the river illustration. Each sheet of pastel is
// generated in the same 1280 × 720 drawing space used by the editor.
void landscape(Document &doc) {
    Paint p;
    auto sky=wash({280,0},{300,460},C("#ffa384"),cream);
    sky.setColorAt(.57,C("#ffe39f"));
    p.pen.fillRect(p.canvas.rect(),sky);
    for (int i=0;i<137;++i) {
        const P c(r(0,1280),r(0,380));
        p.pastel(c,c+P(r(70,440),r(-40,8)),r(8,60),alpha(i%4 ? cream : blush,r(10,55)),1);
    }
    p.finishMarks();
    p.glow({855,135},370,alpha(light,200));
    p.oval({855,135},84,84,C("#fffdd8"));
    p.glow({855,135},142,alpha(light,124));
    for (int j=0;j<22;++j) {
        const P a(r(80,1190),r(24,241));
        p.mark(a,a+P(r(70,340),-5),r(2,9),alpha(light,r(66,134)),-4);
    }
    // Far, sun-warmed slopes and successive blue-green stands of pines.
    const C ridges[]={C("#f59d76"),C("#a8bd91"),C("#60a89a"),C("#287e78"),C("#135964")};
    for (int j=0;j<5;++j) {
        Path ridge(P(-6,405));
        auto yAt=[j](double x) {
            return 253+36*j-std::abs(x-795)*(.15+.014*j)+
                   20*std::sin(x/113.+j*4)+21*std::cos(x/64.+j*.9)+8*std::sin(x/22.+j*2);
        };
        for (double x=-4;x<1290;x+=4) ridge.lineTo(x,yAt(x)+r(-4,4));
        ridge.lineTo(1290,442);ridge.lineTo(-6,442);ridge.closeSubpath();
        p.fill(ridge,wash({620,221.+28*j},{610,452},ridges[j],blend(ridges[j],cream,.47)));
        p.clip(ridge);
        for (int i=0;i<117;++i) {
            const double x=r(0,1290);
            const auto point=P(x,yAt(x)+r(-22,50));
            p.pastel(point,point+P(r(-40,5),r(10,80)),r(3,18),alpha(i%2 ? cream : ridges[j],60));
        }
        p.release();
        if (j>=2) for (double x=0;x<1300;x+=r(1.4,8)) {
            const double h=r(5,22)*(j-1)*(.24+std::abs(x-780)/450);
            const P a(x,yAt(x)+7);
            p.mark(a,a-P(r(-1,2),h),h*r(.052,.18),blend(ridges[j],cream,r(.04,.29)));
        }
    }
    auto river=wash({0,393},{0,720},C("#98dfb6"),C("#075966"));
    river.setColorAt(.38,C("#3fb7ae"));river.setColorAt(.73,C("#118d91"));
    p.pen.fillRect(QRect(0,390,1280,330),river);
    p.glow({845,375},416,alpha(cream,138));
    p.glow({824,392},168,alpha(cream,174));
    p.pen.save();p.pen.setClipRect(QRect(0,390,1280,330));
    for (int i=0;i<238;++i) {
        const P a(r(-40,1280),r(390,720));
        p.pastel(a,a+P(r(35,174),r(-5,5)),r(4,23),alpha(i%4 ? mint : pine,r(20,70)));
    }
    p.finishMarks();
    for (int i=0;i<970;++i) {
        const double x=r(0,1280),y=r(392,720),w=r(2,74)*(y-316)/285.;
        const bool bright=std::abs(x-829)<r(15,194);
        const C tint=bright ? (i%2 ? light : gold) : (i%3 ? mint : lake);
        p.mark({x-w,y},{x+w,y+r(-1.5,1.5)},r(.7,3.3),alpha(tint,r(35,185)));
    }
    p.pen.restore();
    // Paint the banks on the same sheet as the water.
    for (int side=0;side<2;++side) {
        const int s=side ? -1 : 1;
        const double edge=side ? 1280 : 0;
        for (int i=0;i<17;++i) {
            const double x=r(10,side ? 213 : 317),y=426-x*.14;
            p.oval({edge+s*x,y},r(32,86),r(13,37),blend(pine,lake,r()));
            p.mark({edge+s*x-45,y+7},{edge+s*x+62,y+4},r(2,7),alpha(jade,180));
        }
        for (int i=0;i<118;++i) {
            const double x=r(0,side ? 147 : 277);
            const P a(edge+s*x,419-x*.12);
            p.mark(a,a+P(r(-25,23),-r(12,114)),r(1,4),blend(pine,lime,r(0,.68)),r(-10,8));
        }
    }
    raster(doc,"Sunrise · Willow lake",p,10);
    Paths ripple;
    for (int i=0;i<258;++i) {
        const P a(r(36,1256),r(399,708));
        const double w=r(2,44);
        ripple.add(leafPath(a-P(w,0),a+P(w,0),r(1,3)),alpha(i%3 ? mint : light,r(60,193)));
    }
    auto &water=vectorRow(doc,"Current · Broken light",ripple);
    keys(water,PositionX,{{0,-24},{95,24}},Ease::Linear);
    keys(water,Opacity,{{0,74},{18,47},{36,96},{52,55},{65,98},{80,62},{95,86}});
    Paths glints;
    for (int i=0;i<76;++i) {
        const P a(r(641,989),r(399,680));
        glints.glint(a,r(2,10),alpha(light,r(92,232)));
    }
    auto &sun=vectorRow(doc,"Current · Glitter",glints);
    keys(sun,PositionX,{{0,24},{95,-20}},Ease::Linear);
    keys(sun,Opacity,{{0,15},{15,100},{26,25},{40,76},{63,30},{76,100},{95,47}});
}

void sprig(Paint &p,P a,P b,double h,C c,double bend=0) {
    const auto v=b-a,n=P(-v.y(),v.x())/std::hypot(v.x(),v.y());
    const auto mid=(a+b)*.5+n*bend*.75;
    const auto shape=leafPath(a,b,h,bend);
    p.fill(shape,wash(a,b,c,blend(c,lime,.24)));
    p.clip(shape);
    p.poly({a,b,b+n*h*2,a+n*h*2},alpha(pine,90));
    if (h>10) {
        p.pastel(mid-.35*v,mid+.48*v,h,alpha(ice,50),3);
        for (int j=0;j<8;++j) {
            const double t=(j+2)/12.;
            const auto u=a+t*v+n*bend*3*t*(1-t);
            p.mark(u,u+v*.13+n*h*.73,1,alpha(mint,89));
            p.mark(u,u+v*.12-n*h*.68,.8,alpha(lime,100));
        }
    }
    p.release();
    p.sweep(a,a+v*.29+n*bend,b-v*.29+n*bend,b,alpha(mint,111),std::clamp(h*.066,.65,2.));
}

void blossom(Paint &p,P center,double size,double turn,bool white=false) {
    const C edge=white ? light : C("#ffcead"),core=white ? blush : C("#ff6763");
    for (int j=0;j<5;++j) {
        const auto v=radial(size*r(.88,1.05),turn+2*pi*j/5);
        const P w(-v.y(),v.x());
        Path petal(center);
        petal.cubicTo(center+.48*v-.24*w,center+.97*v-.73*w,center+v-.17*w);
        petal.quadTo(center+v,center+.87*v);
        petal.quadTo(center+v,center+v+.13*w);
        petal.cubicTo(center+.97*v+.61*w,center+.41*v+.26*w,center);
        p.fill(petal,wash(center,center+v,core,edge));
        p.sweep(center,center+.24*v-.11*w,center+.42*v-.17*w,center+.76*v-.23*w,alpha(terra,110),size*.037);
        p.mark(center+.38*v+.13*w,center+.83*v+.24*w,size*.035,alpha(light,145));
        for (int k=0;k<5;++k) p.oval(center+r(.23,.69)*v+r(-.14,.14)*w,r(.35,1.3),.7,alpha(cream,180));
    }
    p.oval(center,size*.2,size*.2,terra);
    for (int j=0;j<14;++j) {
        auto end=center+radial(size*r(.14,.48),turn+j*2*pi/14);
        p.line(center,end,cream,.84);p.oval(end,1.55,1.45,gold);
    }
}

void orchard(Document &doc) {
    Paint p;
    const C bark("#483044"),shadow("#27263c"),rust("#a44c43"),lit("#f18255");
    // Fork at the right end carries new shoots. Set amber rim light against
    // the shaded blue-purple underside and echo the blue of the wing.
    auto twig=[&](P a,P b,P c,P d,double size) {
        p.sweep(a,b,c,d,bark,size);
        p.sweep(a-P(0,size*.31),b-P(0,size*.31),c,d,rust,size*.42);
    };
    twig({798,475},{979,440},{1092,420},{1192,339},9);
    twig({941,449},{970,429},{1011,391},{1015,333},6);
    twig({1012,415},{1075,425},{1124,420},{1190,413},4);
    twig({995,398},{1020,374},{1045,371},{1054,354},4);
    twig({106,562},{215,460},{176,393},{225,294},13);
    twig({186,394},{221,343},{266,366},{310,318},6);
    twig({182,412},{180,367},{129,363},{106,315},5);
    twig({166,477},{278,387},{284,437},{356,379},6);
    Path wood({-30,590});
    wood.cubicTo(192,469,311,477,499,473);
    wood.cubicTo(702,468,708,500,973,436);
    wood.quadTo(903,475,810,487);
    wood.cubicTo(692,505,563,501,467,514);
    wood.cubicTo(193,555,104,670,-30,704);
    p.fill(wood,wash({388,458},{421,557},rust,shadow));
    p.clip(wood);
    for (int i=0;i<300;++i) {
        const double x=r(-36,927),y=481+std::pow(std::max(0.,500-x),2)*.0005+r(-44,65);
        const double slope=std::min(0.,(x-447)*.001);
        const P a(x,y),b=a+P(1,slope)*r(20,187);
        p.pastel(a,b,r(3,21),alpha(i%3==0 ? bark : (i%3==1 ? lit : shadow),r(28,153)),i%2 ? 2 : 3);
    }
    p.release();
    p.sweep({-30,590},{192,469},{311,477},{499,473},lit,4);
    p.sweep({499,473},{702,468},{708,500},{973,436},lit,3);
    for (int k=0;k<84;++k) {
        const double x=r(0,832),h=(x<444 ? std::pow(444-x,2)*.00055 : 0);
        const double y=481+h+r(0,12);
        if (x>468 && x<677) continue;
        p.mark({x,y},{x+r(15,67),y-std::max(0.,400-x)*.058},r(1.4,8),blend(bark,shadow,r()),r(-3,4));
    }
    // Low patches of moss and a handful of shelf mushrooms.
    for (int i=0;i<136;++i) {
        const double x=r(25,388),y=473+std::pow(440-x,2)*.00054+r(-3,11);
        p.oval({x,y},r(4,23),r(1,8),blend(pine,lime,r(.1,.98)),-15);
    }
    for (int i=0;i<6;++i) {
        const double x=110.+40*i,y=533+std::pow(380-x,2)*.00073,w=r(6,28);
        p.oval({x,y},w,w*.33,apricot,-14);
        p.oval({x,y-4},w,w*.36,blend(terra,blush,r()),-14);
    }
    for (auto a : {P(213,315),P(191,364),P(256,351),P(159,364),P(265,419),P(1020,391),P(1121,396),P(969,443)}) {
        for (int i=0;i<4;++i) {
            const auto v=radial(r(39,101),r(-3.6,1.));
            sprig(p,a,a+v,r(8,23),blend(pine,lime,r(.1,.95)),r(-14,15));
        }
    }
    for (auto a : {P(90,503),P(209,488),P(295,503),P(809,492),P(919,450),P(1020,411),P(738,494)}) {
        for (int i=0;i<4;++i) {
            const auto v=radial(r(50,122),r(-.4,3.68));
            sprig(p,a,a+v,r(11,24),blend(pine,jade,r(.0,.95)),r(-19,15));
        }
    }
    for (auto a : {P(222,300),P(258,356),P(193,374),P(106,315),P(313,322),P(352,384),
                    P(911,454),P(1190,341),P(1147,422),P(1047,364),P(1012,345),P(812,483)}) {
        for (int i=0;i<4;++i) {
            const auto b=a+radial(r(18,48),r(0,pi*2));
            p.line(a,b,bark,1.7);
            p.oval(b,7,10,blend(terra,blush,r()),r(0,180));
            p.oval(b-P(2,1),4,6,apricot);
        }
        blossom(p,a,r(14,23),r(0,pi),true);
    }
    blossom(p,{266,420},41,1.4);blossom(p,{151,448},27,.43,true);
    blossom(p,{217,402},34,.1);blossom(p,{190,312},26,.3);
    blossom(p,{1043,413},43,1.3);blossom(p,{983,432},27,1.1,true);
    blossom(p,{1100,390},29,.47);blossom(p,{878,477},31,.28);
    raster(doc,"Peach tree · Flowering limb",p,12);
}

void framing(Document &doc) {
    Paint p;
    // Silhouettes frame the bird without boxing in the sunlit beak.
    auto frond=[&](P a,P b,double width,C color) {
        p.sweep(a,(a*3+b)/4,(a+b*2)/3,b,dark,width*.13);
        for (int i=0;i<7;++i) {
            const double u=i*.13;
            const auto mid=a*(1-u)+b*u;
            const double ang=std::atan2(b.y()-a.y(),b.x()-a.x());
            for (double s : {1.,-1.}) {
                const auto v=radial(width*r(2.7,4.2)*(1-u*.41),ang+s*r(.67,1.5));
                const auto tone=blend(color,r()>.5 ? lime : jade,r(.1,.65));
                sprig(p,mid,mid+v,width*r(.63,1.25)*(1-u*.5),tone,r(-1.,1.)*width);
            }
        }
    };
    for (auto a : {P(0,25),P(170,11),P(1115,0),P(1278,88),P(70,712),P(1210,707)}) {
        for (int i=0;i<16;++i) {
            const auto b=a+radial(r(28,164),r(0,pi*2));
            const double w=r(20,87),h=r(20,61);
            const auto tone=blend(dark,pine,r());
            for (int j=0;j<8;++j) {
                const auto v=radial(1,i+j*pi/4);
                p.mark(b,b+P(v.x()*w,v.y()*h),h*.48,tone,j%2 ? 6 : -6);
            }
        }
    }
    frond({0,220},{269,-15},45,dark);
    frond({-68,103},{105,280},30,pine);
    frond({0,-94},{306,64},41,pine);
    frond({199,-21},{418,44},20,lake);
    frond({1172,-102},{1040,97},31,jade);
    frond({1330,32},{1133,229},37,pine);
    frond({1051,-41},{1243,345},31,dark);
    frond({20,796},{142,494},46,dark);
    frond({1278,806},{1130,493},45,dark);
    frond({1241,615},{947,704},40,pine);
    frond({25,700},{311,671},33,pine);
    // Taper each stem with a curling terminal leaf.
    sprig(p,{102,277},{128,319},12,jade,9);
    sprig(p,{302,60},{329,109},12,pine,-9);
    sprig(p,{380,32},{448,53},14,jade,-12);
    sprig(p,{401,39},{455,20},10,lime,7);
    sprig(p,{1078,57},{954,106},31,lake,15);
    sprig(p,{1061,71},{997,181},31,pine,30);
    sprig(p,{1074,60},{1053,188},26,jade,-20);
    sprig(p,{1140,222},{1098,246},15,jade,8);
    sprig(p,{1233,327},{1233,410},16,pine,-9);
    sprig(p,{133,517},{185,470},20,lake,-17);
    sprig(p,{1143,521},{1082,479},19,pine,11);
    sprig(p,{1149,530},{1146,472},15,jade,-17);
    sprig(p,{953,702},{891,713},16,pine,-8);
    sprig(p,{292,673},{367,637},18,lake,-10);
    sprig(p,{300,673},{377,692},18,jade,-13);
    for (auto a : {P(76,120),P(233,68),P(1222,143),P(1124,75),P(1155,645),P(213,678)}) {
        for (int j=0;j<5;++j)
            blossom(p,a+radial(r(26,66),r(0,2*pi)),r(12,24),r(0,2*pi),j%3);
        blossom(p,a,r(33,56),r(0,2*pi));
    }
    for (int i=0;i<145;++i) {
        const auto a=P(r(0,1280),r(0,720));
        if ((a.x()>243 && a.x()<1068) || (a.y()>160 && a.y()<487)) continue;
        p.oval(a,r(1,5),r(2,4),alpha(gold,r(75,209)));
    }
    auto &frame=raster(doc,"Canopy · Peach blossom",p,14);
    pivot(frame,{66,688});
    keys(frame,Rotation,{{0,-.29},{28,.47},{59,-.16},{78,.15},{95,-.3}});
    keys(frame,PositionX,{{0,8},{95,-7}},Ease::Linear);
}

void feathers(Paint &p,const Path &mask,P a,P b,double direction,int count,C shine,C shade,double length) {
    p.clip(mask);
    for (int i=0;i<count;++i) {
        const P t(r(a.x(),b.x()),r(a.y(),b.y()));
        const auto e=t+radial(length*r(.52,1.42),direction+r(-.29,.29));
        p.pastel(t,e,r(1.7,length*.43),alpha(i%3 ? shine : shade,r(27,161)));
        if(i%3==0) p.mark(t,e,r(.4,2.2),alpha(shine,r(80,217)),r(-3,3));
    }
    p.release();
}

void bird(Document &doc) {
    // The toes stay on the perch as the body leans and the bird glances
    // toward the stream. The head, eye, crest and wing inherit that lean.
    Paint legs;
    for (int i=0;i<2;++i) {
        const P foot(i ? 552 : 610,i ? 476 : 479),knee=foot-P(i ? 19 : 26,65);
        legs.line(knee,foot,wine,15);legs.line(knee,foot,terra,10);
        legs.line(knee+P(4,0),foot+P(4,-4),apricot,3);
        legs.sweep(foot,foot-P(7,9),foot-P(22,6),foot-P(25,-4),wine,6);
        for (int j=0;j<3;++j) {
            const P toe=foot+P(33-j*11,6+j*3);
            legs.sweep(foot,foot+P(16,-9),toe-P(1,17),toe,wine,10);
            legs.sweep(foot,foot+P(10,-10),toe-P(1,14),toe,blush,6);
            legs.sweep(foot,foot+P(11,-11),toe-P(3,16),toe-P(1,6),gold,2);
            legs.mark(toe-P(0,4),toe+P(-4,10),3,dark,-1);
        }
    }
    raster(doc,"Feet · Vermilion",legs,9);
    Paint tail;
    for (int j=0;j<5;++j) {
        const P a(461.+j*10,326.+j*9),b(258.+j*18,479.+j*8);
        const auto shape=leafPath(a,b,23,4);
        tail.fill(shape,wash(a,b,azure,j%2 ? teal : navy));
        tail.mark(a,b,2,pool,4);
        feathers(tail,shape,b-P(9,172),b+P(185,1),2.45,40,ice,navy,28);
    }
    auto &rudder=raster(doc,"Tail · Indigo flick",tail,13);
    pivot(rudder,{433,379});
    keys(rudder,Rotation,{{0,1},{19,4},{25,1},{55,-1},{62,5},{67,1},{73,3},{95,1}});
    const int tailId=rudder.id;
    Paint p;
    // Full, orange breast curving under the cheek.
    Path body({370,420});
    body.cubicTo(421,362,413,245,547,183);
    body.cubicTo(625,146,670,186,694,256);
    body.cubicTo(739,377,650,473,545,459);
    body.cubicTo(471,450,432,424,370,420);
    auto breast=wash({512,419},{716,272},C("#aa2f43"),C("#fff097"));
    breast.setColorAt(.35,C("#ef5525"));breast.setColorAt(.7,C("#ff981d"));
    p.fill(body,breast);
    feathers(p,body,{412,190},{694,455},1.99,412,gold,terra,26);
    p.clip(body);
    for (int i=0;i<112;++i) {
        const P a(r(620,736),r(253,430));
        p.pastel(a,a+P(-19,42),r(1,11),alpha(cream,r(50,134)));
    }
    p.release();
    for (int i=0;i<31;++i) {
        const P a(r(454,499),r(395,421));
        p.mark(a,a+P(r(-26,8),r(7,22)),r(5,9),blend(wine,terra,r(.2,1)));
    }
    // Warm reflected rim on the lower belly.
    p.sweep({615,451},{676,430},{711,364},{703,302},alpha(cream,174),3.4);
    Path mantle({352,427});
    mantle.cubicTo(421,337,398,226,539,184);
    mantle.cubicTo(569,198,607,240,578,290);
    mantle.cubicTo(545,355,480,383,421,420);
    mantle.lineTo(357,447);
    mantle.lineTo(397,400);
    auto moss=wash({427,270},{510,392},ice,teal);moss.setColorAt(.42,pool);
    p.fill(mantle,moss);
    feathers(p,mantle,{357,212},{545,431},2.25,232,light,azure,31);
    p.mark({502,226},{384,421},8,alpha(ice,198),17);
    Path bib({543,228});
    bib.cubicTo(593,203,678,180,707,218);
    bib.lineTo(692,248);bib.lineTo(699,247);
    bib.cubicTo(679,269,677,297,650,310);
    bib.lineTo(651,297);bib.lineTo(627,316);bib.lineTo(629,301);
    bib.quadTo(617,301,596,283);bib.lineTo(541,265);
    p.fill(bib,wash({614,221},{671,298},apricot,light));
    feathers(p,bib,{562,237},{690,316},2.3,97,light,apricot,25);
    auto &bodyRow=raster(doc,"Breast · Apricot pastel",p,15);
    pivot(bodyRow,{553,441});
    keys(bodyRow,Rotation,{{0,0},{13,-1},{25,2},{35,-.3},{55,0},{65,2.8},{73,-1},{95,.4}});
    keys(bodyRow,ScaleY,{{0,99},{13,101},{23,98},{36,101},{56,99},{70,100},{83,102},{95,99}});
    const int bodyId=bodyRow.id;
    doc.layers[1].parentId=bodyId;
    check(doc.layers[1].id==tailId,"Missing tail");

    Paint w;
    Path wing({341,450});
    wing.cubicTo(397,397,437,280,548,254);
    wing.cubicTo(655,231,621,351,559,390);
    wing.cubicTo(504,425,402,449,341,450);
    auto wingLight=wash({469,259},{526,410},teal,navy);
    wingLight.setColorAt(.54,C("#164b87"));
    w.fill(wing,wingLight);
    w.clip(wing);
    for (int i=0;i<8;++i) {
        const auto a=P(544.+i*8,283.+i*9),b=P(333.+i*15,443.-i*i*.86);
        const auto v=b-a;
        Path quill(b);
        quill.cubicTo(b-v*.29-P(0,19),a+v*.18-P(0,17),a);
        quill.cubicTo(a+v*.28+P(0,15),b-v*.12+P(0,6),b);
        w.fill(quill,wash(a,b,teal,i%2 ? navy : azure));
        w.draw(quill,alpha(dark,210),1.8);
        w.mark(a,b,2,alpha(pool,180),7);
    }
    w.release();
    for (int j=0;j<4;++j) for(int i=0;i<7;++i) {
        const double u=i/6.;
        const P a(555+49*u-j*11,256+53*u+j*12);
        const P b(493+70*u-28*j,291+54*u+j*19);
        const auto feather=leafPath(a,b,16,-6);
        w.fill(feather,wash(a,b,teal,blend(navy,azure,r(.1,.78))));
        w.draw(feather,alpha(dark,122),1.2);
        const auto fleck=b+(a-b)*.18;
        w.mark(fleck,fleck+(a-b)*.17,3.5,alpha(ice,199),-1);
    }
    Path shoulder({454,316});
    shoulder.cubicTo(468,260,535,214,590,244);
    shoulder.cubicTo(618,259,626,311,597,336);
    shoulder.lineTo(598,322);shoulder.quadTo(563,351,544,338);
    shoulder.lineTo(557,330);shoulder.lineTo(509,344);
    shoulder.lineTo(524,329);shoulder.lineTo(473,339);
    shoulder.lineTo(490,318);shoulder.lineTo(451,327);
    w.fill(shoulder,wash({566,216},{547,346},teal,navy));
    feathers(w,shoulder,{451,239},{618,338},2.58,296,pool,navy,22);
    w.clip(shoulder);
    for (int j=0;j<4;++j) for(int i=0;i<8;++i) {
        const P a(523.-j*14+i*15+r(-4,4),241.+j*19+std::pow(i-2,2)*1.2+r(-3,4));
        w.mark(a,a+P(-r(9,17),r(4,8)),r(2,4.4),blend(pool,ice,r()),-1);
    }
    w.release();
    auto &upper=raster(doc,"Wing · Cobalt scales",w,12);
    upper.parentId=bodyId;pivot(upper,{568,267});
    keys(upper,Rotation,{{0,-1},{14,1},{28,0},{54,.7},{60,5},{64,-1},{70,2},{83,0},{95,-1}});

    Paint h;
    Path crown({489,177});
    crown.cubicTo(500,136,530,84,586,81);
    crown.cubicTo(650,69,721,101,734,173);
    crown.cubicTo(725,197,690,220,676,233);
    crown.lineTo(630,254);crown.lineTo(625,245);crown.lineTo(596,259);
    crown.lineTo(551,236);crown.lineTo(465,251);crown.lineTo(482,226);
    crown.lineTo(456,230);crown.lineTo(479,199);crown.lineTo(459,203);
    crown.lineTo(489,168);crown.lineTo(471,180);
    auto blue=wash({580,84},{590,244},C("#0dc4d4"),navy);blue.setColorAt(.55,teal);
    h.fill(crown,blue);
    feathers(h,crown,{448,90},{743,256},2.87,470,pool,navy,37);
    h.clip(crown);
    // Broken rows of short aqua dashes follow the curve of the crown.
    for (int j=0;j<5;++j) for (int i=0;i<14;++i) {
        const double x=490+i*18.+6*(j%2)+r(-2,2),y=87+j*14+.005*(x-612)*(x-612)+r(-2,3);
        const auto v=radial(r(8,18),(x-622)*.008);
        h.mark({x,y},P(x,y)+v,r(3.2,5.8),j%2 ? alpha(dark,165) : alpha(teal,221),1);
        h.mark({x,y-3.2},P(x,y-3.2)+v*.91,r(2,4.6),blend(pool,ice,r(.24,.91)),-.6);
    }
    h.release();
    h.sweep({527,112},{600,48},{700,89},{727,150},alpha(ice,180),3);
    Path mask({492,217});
    mask.cubicTo(533,211,576,166,631,141);
    mask.cubicTo(661,128,688,130,730,166);
    mask.lineTo(720,198);mask.lineTo(676,198);
    mask.quadTo(652,218,616,228);
    mask.lineTo(615,222);mask.lineTo(589,236);
    mask.lineTo(579,225);mask.lineTo(508,245);
    h.fill(mask,wash({628,141},{661,240},dark,C("#0b2956")));
    h.mark({588,228},{737,180},6,teal,5);
    h.mark({629,142},{711,150},4,alpha(pool,180),-19);
    Path peach({528,205});
    peach.quadTo(572,167,630,159);
    peach.quadTo(631,191,667,194);
    peach.cubicTo(644,210,628,213,602,218);
    peach.lineTo(616,210);peach.lineTo(575,225);peach.lineTo(578,216);
    peach.lineTo(534,225);peach.lineTo(548,209);
    h.fill(peach,wash({585,159},{603,227},terra,C("#ffaf1f")));
    feathers(h,peach,{523,164},{667,232},2.76,94,gold,wine,17);
    Path patch({466,237});
    patch.cubicTo(493,234,509,208,550,207);
    patch.cubicTo(579,199,580,220,557,227);
    patch.lineTo(572,228);patch.lineTo(535,238);patch.lineTo(539,234);
    patch.lineTo(491,250);patch.lineTo(501,239);
    h.fill(patch,wash({537,205},{521,252},light,apricot));
    feathers(h,patch,{492,210},{563,242},2.72,40,cream,light,16);
    h.mark({690,157},{725,153},7.2,blush,-7);
    h.mark({690,151},{723,154},3,gold,-7);
    h.mark({544,245},{644,208},4,alpha(ice,182),6);
    h.mark({650,233},{712,199},9,cream,8);
    auto &face=raster(doc,"Crown · Turquoise flecks",h,11);
    face.parentId=bodyId;pivot(face,{603,228});
    keys(face,Rotation,{{0,-3},{11,-5},{19,7},{27,9},{31,2},{42,0},{55,-2},{60,3},{71,10},{79,11},{85,-3},{95,-1}});
    const int headId=face.id;

    Paint bill;
    Path top({697,169});
    top.cubicTo(727,148,823,184,965,229);
    top.cubicTo(893,219,760,196,693,191);top.quadTo(708,181,697,169);
    Path lower({693,190});lower.quadTo(786,194,965,229);
    lower.quadTo(727,214,693,190);
    bill.fill(lower,wash({761,181},{748,209},terra,C("#f38240")));
    auto shell=wash({738,160},{733,198},C("#53617c"),dark);
    shell.setColorAt(.57,C("#183654"));
    bill.fill(top,shell);
    bill.mark({723,166},{932,217},2.3,alpha(ice,169),-8);
    bill.sweep({697,190},{772,193},{894,216},{963,229},dark,2.1);
    bill.oval({743,179},9,2.6,dark,8);
    bill.oval({741,177},7,.7,alpha(cream,137),8);
    bill.sweep({710,197},{727,209},{855,218},{964,229},dark,1.8);
    raster(doc,"Bill · Rosewood",bill,6).parentId=headId;

    Paths eye;
    eye.oval({661,167},25,24,C("#07243a"));
    eye.oval({661,167},21,21,C("#df7244"));
    eye.oval({661,166},18.8,18.8,C("#451f37"));
    eye.oval({663,164},17.9,17.9,C("#0a1629"));
    eye.oval({670,157},6.6,6.6,light);
    eye.oval({651,173},3.4,3.4,ice);
    eye.oval({677,167},1.5,1.5,cream);
    auto &blink=vectorRow(doc,"Eye · Bright blink",eye);
    blink.parentId=headId;pivot(blink,{661,167});
    keys(blink,ScaleY,{{0,100},{14,100},{16,7},{18,100},{54,100},{56,7},{58,100},{95,100}});
}

void drifting(Document &doc) {
    Paths pollen;
    for (int j=0;j<73;++j) {
        const P a(r(16,1264),r(65,621));
        if (a.x()>350 && a.x()<703 && a.y()<485) continue;
        pollen.oval(a,r(1,3.3),r(1,3),alpha(cream,r(72,211)));
        if (j%7==0) pollen.glint(a,r(6,14),light);
    }
    auto &dust=vectorRow(doc,"Pollen · Morning air",pollen);
    keys(dust,PositionX,{{0,-17},{95,19}},Ease::Linear);
    keys(dust,PositionY,{{0,22},{95,-20}},Ease::Linear);
    for (int j=0;j<4;++j) {
        const P a[]={P(365,123),P(968,224),P(807,476),P(428,570)};
        const auto origin=a[j];
        const auto v=radial(j%2 ? 44 : 28,r(-.83,.25));
        const P n(-v.y(),v.x());
        Paths patch;
        Path petal(origin);
        petal.cubicTo(origin+.47*v-.59*n,origin+v-.34*n,origin+v-.12*n);
        petal.lineTo(origin+.86*v);petal.lineTo(origin+v+.12*n);
        petal.quadTo(origin+v*.58+n*.33,origin);
        patch.add(petal,blush);
        patch.add(leafPath(origin+.19*v,origin+.83*v-.16*n,2.75,-1.6),cream);
        auto &row=vectorRow(doc,QString("Petal %1 · Drift").arg(j+1),patch);
        pivot(row,origin);
        keys(row,Rotation,{{0,-128.+j*13},{95,256.-j*15}},Ease::Linear);
        keys(row,PositionX,{{0,-86.},{17,4.},{45,-33.},{73,63.},{95,39.}});
        keys(row,PositionY,{{0,-132.-j*20},{95,142.+j*22}},Ease::Linear);
        keys(row,ScaleY,{{0,60.},{15,28.},{42,89.},{68,31.},{95,100.}});
    }
}
