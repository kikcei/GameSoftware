#pragma once
#include "Renderer.h"
#include "LegacyState.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <map>
#include <sstream>
#include <vector>

// Prototype-only world rules and art. No lore or exchange mechanic is finalized here.
class Prototype
{
    enum Kind { Ground, Tree, Grave, House, Altar, Crystal };
    struct Tile { Kind kind = Ground; float tint = 0; bool road = false; };
    using Key = std::pair<std::int64_t,std::int64_t>;
    using Chunk = std::array<Tile,256>;
    std::map<Key,Chunk> chunks;
    std::int64_t chunkX = 0, chunkY = 0;
    double localX = 8, localY = 11;
    float zoom = 1, time = 0;
    bool grid = false;
    int width = 1280, height = 800;
    struct Object { float x,y,depth; Kind kind; bool player; int successor = -1; };
    LegacyState legacy;
    float sampleTimer=0, saveTimer=0, deathHold=0, rebirthGlow=0, noticeTimer=10;
    bool deathLatch=false, showJournal=false;
    int selected=-1;
    std::string notice="A life leaves a trace. Walk, gather, then hold X to pass it on.";
    LifePosition PlayerPosition() const { LifePosition p;p.cx=chunkX;p.cy=chunkY;p.x=localX;p.y=localY;return p; }
    void Notice(const std::string& text) {notice=text;noticeTimer=7;}
    void Sample() {
        legacy.current.trail.push_back(PlayerPosition());
        if(legacy.current.trail.size()>64) legacy.current.trail.erase(legacy.current.trail.begin());
    }
    void PassOn() {
        if(!legacy.CanSave()) {Notice("Resolve the save error before creating an inherited life.");return;}
        if(legacy.people.size()>=100000) {Notice("Prototype record capacity reached; existing lives are preserved.");return;}
        Sample();
        Successor npc;npc.position=PlayerPosition();npc.life=legacy.current;
        npc.waypoint=npc.life.trail.size()-1;
        legacy.people.push_back(npc);
        selected=static_cast<int>(legacy.people.size()-1);
        showJournal=true;
        legacy.current=LifeRecord();
        // Keep the next traveler close enough to meet the newly inherited life.
        // This is a temporary rebirth rule, not a finalized game mechanic.
        for(int i=0;i<8;++i) {
            double a=i*6.283185307/8, x=localX+std::cos(a)*1.4,y=localY+std::sin(a)*1.4;
            if(!Blocked(x,y)) {LifePosition p=PlayerPosition();p.x=x;p.y=y;LegacyState::Normalize(p);chunkX=p.cx;chunkY=p.cy;localX=p.x;localY=p.y;break;}
        }
        sampleTimer=0;Sample();rebirthGlow=3;
        Notice("One death. One new life. Approach the teal traveler and press E.");
        Save();
    }
    void UpdateSuccessors(float dt) {
        for(auto& npc:legacy.people) {
            if(std::abs(npc.position.cx-chunkX)>3 || std::abs(npc.position.cy-chunkY)>3 || npc.life.trail.size()<2) continue;
            const auto& target=npc.life.trail[npc.waypoint];
            double dx=LegacyState::RelativeX(target,npc.position.cx)-npc.position.x;
            double dy=LegacyState::RelativeY(target,npc.position.cy)-npc.position.y;
            double distance=std::sqrt(dx*dx+dy*dy);
            double speed=npc.life.movingSeconds>0 ? npc.life.distance/npc.life.movingSeconds : .5;
            speed=(std::max)(.4,(std::min)(7.,speed));
            if(distance<.05) {
                if(npc.waypoint==0) npc.direction=1;
                if(npc.waypoint==npc.life.trail.size()-1) npc.direction=-1;
                npc.waypoint=static_cast<std::size_t>(static_cast<int>(npc.waypoint)+npc.direction);
            } else {
                double step=(std::min)(distance,speed*dt);
                npc.position.x+=dx/distance*step;npc.position.y+=dy/distance*step;
                LegacyState::Normalize(npc.position);
            }
        }
    }

    static std::uint64_t Mix(std::uint64_t v) {
        v += 0x9e3779b97f4a7c15ULL;
        v = (v ^ (v >> 30)) * 0xbf58476d1ce4e5b9ULL;
        v = (v ^ (v >> 27)) * 0x94d049bb133111ebULL;
        return v ^ (v >> 31);
    }
    static int FloorDiv(int a) { return a >= 0 ? a/16 : (a-15)/16; }
    Tile At(int x,int y) {
        int cx=FloorDiv(x), cy=FloorDiv(y);
        Key key(chunkX+cx,chunkY+cy);
        auto it=chunks.find(key);
        if (it==chunks.end()) {
            Chunk tiles;
            for (int j=0;j<16;++j) for (int i=0;i<16;++i) {
                auto hash=Mix(Mix(static_cast<std::uint64_t>(key.first)) ^
                    Mix(static_cast<std::uint64_t>(key.second)+713ULL) ^ Mix(i+j*16+20260908ULL));
                Tile t;
                t.tint=static_cast<float>(hash%100)/100;
                t.road=(i==8 || j==8);
                if (!t.road) {
                    unsigned v=static_cast<unsigned>((hash>>16)%100);
                    if (v<19) t.kind=Tree;
                    else if (v<23) t.kind=Grave;
                    else if (v<25) t.kind=Crystal;
                }
                // Keep a traversable plaza and place a sparse settlement in each chunk.
                if (i>=6 && i<=10 && j>=6 && j<=11) { t.kind=Ground; t.road=true; }
                if (i==8 && j==7) t.kind=Altar;
                if ((i==5 && j==5) || (i==11 && j==5)) t.kind=House;
                if ((i==6 || i==10) && j==10) t.kind=Crystal;
                tiles[j*16+i]=t;
            }
            it=chunks.emplace(key,tiles).first;
        }
        int index=(y-cy*16)*16+(x-cx*16);
        Tile tile=it->second[index];
        if(tile.kind==Crystal && legacy.harvested.count(LegacyState::Harvest(key.first,key.second,index))) tile.kind=Ground;
        return tile;
    }
    bool Blocked(double x,double y) {
        int ix=static_cast<int>(std::floor(x+.5)),iy=static_cast<int>(std::floor(y+.5));
        for (int j=iy-1;j<=iy+1;++j) for (int i=ix-1;i<=ix+1;++i) {
            Kind k=At(i,j).kind;
            if (k==Ground || k==Crystal) continue;
            double radius=k==House ? .78 : (k==Altar ? .61 : .38);
            double dx=x-i,dy=y-j;
            if (dx*dx+dy*dy<radius*radius) return true;
        }
        return false;
    }
    Point Project(double x,double y) const {
        return {width*.5f+static_cast<float>((x-localX)-(y-localY))*48*zoom,
                height*.54f+static_cast<float>((x-localX)+(y-localY))*24*zoom};
    }
    void Diamond(Renderer& r,Point p,float a,float b,Color c) {
        r.Quad({p.x,p.y-b},{p.x+a,p.y},{p.x,p.y+b},{p.x-a,p.y},c);
    }
    void DrawObject(Renderer& r,const Object& o) {
        Point p=Project(o.x,o.y);
        float x=p.x,y=p.y,s=zoom;
        r.Ellipse(x+4*s,y+3*s,(o.kind==House?42:19)*s,8*s,Color(.025f,.04f,.05f,.38f));
        if(o.player || o.successor>=0) {
            const bool inherited=o.successor>=0;
            int mood=inherited ? legacy.people[o.successor].life.mood : legacy.current.mood;
            Color feeling=mood==1 ? Color(.62f,.51f,.83f) : (mood==2 ? Color(.96f,.72f,.35f) : Color(.65f,.94f,.78f));
            if(inherited) {
                Diamond(r,{x,y-61*s},4*s,7*s,Color(feeling.r,feeling.g,feeling.b,1,2.5f));
            }
            // Cloaked traveler with a staff and warm lantern.
            r.Line({x-5*s,y-4*s},{x-6*s,y-14*s},4*s,Color(.17f,.19f,.22f));
            r.Line({x+5*s,y-4*s},{x+4*s,y-14*s},4*s,Color(.17f,.19f,.22f));
            r.Triangle({x,y-44*s},{x-15*s,y-9*s},{x+14*s,y-9*s},inherited?Color(.24f,.58f,.52f):Color(.48f,.28f,.35f));
            r.Triangle({x,y-40*s},{x,y-9*s},{x+14*s,y-9*s},inherited?Color(.14f,.33f,.35f):Color(.28f,.17f,.25f));
            r.Ellipse(x,y-40*s,9*s,10*s,Color(.18f,.15f,.23f));
            r.Rect(x-4*s,y-42*s,8*s,7*s,Color(.76f,.64f,.48f));
            r.Line({x+19*s,y},{x+19*s,y-49*s},3*s,Color(.59f,.44f,.28f));
            // Only the lamp core emits; its halo is produced by post-processing.
            r.Ellipse(x+19*s,y-43*s,4*s,5*s,Color(feeling.r,feeling.g,feeling.b,1,4.f));
        } else if(o.kind==Tree) {
            r.Rect(x-4*s,y-33*s,8*s,33*s,Color(.24f,.20f,.17f));
            for(int k=0;k<3;++k) {
                float base=y-(15+k*19)*s,half=(28-k*6)*s;
                r.Triangle({x,base-43*s},{x-half,base},{x+half,base},Color(.12f+k*.016f,.24f+k*.02f,.22f+k*.02f));
                r.Triangle({x,base-43*s},{x,base},{x+half,base},Color(.09f,.18f+k*.016f,.19f));
            }
        } else if(o.kind==House) {
            r.Quad({x-35*s,y-15*s},{x,y+3*s},{x,y-42*s},{x-35*s,y-60*s},Color(.44f,.38f,.31f));
            r.Quad({x,y+3*s},{x+35*s,y-15*s},{x+35*s,y-60*s},{x,y-42*s},Color(.29f,.28f,.27f));
            r.Quad({x-44*s,y-56*s},{x-6*s,y-83*s},{x+8*s,y-43*s},{x-3*s,y-35*s},Color(.35f,.23f,.26f));
            r.Quad({x-6*s,y-83*s},{x+31*s,y-65*s},{x+44*s,y-56*s},{x+8*s,y-43*s},Color(.23f,.17f,.22f));
            r.Line({x-32*s,y-17*s},{x-32*s,y-54*s},3*s,Color(.19f,.17f,.17f));
            r.Line({x-2*s,y},{x-2*s,y-37*s},3*s,Color(.19f,.17f,.17f));
            r.Rect(x-25*s,y-39*s,10*s,14*s,Color(.95f,.70f,.36f,1,3.f));
            r.Line({x-20*s,y-39*s},{x-20*s,y-25*s},1.5f*s,Color(.20f,.17f,.14f));
            r.Line({x-25*s,y-32*s},{x-15*s,y-32*s},1.5f*s,Color(.20f,.17f,.14f));
            r.Quad({x+10*s,y-3*s},{x+22*s,y-9*s},{x+22*s,y-34*s},{x+10*s,y-28*s},Color(.12f,.14f,.16f));
            r.Rect(x+23*s,y-85*s,8*s,22*s,Color(.30f,.29f,.28f));
        } else if(o.kind==Grave) {
            r.Rect(x-7*s,y-25*s,14*s,24*s,Color(.40f,.46f,.44f));
            r.Ellipse(x,y-25*s,7*s,5*s,Color(.40f,.46f,.44f));
            r.Line({x,y-26*s},{x,y-9*s},2*s,Color(.20f,.28f,.28f));
            r.Line({x-4*s,y-21*s},{x+4*s,y-21*s},2*s,Color(.20f,.28f,.28f));
        } else if(o.kind==Crystal) {
            r.Triangle({x,y-24*s},{x-7*s,y-4*s},{x,y},Color(.43f,.86f,.77f,1,2.8f));
            r.Triangle({x,y-24*s},{x,y},{x+8*s,y-6*s},Color(.21f,.48f,.53f));
        } else if(o.kind==Altar) {
            Diamond(r,{x,y},37*s,18*s,Color(.24f,.28f,.30f));
            for(int k=0;k<12;++k) {
                float a=k*6.2831853f/12;
                r.Line({x+std::cos(a)*22*s,y-5*s+std::sin(a)*10*s},
                    {x+std::cos(a)*27*s,y-5*s+std::sin(a)*13*s},2*s,Color(.59f,.82f,.68f,1,1.4f));
            }
            r.Rect(x-10*s,y-30*s,20*s,23*s,Color(.31f,.35f,.36f));
            Diamond(r,{x,y-30*s},15*s,7*s,Color(.49f,.51f,.46f));
            float fy=y-(47+std::sin(time*1.6f)*3)*s;
            Diamond(r,{x,fy},7*s,13*s,Color(.57f,.88f,.76f,1,4.f));
        }
    }
    void DrawInterface(Renderer& r) {
        const Color ink(.86f,.86f,.75f),muted(.58f,.69f,.66f),accent(.55f,.85f,.72f);
        auto label=[&](float x,float y,const std::string& text,Color color,float available) {
            std::size_t count=available>0 ? static_cast<std::size_t>(available/8) : 0;
            std::string fitted=text.substr(0,count);r.Text(x,y,fitted.c_str(),color);
        };
        float panel=(std::min)(358.f,width-40.f);
        r.Rect(20,20,panel,210,Color(.045f,.065f,.08f,.94f));
        r.Rect(20,20,3,210,accent);
        label(36,43,"THE UNWRITTEN / INHERITANCE",ink,panel-28);
        label(36,65,"ONE DEATH. ONE NEW LIFE.",accent,panel-28);
        std::ostringstream line;
        line<<"LIFE "<<legacy.people.size()+1<<"   /   INHERITED "<<legacy.people.size();
        label(36,91,line.str(),ink,panel-28);
        line.str("");line.clear();line<<LegacyState::Trait(legacy.current)<<" / "<<LegacyState::Mood(legacy.current.mood);
        label(36,113,line.str(),muted,panel-28);
        line.str("");line.clear();line<<"TRAVEL "<<static_cast<int>(legacy.current.distance)<<"   CRYSTALS "<<legacy.current.gathered;
        label(36,135,line.str(),muted,panel-28);
        label(36,157,"1 Calm / 2 Grief / 3 Resolve",muted,panel-28);
        const auto& fx=r.Effects().settings;
        line.str("");line.clear();
        line<<"POST "<<(r.Effects().IsReady()?(fx.enabled?"ON":"OFF"):"UNAVAILABLE")
            <<" / EXP "<<std::fixed<<std::setprecision(2)<<fx.exposure;
        label(36,179,line.str(),accent,panel-28);
        label(36,199,std::string("BLOOM ")+(fx.bloom?"ON":"OFF")+" / VIG "+(fx.vignette?"ON":"OFF")+" / BLUR "+(fx.edgeBlur?"ON":"OFF"),muted,panel-28);
        label(36,217,"F1-4 toggle / F5-6 exp / F7 reset",muted,panel-28);

        if(showJournal && height>490 && (width>=820 || height>670)) {
            float w=(std::min)(374.f,width-40.f),x=width>=820 ? width-w-20.f : 20.f;
            float y=width>=820 ? 20.f : 240.f;
            r.Rect(x,y,w,204,Color(.045f,.065f,.08f,.96f));r.Rect(x,y,3,204,accent);
            label(x+16,y+24,"MEMORY / [ ] BROWSE / J CLOSE",accent,w-30);
            int index=selected>=0 ? selected : static_cast<int>(legacy.people.size())-1;
            if(index>=0 && index<static_cast<int>(legacy.people.size())) {
                const auto& life=legacy.people[index].life;
                line.str("");line.clear();line<<"TRAVELER "<<index+1<<" / "<<LegacyState::Trait(life);
                label(x+16,y+49,line.str(),ink,w-30);
                label(x+16,y+72,std::string("Chosen feeling: ")+LegacyState::Mood(life.mood),muted,w-30);
                line.str("");line.clear();line<<"Life: "<<static_cast<int>(life.seconds)<<"s / Steps: "<<static_cast<int>(life.distance);
                label(x+16,y+96,line.str(),ink,w-30);
                line.str("");line.clear();line<<"Crystals: "<<life.gathered<<" / Trail: "<<life.trail.size();
                label(x+16,y+118,line.str(),ink,w-30);
                label(x+16,y+144,"I walk the path you left behind.",accent,w-30);
                float run=life.movingSeconds>0 ? static_cast<float>(life.runSeconds/life.movingSeconds) : 0;
                r.Rect(x+16,y+156,w-32,5,Color(.16f,.22f,.23f));
                r.Rect(x+16,y+156,(w-32)*run,5,accent);
                label(x+16,y+186,"Running share of movement",muted,w-30);
            } else label(x+16,y+55,"Your first inherited life awaits.",ink,w-30);
        }
        float bottom=static_cast<float>(height)-111;
        r.Rect(20,bottom,width-40.f,91,Color(.045f,.065f,.08f,.95f));
        label(36,bottom+20,"WASD move / SHIFT run / E gather or meet / HOLD X pass on",ink,width-70.f);
        label(36,bottom+40,"J memory / 1-3 feeling / +/- zoom / G grid / R home / ESC save & exit",muted,width-70.f);
        line.str("");line.clear();line<<"CHUNK "<<chunkX<<","<<chunkY<<" / LOADED "<<chunks.size()<<" / "<<legacy.saveStatus;
        label(36,bottom+65,line.str(),legacy.saveStatus.find("ERROR")!=std::string::npos ||
            legacy.saveStatus.find("FAILED")!=std::string::npos || !legacy.CanSave()?Color(1,.58f,.40f):accent,width-70.f);
        if(deathHold>0) {
            float w=(std::min)(390.f,width-40.f),x=(width-w)*.5f;
            r.Rect(x,bottom-87,w,55,Color(.10f,.08f,.13f,.96f));
            label(x+14,bottom-64,"Passing on... Release X to cancel",ink,w-28);
            r.Rect(x+14,bottom-50,(w-28)*(std::min)(1.f,deathHold/1.5f),4,accent);
        } else if(noticeTimer>0 && height>400) {
            float w=(std::min)(710.f,width-40.f),x=(width-w)*.5f;
            r.Rect(x,bottom-44,w,30,Color(.06f,.09f,.10f,.94f));
            label(x+12,bottom-24,notice,ink,w-24);
        }
        if(rebirthGlow>0) {
            float alpha=rebirthGlow/3*.13f;
            r.Rect(0,0,static_cast<float>(width),static_cast<float>(height),Color(.50f,.82f,.72f,alpha));
        }
    }
public:
    void OpenSave() {
        legacy.Open();chunkX=legacy.player.cx;chunkY=legacy.player.cy;localX=legacy.player.x;localY=legacy.player.y;
        if(legacy.current.trail.empty()) Sample();
    }
    void Save() {legacy.player=PlayerPosition();legacy.Save();saveTimer=0;}
    void Mood(int value) {legacy.current.mood=value;Notice(std::string("Chosen character mood: ")+LegacyState::Mood(value));Save();}
    void Journal() {showJournal=!showJournal;}
    void Browse(int step) {
        if(legacy.people.empty()) {showJournal=true;return;}
        int count=static_cast<int>(legacy.people.size());
        if(selected<0) selected=count-1;
        selected=(selected+step+count)%count;showJournal=true;
    }
    void Interact() {
        double nearest=2.4;int found=-1;
        for(std::size_t i=0;i<legacy.people.size();++i) {
            const auto& p=legacy.people[i].position;
            if(std::abs(p.cx-chunkX)>1 || std::abs(p.cy-chunkY)>1) continue;
            double dx=LegacyState::RelativeX(p,chunkX)-localX,dy=LegacyState::RelativeY(p,chunkY)-localY;
            double d=std::sqrt(dx*dx+dy*dy);
            if(d<nearest) {nearest=d;found=static_cast<int>(i);}
        }
        if(found>=0) {
            selected=found;showJournal=true;
            Notice(std::string("This life remembers being ")+LegacyState::Trait(legacy.people[found].life)+".");return;
        }
        if(!legacy.CanSave()) {Notice("Resolve the save error before changing this world.");return;}
        int px=static_cast<int>(std::floor(localX+.5)),py=static_cast<int>(std::floor(localY+.5));
        for(int y=py-1;y<=py+1;++y) for(int x=px-1;x<=px+1;++x) {
            if(At(x,y).kind!=Crystal || (x-localX)*(x-localX)+(y-localY)*(y-localY)>2.25) continue;
            if(legacy.harvested.size()>=1000000) {Notice("Prototype harvest capacity reached.");return;}
            int cx=FloorDiv(x),cy=FloorDiv(y),index=(y-cy*16)*16+(x-cx*16);
            legacy.harvested.emplace(chunkX+cx,chunkY+cy,index);++legacy.current.gathered;
            Notice("Crystal gathered. This place will remember, even after death.");Save();return;
        }
        Notice("Move near a crystal or an inherited traveler, then press E.");
    }
    void Resize(int w,int h) { width=w>0?w:1; height=h>0?h:1; }
    void ToggleGrid() { grid=!grid; }
    void Zoom(float amount) { zoom=(std::max)(.65f,(std::min)(1.6f,zoom+amount)); }
    void Home() {
        chunkX=chunkY=0;localX=8;localY=11;chunks.clear();
        legacy.current.trail.clear();Sample();Save();
        Notice("Returned home. Lives and gathered crystals are preserved.");
    }
    void Update(float dt,float horizontal,float vertical,bool fast,bool passing) {
        time+=dt;
        rebirthGlow=(std::max)(0.f,rebirthGlow-dt);noticeTimer=(std::max)(0.f,noticeTimer-dt);
        if(!passing) {deathHold=0;deathLatch=false;}
        if(passing && !deathLatch) {
            deathHold+=dt;
            if(deathHold>=1.5f) {deathLatch=true;deathHold=0;PassOn();}
        }
        legacy.current.seconds+=dt;
        float length=std::sqrt(horizontal*horizontal+vertical*vertical);
        if(length>0 && !passing) {
            horizontal/=length; vertical/=length;
            // Inverse isometric projection: WASD follows the screen axes.
            double dx=(horizontal+vertical)*.70710678,dy=(vertical-horizontal)*.70710678;
            double speed=fast?7:3.5;
            double oldX=localX,oldY=localY;
            if(!Blocked(localX+dx*speed*dt,localY)) localX+=dx*speed*dt;
            if(!Blocked(localX,localY+dy*speed*dt)) localY+=dy*speed*dt;
            double moved=std::sqrt((localX-oldX)*(localX-oldX)+(localY-oldY)*(localY-oldY));
            legacy.current.distance+=moved;
            if(moved>.0001) {legacy.current.movingSeconds+=dt;if(fast) legacy.current.runSeconds+=dt;}
            while(localX<0) {localX+=16;--chunkX;}
            while(localX>=16) {localX-=16;++chunkX;}
            while(localY<0) {localY+=16;--chunkY;}
            while(localY>=16) {localY-=16;++chunkY;}
        }
        sampleTimer+=dt;saveTimer+=dt;
        if(sampleTimer>=.75f) {sampleTimer=0;Sample();}
        UpdateSuccessors(dt);
        if(saveTimer>=10) Save();
    }
    void Draw(Renderer& r) {
        r.Begin();
        int radius=static_cast<int>(std::ceil((width/192.f+height/96.f)/zoom))+7;
        int px=static_cast<int>(std::floor(localX)),py=static_cast<int>(std::floor(localY));
        std::vector<Object> objects;
        for(int y=py-radius;y<=py+radius;++y) for(int x=px-radius;x<=px+radius;++x) {
            Point p=Project(x,y);
            if(p.x < -100*zoom || p.x>width+100*zoom || p.y < -40*zoom || p.y>height+120*zoom) continue;
            Tile t=At(x,y);
            Color c=t.road ? Color(.32f+t.tint*.045f,.31f+t.tint*.04f,.27f+t.tint*.035f)
                          : Color(.13f+t.tint*.045f,.22f+t.tint*.05f,.20f+t.tint*.04f);
            Diamond(r,p,48*zoom+.35f,24*zoom+.2f,c);
            if(grid) {
                r.Line({p.x-48*zoom,p.y},{p.x,p.y-24*zoom},1,Color(.55f,.72f,.61f,.25f));
                r.Line({p.x,p.y-24*zoom},{p.x+48*zoom,p.y},1,Color(.55f,.72f,.61f,.25f));
            }
            if(t.kind!=Ground) objects.push_back({static_cast<float>(x),static_cast<float>(y),static_cast<float>(x+y),t.kind,false});
        }
        objects.push_back({static_cast<float>(localX),static_cast<float>(localY),static_cast<float>(localX+localY),Ground,true});
        for(std::size_t i=0;i<legacy.people.size();++i) {
            const auto& p=legacy.people[i].position;
            if(std::abs(p.cx-chunkX)>radius/16+2 || std::abs(p.cy-chunkY)>radius/16+2) continue;
            float x=static_cast<float>(LegacyState::RelativeX(p,chunkX)),y=static_cast<float>(LegacyState::RelativeY(p,chunkY));
            Point screen=Project(x,y);
            if(screen.x<-100 || screen.x>width+100 || screen.y<-50 || screen.y>height+100) continue;
            objects.push_back({x,y,x+y,Ground,false,static_cast<int>(i)});
        }
        std::stable_sort(objects.begin(),objects.end(),[](const Object& a,const Object& b){return a.depth<b.depth;});
        for(const auto& object:objects) DrawObject(r,object);
        // Release distant procedural chunks; they reproduce from the same seed on return.
        int keep=radius/16+2;
        for(auto it=chunks.begin();it!=chunks.end();) {
            if(it->first.first<chunkX-keep || it->first.first>chunkX+keep ||
               it->first.second<chunkY-keep || it->first.second>chunkY+keep) it=chunks.erase(it);
            else ++it;
        }
        r.FinishScene();
        DrawInterface(r);
        r.Flush();
    }
};
