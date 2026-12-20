// SPDX-License-Identifier: GPL-3.0-or-later
// The title bar renderer: the built-in look and (0.1.4-44) decoration themes.
// Usage: luvarek-decoration-smoke [DECORATIONS_DIR [--gallery out.png]]
#include "decoration.hpp"
#include "decorations.hpp"
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QPainter>
#include <QTemporaryDir>
#include <iostream>
using luvarek::Engine;
namespace {
int failures=0;
void check(bool ok,const std::string& what){if(!ok){std::cerr<<"FAIL: "<<what<<"\n";++failures;}}
QImage toImage(const std::vector<uint32_t>& px,int w,int h){
    QImage img(w,h,QImage::Format_RGB32);
    if(px.size()!=size_t(w)*h)return {};
    for(int y=0;y<h;++y)for(int x=0;x<w;++x)img.setPixel(x,y,0xff000000u|px[size_t(y)*w+x]);
    return img;
}
// Pixels differ inside the slot of button i.
bool slotDiffers(const std::vector<uint32_t>& a,const std::vector<uint32_t>& b,const Engine::Decoration& d,int i){
    const int bw=d.buttonWidth(),cx=d.buttonCenter(i);
    for(int y=0;y<d.height;++y)for(int x=std::max(0,cx-bw/2);x<std::min(d.width,cx+bw/2);++x)
        if(a[size_t(y)*d.width+x]!=b[size_t(y)*d.width+x])return true;
    return false;
}
Engine::Decoration base(bool dark){
    Engine::Decoration d{480,true,false,-1,-1,"LUVAREK — Decoration",dark?0x2c3746u:0xeff0f1u,dark?0xe1e6ecu:0x1e1e1eu,dark?0x56606eu:0xb7b7b8u};
    d.accent=dark?0x1e9ab0:0x3d678d;
    return d;
}
bool writeFile(const QString& path,const QByteArray& data){QFile f(path);return f.open(QIODevice::WriteOnly)&&f.write(data)==data.size();}
}
int main(int argc,char** argv){
    QApplication app(argc,argv);
    // --- the built-in look (unchanged since dev27)
    Engine::Decoration d{480,true,false,-1,-1,"LUVAREK — Decoration",0x1b202c,0xe6e9ed,0x9fc082};
    const auto normal=luvarek::renderDecoration(d);
    if(normal.size()!=size_t(d.width)*Engine::title){std::cerr<<"Invalid image size\n";return 1;}
    auto rounded=d;rounded.radius=12;auto round=luvarek::renderDecoration(rounded);if(round==normal||round[0]!=d.background)return 1;
    auto maximized=d;maximized.maximized=true;
    if(luvarek::renderDecoration(maximized)==normal){std::cerr<<"Maximize/restore symbols must differ\n";return 1;}
    auto hovered=d;hovered.hover=0;
    const auto hoverImage=luvarek::renderDecoration(hovered);
    if(hoverImage==normal){std::cerr<<"Missing hover effect\n";return 1;}
    hovered.pressed=0;
    if(luvarek::renderDecoration(hovered)==hoverImage){std::cerr<<"Missing pressed effect\n";return 1;}
    // dev27: buttons on the left (global themes / Config → Windows).
    auto left=d;left.buttonsLeft=true;
    if(left.buttonCenter(0)>=d.width/2||d.buttonCenter(0)<=d.width/2){std::cerr<<"Close button must be outermost on its side\n";return 1;}
    if(luvarek::renderDecoration(left)==normal){std::cerr<<"Buttons-left frame must differ\n";return 1;}
    check(luvarek::renderDecoration(d,nullptr)==normal,"no theme must give the built-in look");
    // The default geometry is the old one: slots of min(32, width/3) from the edge.
    for(int w:{60,96,480})for(bool l:{false,true}){auto g=d;g.width=w;g.buttonsLeft=l;const int bw=std::min(32,w/3);
        for(int i=0;i<3;++i){check(g.buttonCenter(i)==(l?i*bw+bw/2:w-(i+1)*bw+bw/2),"default button geometry changed");check(g.buttonAt(g.buttonCenter(i))==i,"hit test of the default geometry");}}

    // --- layout strings
    bool onLeft=true;std::array<int,3> rank{};
    check(luvarek::parseDecorationLayout(":T:NXC",&onLeft,&rank)&&!onLeft&&rank==std::array<int,3>{0,1,2},":T:NXC");
    check(luvarek::parseDecorationLayout("CNX:T:",&onLeft,&rank)&&onLeft&&rank==std::array<int,3>{0,2,1},"CNX:T:");
    check(luvarek::parseDecorationLayout(":T:CXN",&onLeft,&rank)&&rank==std::array<int,3>{2,1,0},":T:CXN puts minimize outermost");
    for(const char* bad:{"","T","CXN::","C:T:XN",":T:NX",":T:NXCC",":T:NXX","CNX:T:NXC","CNX:I:","NXC:T:M"})
        check(!luvarek::parseDecorationLayout(bad,nullptr,nullptr),std::string("layout accepted: ")+bad);

    // --- colour scheme substitution
    const QByteArray plain="<svg><rect fill=\"#123456\"/></svg>";
    check(luvarek::applyDecorationColors(plain,{})==plain,"an SVG without a colour scheme is left alone");
    luvarek::DecorationColors red;red.text=0xff0000;
    check(luvarek::applyDecorationColors("<svg><style id=\"current-color-scheme\">.ColorScheme-Text{color:#000}</style></svg>",red).contains(".ColorScheme-Text{color:#ff0000}"),"colour scheme filled in");

    // --- broken decorations are refused with a reason, never half-loaded
    {
        QTemporaryDir tmp;
        auto make=[&](const QString& id,const QByteArray& json,const QByteArray& svg){
            QDir().mkpath(tmp.path()+"/"+id);
            writeFile(tmp.path()+"/"+id+"/decoration.json",json);
            for(const char* b:{"close","maximize","minimize"})writeFile(tmp.path()+"/"+id+"/"+b+".svg",svg);
            return tmp.path()+"/"+id;
        };
        const QByteArray strip3="<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 96 32\"><rect width=\"96\" height=\"32\"/></svg>";
        const QByteArray square="<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 32 32\"><rect width=\"32\" height=\"32\"/></svg>";
        auto json=[](const QByteArray& id,const QByteArray& extra){return "{\"format\":1,\"id\":\""+id+"\",\"name\":\"T\","+extra+"\"buttons\":{\"close\":\"close.svg\",\"maximize\":\"maximize.svg\",\"minimize\":\"minimize.svg\"}}";};
        QString why;
        check(luvarek::loadDecoration(make("ok",json("ok",""),strip3),&why)!=nullptr,"a minimal 3-frame decoration loads: "+why.toStdString());
        check(!luvarek::loadDecoration(make("square",json("square",""),square),&why)&&why.contains("strip"),"a single frame is not a strip");
        check(!luvarek::loadDecoration(make("layout",json("layout","\"layout\":\"C:T:XN\","),strip3),&why)&&why.contains("layout"),"bad layout refused");
        check(!luvarek::loadDecoration(make("other",json("ok",""),strip3),&why)&&why.contains("folder"),"id must be the folder name");
        check(!luvarek::loadDecoration(make("escape",json("escape","\"title\":{\"background\":\"../x.svg\",\"slice\":[0,0]},"),strip3),&why)&&why.contains("plain"),"paths outside the folder refused");
        check(!luvarek::loadDecoration(make("slice",json("slice","\"title\":{\"background\":\"close.svg\",\"slice\":[60,40]},"),strip3),&why)&&why.contains("slice"),"slices covering everything refused");
        check(!luvarek::loadDecoration(make("broken",json("broken",""),"<svg"),&why)&&why.contains("valid SVG"),"broken SVG refused");
        check(!luvarek::loadDecoration(make("width",json("width","\"buttons_width\":0,").replace("\"buttons\":{","\"buttons\":{\"width\":200,"),strip3),&why)&&why.contains("width"),"button width limits");
    }

    // --- the decorations that ship with Luvarek
    const QString dir=argc>1?QString::fromLocal8Bit(argv[1]):QString();
    if(!dir.isEmpty()){
        // Test the shipped source fixtures, not unrelated installed/user decorations.
        // The separately packaged Essora theme is also tested on a clean build host.
        QTemporaryDir fixtures;
        if(!fixtures.isValid()){std::cerr<<"Cannot create decoration fixture directory\n";return 1;}
        const QString extra=qEnvironmentVariable("LUVAREK_TEST_EXTRA_DECORATIONS_DIR");
        QStringList roots{dir};
        if(!extra.isEmpty())roots<<extra;
        int expected=0;
        for(const auto& root:roots){
            QDir source(root);
            for(const auto& name:source.entryList(QDir::Dirs|QDir::NoDotAndDotDot)){
                if(!QFile::exists(source.filePath(name+"/decoration.json")))continue;
                ++expected;
                if(!QFile::link(source.absoluteFilePath(name),fixtures.filePath(name))){
                    std::cerr<<"Cannot stage decoration fixture: "<<name.toStdString()<<"\n";return 1;
                }
            }
        }
        qputenv("LUVAREK_DECORATIONS_DIR",fixtures.path().toLocal8Bit());
        qputenv("XDG_DATA_HOME",fixtures.filePath("user-data").toLocal8Bit());
        qputenv("XDG_DATA_DIRS",fixtures.filePath("system-data").toLocal8Bit());
        const auto all=luvarek::decorations();
        check(expected>=6&&all.size()==expected,"the shipped decorations are listed");
        if(!extra.isEmpty())check(luvarek::findDecoration("luvarek-essora")!=nullptr,"Essora source fixture is listed");
        QList<QImage> rows;
        for(const auto& t:all){
            const std::string id=t->id.toStdString();
            check(t->gpl3(),id+": GPL-3");
            check(luvarek::findDecoration(t->id)!=nullptr,id+": found by id");
            for(bool dark:{true,false})for(bool l:{false,true}){
                auto g=base(dark);g.buttonsLeft=l;luvarek::applyDecorationGeometry(g,t.get());
                const std::string tag=id+(dark?" dark":" light")+(l?" left":" right");
                const auto plainBar=luvarek::renderDecoration(g,t.get());
                check(plainBar.size()==size_t(g.width)*g.height,tag+": size");
                check(plainBar!=luvarek::renderDecoration(base(dark)),tag+": differs from the built-in look");
                for(int i=0;i<3;++i){
                    check(g.buttonAt(g.buttonCenter(i))==i,tag+": click lands on the drawn button");
                    auto h=g;h.hover=i;const auto hov=luvarek::renderDecoration(h,t.get());
                    check(slotDiffers(hov,plainBar,g,i),tag+": hover visible on button "+std::to_string(i));
                    h.pressed=i;check(slotDiffers(luvarek::renderDecoration(h,t.get()),hov,g,i),tag+": pressed visible on button "+std::to_string(i));
                }
                // Glyphs may appear only on hover (Marge): compare the hovered states.
                auto mh=g;mh.hover=1;auto m=mh;m.maximized=true;check(slotDiffers(luvarek::renderDecoration(m,t.get()),luvarek::renderDecoration(mh,t.get()),g,1),tag+": restore differs from maximize");
                auto in=g;in.active=false;in.foreground=dark?0xa0a6ae:0x55585c;in.background=dark?0x262f3b:0xe4e5e6;
                check(luvarek::renderDecoration(in,t.get())!=plainBar,tag+": inactive differs");
            }
            // The six palette-aware themes must adapt to dark/light colours.
            // Essora is intentionally fixed-colour artwork, including the title
            // and button strips. Its original colours must survive palette changes.
            auto dk=base(true),lt=base(false);luvarek::applyDecorationGeometry(dk,t.get());luvarek::applyDecorationGeometry(lt,t.get());
            const bool changes=slotDiffers(luvarek::renderDecoration(dk,t.get()),luvarek::renderDecoration(lt,t.get()),dk,1);
            if(t->id==QStringLiteral("luvarek-essora")){
                check(!changes,id+": preserves its original button colours");
                luvarek::DecorationColors darkColors{dk.foreground,dk.background,dk.accent,0xffffffu,0xda4453u};
                luvarek::DecorationColors lightColors{lt.foreground,lt.background,lt.accent,0x111111u,0xda4453u};
                auto fixed=[&](const luvarek::DecorationAsset& asset){
                    const QSize size(120*asset.frames,120);
                    const auto dark=t->image(asset,size,darkColors),light=t->image(asset,size,lightColors);
                    return !dark.isNull()&&!light.isNull()&&dark==light;
                };
                check(fixed(t->title)&&fixed(t->inactiveTitle),id+": fixed title colours");
                for(const auto& button:t->buttons)check(fixed(button),id+": fixed button strip "+button.file.toStdString());
            }else{
                check(changes,id+": follows the colour scheme");
            }
            if(argc>3&&QString(argv[2])=="--gallery"){
                QList<QImage> cells;
                for(bool dark:{true,false}){
                    auto g=base(dark);g.width=420;g.buttonsLeft=t->layoutLeft;g.caption=t->name.toStdString();luvarek::applyDecorationGeometry(g,t.get());
                    auto in=g;in.active=false;in.foreground=dark?0x9aa1aa:0x6b6e72;in.background=dark?0x27303b:0xe6e7e8;
                    auto hv=g;hv.hover=1;auto cl=g;cl.hover=0;auto pr=g;pr.hover=pr.pressed=2;auto mx=g;mx.maximized=true;mx.hover=1;
                    auto lf=g;lf.buttonsLeft=!t->layoutLeft;lf.radius=12;
                    for(const auto& v:{g,hv,cl,pr,mx,in,lf})cells<<toImage(luvarek::renderDecoration(v,t.get()),v.width,v.height);
                }
                QImage row(2*(420+8),7*(36+6),QImage::Format_RGB32);row.fill(0x808890);QPainter p(&row);
                for(int k=0;k<cells.size();++k)p.drawImage((k/7)*(428),(k%7)*42,cells[k]);
                p.end();rows<<row;
            }
        }
        if(!rows.isEmpty()){
            QImage out(rows[0].width(),rows.size()*(rows[0].height()+14),QImage::Format_RGB32);out.fill(0x404448);QPainter p(&out);
            for(int k=0;k<rows.size();++k)p.drawImage(0,k*(rows[0].height()+14),rows[k]);p.end();out.save(QString::fromLocal8Bit(argv[3]));
        }
    }
    if(failures){std::cerr<<failures<<" failure(s)\n";return 1;}
    std::cout<<"Decoration rendering smoke test passed\n";
    return 0;
}
