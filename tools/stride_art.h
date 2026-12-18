// Mira is drawn in the same local pixel coordinates as her rest skeleton.
// Limb measurements are shared with the FK and IK setup in stride.cpp.
void headArt(Document &d) {
    Art a;
    // Sunlit cheek and profile, with a small triangular nose.
    Path face=curve({610,167},{609,101},{710,110},{709,170});
    face.cubicTo(709,188,727,188,708,194);
    face.cubicTo(708,219,690,220,683,220);
    face.cubicTo(668,219,655,209,626,193);
    face.closeSubpath();
    a.draw(face,skin,ink,2.2);
    gradient(a,{650,181},{704,194},"#ed8466","#ffcd90",{{.55,"#ffb479"}});
    pen(a,{707,197},{704,214},{700,215},{686,218},cream,2.3);
    a.oval(675,194,10,4,QColor("#75ed6159"));
    a.oval(672,191,1.25,1.25,"#b65348");a.oval(676,189,1.05,1.05,"#b65348");
    a.oval(679,192,1.15,1.15,"#b65348");
    const int eyelidStart=a.art.shapes.size();
    Path eye=curve({679,179},{686,163},{697,171},{697,185});
    eye.cubicTo(693,186,684,186,679,179);
    a.draw(eye,cream);
    a.oval(691,178,5.7,8.1,ink);
    a.oval(691,182,3.7,2.6,"#854946");
    a.oval(693,176,1.8,1.8,cream);
    a.oval(690,180,1,1,cream);
    pen(a,{676,175},{683,184},{684,162},{697,175},ink,2.9);
    const int eyelidEnd=a.art.shapes.size();
    pen(a,{678,166},{684,160},{688,160},{693,162},ink,2.4);
    pen(a,{690,199},{694,205},{701,202},{705,200},"#963345",1.8);
    // A loose side fringe, tucked away from the face.
    Path hair=curve({612,211},{571,192},{582,111},{636,102});
    hair.cubicTo(664,96,694,112,705,129);
    hair.cubicTo(709,134,714,154,711,165);
    hair.quadTo(705,161,700,155);
    hair.quadTo(703,161,705,166);
    hair.quadTo(688,163,679,146);
    hair.quadTo(680,156,685,161);
    hair.quadTo(665,155,661,142);
    hair.cubicTo(649,163,666,171,653,193);
    hair.quadTo(653,182,648,178);
    hair.cubicTo(643,190,641,207,617,221);
    hair.lineTo(619,211);
    hair.lineTo(600,223);
    hair.quadTo(611,214,612,211);
    a.draw(hair,navy,ink,2.4);
    gradient(a,{612,160},{669,212},"#3d3253","#221c35",{{.57,"#292644"}});
    pen(a,{638,160},{642,169},{639,201},{619,207},"#514265",3.2);
    pen(a,{645,154},{645,170},{652,170},{655,184},"#765674",2.2);
    pen(a,{675,147},{683,156},{690,159},{697,162},"#ab6257",1.9);
    a.oval(645,185,10,11,skin);
    pen(a,{640,184},{637,179},{646,176},{649,189},"#bc5448",1.8);
    a.oval(643,195,3.1,3.1,gold);
    a.oval(644,194,1.3,1.3,cream);
    // Knit cap and ribbed band.
    Path cap=curve({589,161},{576,96},{628,76},{671,95});
    cap.cubicTo(690,100,699,111,704,131);
    cap.cubicTo(654,123,633,155,589,161);
    a.draw(cap,rouge,wine,2.2);
    gradient(a,{604,115},{693,108},"#ab2844","#ff9146",{{.47,"#ec4237"}});
    for (int i=0;i<6;++i) {
        const double x=590+17.*i;
        pen(a,{x,140-i*2.2},{x-2,119-i*1.6},{x+2,96},{642+i*.9,95},alpha("#ffbc70",103),1.8);
    }
    Path rim=curve({588,147},{629,132},{662,107},{704,123});
    rim.cubicTo(709,126,712,144,706,144);
    rim.cubicTo(662,134,624,175,590,173);
    rim.cubicTo(585,171,582,150,588,147);
    a.draw(rim,rouge,wine,2.8);
    gradient(a,{592,154},{708,141},"#b82d48","#ff9048",{{.6,"#ef4535"}});
    for (int i=0;i<15;++i) {
        const double t=double(i)/14,x=590+t*113,y=149-25*std::sin(t*1.91);
        a.line({x,y},{x+3.8,y+15-2*t},alpha(wine,116),2.2);
        a.line({x+2,y},{x+5.8,y+15-2*t},alpha("#ffd486",98),1.2);
    }
    pen(a,{625,159},{655,145},{682,136},{706,144},"#ffca73",2.3);
    a.box(660,124,19,18,navy,4);
    a.poly({{662,138},{668,128},{672,134},{674,131},{678,138}},cream);
    a.oval(674,128,1.8,1.8,gold);
    a.oval(619,91,15,15,"#e24a38");
    for (int j=0;j<12;++j) {
        const double t=pi*j/6;
        a.oval(619+std::cos(t)*10,90+std::sin(t)*10,6,6,j>4 ? "#ff7550" : "#d23a45");
    }
    a.oval(622,86,8,6,"#ff9c5f");
    auto &layer=bind(d,"Mira · Head",a,Head);
    // Apply blinks before rotating the head, keeping facial features aligned.
    for (int i=eyelidStart;i<eyelidEnd;++i) {
        const auto &path=a.art.shapes.at(i).path;
        for (int k=0;k<path.elementCount();++k) {
            const P open=path.elementAt(k);
            const auto x=open.x()-688;
            const P closed(open.x(),181.-.026*x*x+.012*(open.y()-178));
            for (int f : {31,109}) {
                auto &track=layer.morph[{i,k}];
                track.insert(f-2,{open,Ease::Sine});
                track.insert(f,{closed,Ease::Sine});
                track.insert(f+1,{closed,Ease::Sine});
                track.insert(f+3,{open,Ease::Sine});
            }
        }
    }
}
void locks(Document &d) {
    Art a;
    Path t=curve({606,149},{562,123},{571,206},{480,182});
    t.cubicTo(485,190,500,196,510,196);
    t.quadTo(487,199,475,193);
    t.cubicTo(529,251,578,221,586,189);
    t.cubicTo(596,201,574,218,558,224);
    t.cubicTo(591,220,599,192,597,180);
    t.cubicTo(604,193,620,184,606,149);
    a.draw(t,navy,ink,2.5);
    gradient(a,{508,180},{542,219},"#7f4f63","#22213f",{{.36,"#49395d"}});
    pen(a,{498,190},{565,209},{577,127},{597,158},"#af6866",3);
    pen(a,{490,197},{545,219},{564,179},{569,175},"#875375",2.2);
    pen(a,{526,218},{559,222},{572,201},{575,183},"#181d39",3.2);
    a.line({593,150},{589,174},"#efa050",8.4);
    a.line({594,152},{591,160},cream,2.1);
    bind(d,"Ponytail",a,Hair);
}
void windScarf(Document &d) {
    Art a;
    // Soft fabric, lit from above. The stripe and the notched ends are
    // textured by the same mesh as the base cloth.
    Path p=curve({623,226},{553,214},{526,280},{459,261});
    p.cubicTo(410,247,350,220,292,260);
    p.lineTo(344,266);
    p.lineTo(315,304);
    p.cubicTo(399,256,440,341,512,303);
    p.cubicTo(551,282,564,252,627,249);
    p.closeSubpath();
    a.draw(p,wine,ink,2.);
    gradient(a,{315,245},{615,271},"#ed3647","#ba1c42",{{.22,"#ff6943"},{.51,"#bd2648"},{.8,"#ff5736"}});
    pen(a,{301,257},{361,223},{413,249},{454,260},"#ff9960",2.6);
    pen(a,{458,261},{517,283},{564,213},{619,226},"#ffc171",3.);
    pen(a,{387,246},{381,253},{380,267},{384,287},cream,9);
    pen(a,{367,246},{363,258},{363,268},{365,286},cream,4);
    pen(a,{425,286},{492,315},{514,286},{545,262},"#e74841",3.);
    pen(a,{547,253},{569,240},{589,234},{608,234},gold,3);
    auto &l=bind(d,"Scarf · Mesh",a,Spine);
    auto &mesh=l.mesh.emplace(gridMesh({280,208,360,121},12,4));
    for (int i=0;i<mesh.vertices.size();++i) {
        const auto p=mesh.vertices[i];
        const double u=std::clamp((623-p.x())/332.,0.,1.);
        if (u==0) continue;
        for (int frame=0;frame<149;frame+=6) {
            const int f=std::min(frame,N-1);
            const double phase=2*pi*((f-71)/40.-u*1.27);
            const P offset(u*(7*std::cos(phase)+4*std::sin(phase*.55)),
                            (12+16*u)*u*std::sin(phase)+u*8*std::sin(f*.061));
            mesh.offsets[i].insert(f,{offset,Ease::Linear});
        }
    }
    check(validMesh(mesh),"Invalid scarf mesh");
}
void jacket(Document &d) {
    Art a;
    a.poly({{634,187},{661,186},{672,249},{625,251}},skin);
    a.poly({{633,193},{660,185},{665,212},{635,222}},cheek);
    Path coat=curve({604,254},{640,215},{661,228},{680,274});
    coat.cubicTo(698,303,665,326,669,348);
    coat.lineTo(674,368);
    coat.cubicTo(679,381,661,388,642,390);
    coat.cubicTo(606,393,591,389,560,377);
    coat.cubicTo(574,353,585,330,585,308);
    coat.quadTo(590,268,604,254);
    a.draw(coat,saffron,"#642c39",2.5);
    gradient(a,{598,290},{680,300},"#d55826","#ffd64d",{{.41,"#ff8f26"}});
    a.poly({{576,359},{628,351},{596,365},{657,375},{580,377}},"#e46022");
    pen(a,{671,273},{694,303},{659,331},{669,372},"#8d4229",3.);
    pen(a,{668,258},{699,298},{660,321},{669,341},lemon,2.9);
    pen(a,{584,371},{611,383},{648,382},{670,374},"#8e3723",2.6);
    pen(a,{620,248},{661,239},{670,287},{632,322},"#573642",14);
    pen(a,{620,247},{659,239},{668,285},{633,321},"#477977",9.);
    a.box(646,277,16,14,navy,3);
    a.box(649,280,10,8,gold,2);
    bind(d,"Mira · Anorak",a,Spine);
}
void pack(Document &d) {
    Art a;
    Path p=curve({523,338},{540,291},{541,246},{557,237});
    p.cubicTo(570,225,611,233,627,248);
    p.cubicTo(619,285,605,334,579,357);
    p.cubicTo(566,361,528,353,523,338);
    a.draw(p,jade,ink,3.);
    gradient(a,{538,289},{611,306},"#193350","#34877d",{{.58,"#276663"}});
    pen(a,{578,238},{558,273},{552,317},{534,342},"#6cba92",3.);
    pen(a,{618,243},{621,265},{595,339},{581,349},"#83be8e",4);
    Path roll=curve({524,323},{558,326},{597,339},{589,354});
    roll.cubicTo(587,376,565,373,517,349);
    roll.quadTo(505,341,524,323);
    a.draw(roll,"#c67242",ink,3);
    pen(a,{532,327},{528,335},{524,347},{531,355},navy,6.);
    pen(a,{573,338},{567,345},{565,358},{572,366},navy,6.);
    a.oval(582,354,13,16,navy);a.oval(582,354,10.5,13,"#e59f5d");
    pen(a,{582,362},{591,353},{584,343},{578,351},"#8e4933",2.5);
    pen(a,{580,347},{572,354},{582,364},{583,356},"#8e4933",2.3);
    Path lid=curve({539,257},{544,243},{549,227},{574,229});
    lid.cubicTo(592,227,606,233,610,242);
    lid.cubicTo(604,263,597,276,579,277);
    lid.cubicTo(554,274,541,271,539,257);
    a.draw(lid,"#388b7d",ink,3);
    pen(a,{542,255},{550,216},{601,231},{609,242},"#97d697",3);
    a.line({563,267},{559,295},"#7f493a",10);
    a.box(552,276,18,13,gold,3);a.box(555,279,12,7,navy,2);
    a.oval(579,309,13,13,cream);a.oval(579,309,11,11,"#e9713e");
    a.poly({{570,314},{577,303},{580,310},{583,307},{588,314}},cream);
    a.oval(584,303,2.4,2.4,lemon);
    a.box(521,281,21,45,navy,7);
    a.box(524,279,16,30,"#b6ded0",4);
    a.box(526,274,12,9,"#385468",2);
    bind(d,"Day pack",a,Spine);
}
void collar(Document &d) {
    Art a;
    Path p=curve({603,239},{604,204},{628,217},{645,218});
    p.cubicTo(660,218,683,210,678,236);
    p.cubicTo(675,253,659,257,642,253);
    p.cubicTo(618,246,605,249,603,239);
    a.draw(p,rouge,wine,2.6);
    pen(a,{613,233},{623,238},{653,247},{667,240},"#c32635",3.7);
    pen(a,{634,222},{653,228},{664,226},{673,222},"#ff8654",3.);
    pen(a,{675,221},{683,229},{669,246},{668,248},"#ffb864",3.);
    bind(d,"Scarf · Collar",a,Spine);
}
// The same patterns fit both limbs, even though their rest angles differ.
QTransform axis(P a,P b,double restLength) {
    QTransform map;
    map.translate(a.x(),a.y());
    map.rotate(std::atan2(a.x()-b.x(),b.y()-a.y())*180/pi);
    map.scale(1,QLineF(a,b).length()/restLength);
    return map;
}
void leg(Document &d,int side) {
    const auto foot=ankle[side],knee=hipKnee[side];
    const int start=side ? BackThigh : FrontThigh;
    const QString name=side ? "Far · " : "Near · ";
    QColor dark=side ? ink : navy,mid=side ? "#35304a" : "#434363",light=side ? "#484060" : "#525375";
    QColor sole=side ? "#9e5c43" : "#e88537",leather=side ? "#6d303c" : "#aa4832";
    Art boot;
    Path shoe=curve({-24,-14},{-26,-19},{10,-14},{19,-18});
    shoe.cubicTo(22,-8,25,-2,39,1);
    shoe.cubicTo(62,3,61,15,61,24);
    shoe.lineTo(-23,24);shoe.quadTo(-28,18,-24,-14);
    boot.draw(shoe,leather,ink,2.8);
    gradient(boot,{10,-10},{9,23},side ? "#ac4935" : "#e77335",leather);
    boot.box(-25,-20,46,11,dark,5);
    boot.box(-24,17,87,13,ink,3);
    boot.box(-22,19,83,5,sole,2);
    boot.box(-24,28,27,4,ink,1);boot.box(12,28,46,4,ink,1);
    boot.poly({{-24,2},{-14,2},{-2,17},{-24,17}},dark);
    boot.oval(-5,-2,4,4,sole);
    boot.oval(-5,-2,1.6,1.6,ink);
    boot.line({12,-12},{20,-12},cream,3);
    boot.line({16,-5},{25,-6},cream,3);
    boot.line({23,1},{31,0},cream,3);
    boot.line({30,7},{36,5},cream,3);
    pen(boot,{38,16},{41,4},{56,0},{60,16},dark,6);
    pen(boot,{50,6},{54,6},{58,9},{59,13},gold,2.2);
    translate(boot,QTransform::fromTranslate(foot.x(),foot.y()));

    Art lower;
    lower.box(-16,63,32,55,dark,4);
    lower.box(-13,73,26,33,cream,3);
    lower.box(-13,80,26,5,rouge);
    lower.box(-13,89,26,3,rouge);
    Path shin=curve({-23,-1},{-25,-26},{23,-27},{23,1});
    shin.cubicTo(22,30,20,40,19,61);
    shin.lineTo(23,72);shin.lineTo(-18,75);shin.lineTo(-19,64);
    shin.quadTo(-29,30,-23,-1);
    lower.draw(shin,mid,dark,2.);
    gradient(lower,{-24,40},{20,33},dark,light,{{.7,mid}});
    lower.poly({{-18,57},{-2,60},{-15,42},{15,58},{16,67},{-17,70}},dark);
    lower.box(-23,64,46,15,dark,4);
    lower.box(-16,66,34,9,mid,3);
    pen(lower,{20,17},{21,29},{17,42},{19,53},alpha("#ffcd78",132),2.);
    translate(lower,axis(knee,foot,113));
    bind(d,name+"Shin",lower,start+1);
    bind(d,name+"Boot",boot,start+2);
    Art upper;
    Path thigh=curve({-34,0},{-32,-35},{24,-43},{32,-8});
    thigh.cubicTo(36,31,27,90,22,112);
    thigh.cubicTo(18,137,-22,134,-24,107);
    thigh.cubicTo(-28,65,-44,22,-34,0);
    upper.draw(thigh,mid,dark,2.);
    gradient(upper,{-25,57},{31,53},dark,light,{{.56,mid}});
    pen(upper,{-21,36},{-18,57},{-13,85},{-12,102},light,2.3);
    upper.box(-27,27,45,36,dark,5);
    upper.box(-25,28,41,32,light,5);
    upper.box(-27,23,46,16,mid,4);
    upper.line({-23,38},{15,38},dark,1.5);
    upper.box(-8,34,8,8,dark,4);
    upper.oval(-4,38,2,2,sole);
    pen(upper,{24,80},{24,96},{24,105},{20,112},alpha(gold,164),2.);
    translate(upper,axis(hip,knee,110));
    bind(d,name+"Thigh",upper,start);
}
void arm(Document &d,int side) {
    const QString name=side ? "Far · " : "Near · ";
    const int root=side ? BackArm : FrontArm;
    Art a;
    Path upper=curve({626,249},{653,226},{675,247},{670,272});
    upper.cubicTo(664,293,657,319,654,326);
    upper.cubicTo(673,350,667,368,674,382);
    upper.lineTo(643,401);
    upper.cubicTo(624,374,624,353,610,340);
    upper.cubicTo(600,323,615,290,616,270);
    upper.quadTo(619,258,626,249);
    a.draw(upper,saffron,"#6b2734",2.5);
    gradient(a,{605,322},{667,303},side ? "#ae3827" : "#da521a",
             side ? "#f29429" : "#ffdb53",{{.55,side ? "#d75a1e" : "#ffab26"}});
    a.poly({{610,329},{640,328},{621,334},{646,341},{616,341}},side ? "#b73e2a" : "#e87722");
    pen(a,{658,247},{675,261},{660,283},{661,288},lemon,2.6);
    pen(a,{643,276},{641,294},{637,301},{634,311},alpha("#dc7326",146),2.);
    pen(a,{647,352},{656,365},{655,367},{660,374},alpha(lemon,139),2.);
    if (!side) {
        a.oval(644,271,13,13,navy);
        a.oval(644,271,10,10,jade);
        a.poly({{635,276},{642,265},{647,272},{650,267},{654,276}},cream);
        a.oval(648,265,2.6,2.1,gold);
    }
    auto &sleeve=bind(d,name+"Sleeve",a,root);
    sleeve.binding={BindMode::Smooth,{root,root+1}};
    Art hand;
    hand.box(-18,-15,36,19,side ? "#6a3336" : "#9c3b27",5);
    hand.box(-14,-13,28,8,side ? "#c66536" : "#f28a32",3);
    Path palm=curve({-13,1},{-16,13},{-16,29},{-2,28});
    palm.cubicTo(8,29,13,20,10,11);
    palm.quadTo(16,26,19,19);palm.quadTo(20,9,13,3);
    palm.lineTo(10,1);
    hand.draw(palm,side ? "#da6d49" : skin,"#742536",2.2);
    hand.line({-4,25},{-4,19},cheek,1.7);hand.line({2,25},{2,20},cheek,1.7);
    translate(hand,axis(wrist,wrist+(wrist-elbow),QLineF(elbow,wrist).length()));
    bind(d,name+"Hand",hand,root+1);
}
void character(Document &d) {
    arm(d,1);
    leg(d,1);
    leg(d,0);
    jacket(d);
    windScarf(d);
    pack(d);
    locks(d);
    headArt(d);
    arm(d,0);
    collar(d);
}
void pine(Art &a,double x,double y,double h,QColor color) {
    Path p({x,y-h});
    p.setFillRule(Qt::WindingFill);
    for (int sign : {1,-1}) {
        auto point=[&](double size,double along){return P(x+size*h*sign,y+h*(along-1));};
        p.moveTo(x,y-h);
        for (int i=0;i<6;++i) {
            const double t=i*.13,r=.053+.0175*i;
            p.quadTo(point(.048+.004*i,t+.134),point(r,t+.202));
            p.lineTo(point(r*.66,t+.174));
            p.lineTo(point(r*.88,t+.218));
            p.lineTo(point(.024+.006*i,t+.169));
        }
        p.lineTo(point(.013,1));
        p.lineTo({x,y});
        p.closeSubpath();
    }
    a.draw(p,color);
}
void sunrise(Document &d) {
    Art a;
    a.box(0,0,1280,720,navy);
    gradient(a,{0,-72},{90,472},"#454b8e","#ffa674",{{.19,"#996392"},{.43,"#ee877c"},{.72,"#ffbc70"},{.88,"#ffe199"}});
    a.glow(972,178,410,QColor(255,188,83,212));
    a.glow(972,178,206,QColor(255,211,83,202));
    a.glow(972,178,117,QColor(255,241,137,152));
    a.oval(972,178,78,78,"#fff9cb");
    gradient(a,{972,150},{972,262},"#fffccf","#ffdf84");
    for (int i=0;i<93;++i) {
        const auto x=unit()*1280,y=unit()*165,r=.4+unit();
        a.oval(x,y,r,r,alpha(cream,int((1-y/170)*227)));
    }
    for (int i=0;i<6;++i) a.star(75+unit()*1080,10+unit()*75,2+unit()*3,cream);
    add(d,"Apricot sky",a.art);
    Art clouds;
    auto cloud=[&](double x,double y,double s) {
        auto at=[&](double u,double v){return P(x+u*s,y+v*s);};
        Path p(at(-110,0));
        p.cubicTo(at(-54,-9),at(-57,-6),at(-31,-16));
        p.cubicTo(at(2,-33),at(18,-3),at(61,-5));
        p.lineTo(at(50,-4));p.lineTo(at(127,0));
        p.quadTo(at(0,4),at(-110,0));
        clouds.draw(p,alpha("#ffdb9a",187));
        gradient(clouds,at(0,-22),at(0,1),alpha("#fff4c9",206),alpha("#ff9a74",114));
        clouds.line(at(-148,6),at(65,6),alpha("#ffe1a2",171),1.7*s);
        clouds.line(at(-185,6),at(-157,6),alpha("#ffe1a2",145),1.6*s);
    };
    cloud(111,126,1.9);cloud(158,145,.78);cloud(744,145,.67);
    cloud(1164,209,1.85);cloud(1130,81,1.25);cloud(1045,236,.69);cloud(378,76,.86);
    cloud(350,260,1.7);cloud(686,243,1.2);cloud(118,216,1.);
    follow(add(d,"Cirrus",clouds.art),.093);
    Art birds;
    auto bird=[&](P pos,double s) {
        Art b;
        Path wing=curve({-22,-4},{-14,-6},{-8,-6},{0,1});
        wing.quadTo(5,-11,23,-14);
        wing.quadTo(10,-11,2,4);wing.lineTo(-1,5);
        wing.quadTo(-10,-3,-22,-4);
        b.draw(wing,"#6f3c56");
        QTransform m;m.translate(pos.x(),pos.y());m.scale(s,s);
        translate(b,m);birds.art.shapes+=b.art.shapes;
    };
    bird({829,107},.65);bird({865,83},.44);bird({796,134},.37);bird({886,93},.24);
    auto &flock=add(d,"Swifts",birds.art);
    follow(flock,-.15);travel(flock,PositionY,44,-18);
}
void mountains(Document &d) {
    Art a;
    for (int i=0;i<12;++i) {
        double x=i*161.-165,y=330+unit()*36;
        if (i<=3 || i>=8) y-=100;
        a.poly({{x-240,442},{x-104,y+49},{x-80,y+39},{x-62,y+41},{x-21,y+12},
                {x-10,y+9},{x,y},{x+45,y+32},{x+71,y+39},{x+230,455}},alpha("#d87273",201));
    }
    auto ridge=[&](double x,double y,double scale,QColor dark,QColor warm) {
        Art peak;
        peak.poly({{-303,273},{-257,187},{-199,153},{-166,125},{-115,110},{-83,77},{-66,75},{-19,23},
                   {-11,18},{0,0},{37,37},{57,47},{95,88},{148,116},{182,146},{212,159},{305,250}},dark);
        gradient(peak,{0,45},{0,230},dark,warm,{{.62,alpha("#cf7881",249)}});
        peak.poly({{0,0},{37,37},{57,47},{95,88},{148,116},{182,146},{212,159},{305,250},{66,180},
                   {53,129},{32,101},{37,90},{19,62},{22,56}},alpha("#ffb079",167));
        peak.poly({{-151,120},{-63,76},{-101,118},{-42,90},{-19,52},{35,83},{9,46},{0,0},{-11,18},
                   {-19,23},{-66,75},{-83,77},{-115,110}},"#ffbd9d");
        peak.poly({{-28,64},{-46,90},{-30,80},{-78,147},{-3,76},{25,132},{9,74},{-2,41}},alpha(dark,177));
        peak.poly({{0,0},{37,37},{57,47},{95,88},{148,116},{100,97},{83,85},{59,79},{40,60},{52,84},{21,60},
                   {27,80},{6,43},{-4,50},{-30,73},{-15,44},{-25,52}},cream);
        peak.poly({{61,88},{95,110},{132,149},{94,120}},alpha(cream,169));
        peak.poly({{-87,100},{-151,167},{-100,137},{-156,192},{-13,102},{-62,129}},alpha(dark,155));
        peak.poly({{5,118},{-5,192},{-15,137},{-67,164}},alpha(dark,88));
        QTransform m;m.translate(x,y);m.scale(scale,scale);
        translate(peak,m);a.art.shapes+=peak.art.shapes;
    };
    ridge(378,258,.89,"#a55574","#f49078");
    ridge(234,164,1.33,"#703f70","#e07572");
    ridge(-20,203,1.39,"#623968","#e27b78");
    ridge(1057,283,.73,"#b66477","#eb947a");
    ridge(1220,189,1.2,"#824671","#db786d");
    ridge(770,286,.82,"#a95774","#e67b73");
    // Atmospheric haze, distant shoreline and bands of reflected sunlight.
    a.box(-170,306,1640,152,none);gradient(a,{315,310},{315,446},alpha("#ff996d",0),"#ffbe79");
    a.box(-170,439,1640,245,none);gradient(a,{426,439},{426,616},"#ffa978","#ab546d");
    for (int i=0;i<110;++i) {
        const double x=964+(unit()-.5)*328,y=437+unit()*138;
        a.line({x-unit()*42,y},{x+unit()*34,y},alpha(lemon,int(47+unit()*156)),unit()*2.6+.4);
    }
    follow(add(d,"Copper peaks",a.art),.115);
}
void trees(Document &d) {
    for (int layer=0;layer<2;++layer) {
        Art a;
        const QColor shade=layer ? "#493251" : "#934766",warm=layer ? "#794057" : "#c0606b";
        const double step=layer ? 19 : 13.;
        auto horizon=[=](double x) {
            return 418+layer*71.+64*std::sin((x-505)*.006+layer*1.6)+31*std::sin(x*.018+layer);
        };
        Path land({-500,670});
        for (double x=-500;x<1850;x+=step) land.lineTo(x,horizon(x));
        land.lineTo(1850,670);land.closeSubpath();
        a.draw(land,shade);
        gradient(a,{123,370},{123,515},shade,warm);
        for (double x=-500;x<1850;x+=step*.68) {
            const double peak=15+unit()*(layer ? 78 : 31);
            const auto base=unit()>.6 ? shade : warm;
            const double density=.74+.24*std::sin(x*.091)+.17*std::cos(x*.031);
            const double location=x+step*.43*std::sin(x*.443);
            pine(a,location,horizon(location)+7,peak*density,base);
        }
        if (layer==1) {
            for (double x : {-313.,98.,130.,300.,380.,1120.,1220.,1307.,1476.})
                pine(a,x,627,182+unit()*228,shade);
            pine(a,0,650,466,"#362949");pine(a,59,650,458,"#362949");
            pine(a,1296,645,447,"#362949");
        }
        follow(add(d,layer ? "Larch forest" : "Distant pines",a.art),layer ? .42 : .23);
    }
}
void bridge(Document &d) {
    Art a;
    const QColor wood("#723744");
    // The foot targets and the plank seams share the very same velocity.
    a.box(-650,569,2580,140,wood);
    gradient(a,{72,569},{72,671},"#ffca79","#aa4c49",{{.4,"#d98755"}});
    for (double x=-667.;x<2000;x+=129) {
        a.line({x,570},{x-44,699},wood,5);
        a.line({x+4,572},{x-40,698},"#f9bc6e",2.);
        for (int j=0;j<5;++j) {
            const auto y=579+unit()*93;
            const double px=x-.35*(y-570);
            a.line({px+12,y},{px+35+unit()*73,y},unit()>.6 ? alpha(wood,99) : alpha(cream,87),unit()*2.4+.7);
        }
        for (const auto &v : {P(x+4,585),P(x-21,667)}) {
            a.oval(v.x(),v.y(),4,1.7,wood);
            a.oval(v.x()+102,v.y(),4,1.7,wood);
        }
    }
    a.box(-650,675,2580,60,ink);
    a.box(-650,673,2580,5,gold);
    for (double x=-666;x<2000;x+=270) {
        a.poly({{x,574},{x+25,574},{x-86,673},{x-144,673}},alpha("#682b54",95));
        a.box(x,469,25,113,"#452a43",2);
        a.box(x+15,469,10,113,"#833c3e",2);
        a.box(x+22,469,3,113,"#ee9450",1);
        a.box(x-4,458,33,18,navy,3);
        a.box(x-3,459,29,4,"#ffd281",2);
        a.box(x,537,25,12,ink);
        for (int n=0;n<3;++n) a.line({x-2,485.+n*5.},{x+27,482.+n*5.},n==1 ? "#96583e" : "#d88851",4.5);
        pen(a,{x+25,488},{x+80,513},{x+192,514},{x+270,490},"#43213a",8.4);
        pen(a,{x+25,485},{x+80,510},{x+192,511},{x+270,487},"#f5ab65",2.);
    }
    for (double x=-631;x<2000;x+=129) {
        a.box(x,679,124,41,"#552d46");
        a.box(x,682,124,9,"#693348");
        a.oval(x+32,699,5,5,ink);
        a.oval(x+32,698,3,3,"#8b4350");
    }
    follow(add(d,"Cedar footbridge",a.art));
}
void shadows(Document &d,const Skeleton &rig) {
    Art shade;
    shade.oval(601,618,152,9,alpha("#502342",82));
    Morph motion;
    for (int i=0;i<rig.chains.size();++i) {
        const auto &foot=rig.chains.at(i);
        const int index=shade.art.shapes.size();
        shade.poly({{602,613},{672,613},{520,670},{480,670}},alpha("#522046",96));
        const auto &p=shade.art.shapes.at(index).path;
        for (auto it=foot.keys.cbegin();it!=foot.keys.cend();++it) {
            const auto pose=it->value;
            const double left=pose.x()-travelAt(it.key())-hip.x()-(582.-pose.y())*.49;
            const double y=(pose.y()-582.)*.092;
            for (int j : {0,1,p.elementCount()-1}) {
                P q=p.elementAt(j);
                motion[{index,j}].insert(it.key(),{q+P(left,y),Ease::Linear});
            }
        }
    }
    add(d,"Boot shadows",shade.art).morph=std::move(motion);
}
void alpine(Document &d) {
    sunrise(d);
    mountains(d);
    trees(d);
    bridge(d);
}
void wind(Document &d) {
    for (int i=0;i<2;++i) {
        Art a;
        for (int j=0;j<37;++j) {
            const double x=unit()*2040-400,y=unit()*700+30,r=unit()*9+3;
            if (i) {
                const P p(x,y);
                const double angle=unit()*6.28;
                const P u(std::cos(angle)*r,std::sin(angle)*r),v(u.y(),-u.x());
                Path leaf=curve(p-u,p-u*.6+v*.6,p+u*.43+v*.6,p+u);
                leaf.quadTo(p-v*.76,p-u);
                a.draw(leaf,j%3 ? "#ffbc43" : "#f95127");
                a.line(p-u,p+u*.48,alpha(cream,140),.08*r);
            } else {
                a.glow(x,y,r,QColor(255,188,75,116));
                a.oval(x,y,r*.18,r*.18,lemon);
            }
        }
        auto &l=add(d,i ? "Maple leaves" : "Mountain light",a.art);
        follow(l,i ? .61 : .35);
        for (int frame=0;frame<=144;frame+=12) {
            const int f=std::min(frame,143);
            l.motion.tracks[PositionY].keys.insert(f,Key{(i ? 21 : 32)*std::sin(f*.085+i)+(f-71)*.65});
            l.motion.tracks[Rotation].keys.insert(f,Key{2.8*std::sin(f*.062+i)});
        }
    }
}
