/*
Copyright 2022 Lee Taek Hee (Tech University of Korea)
This program is free software: you can redistribute it and/or modify
it under the terms of the What The Hell License. Do it plz.
This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY.
*/
#include "stdafx.h"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include "Dependencies/glew.h"
#include "Dependencies/freeglut.h"
#include "Renderer.h"
#include "Prototype.h"
#include <chrono>
#include <iostream>

namespace {
Renderer* renderer = nullptr;
Prototype world;
bool keys[256] = {};
using Clock = std::chrono::steady_clock;
auto lastTick = Clock::now();

unsigned char Lower(unsigned char key) { return key>='A' && key<='Z' ? key-'A'+'a' : key; }
void Cleanup() { if(renderer) world.Save();delete renderer;renderer=nullptr; }
void Display() { if(renderer) {world.Draw(*renderer);glutSwapBuffers();} }
void Resize(int w,int h) { if(renderer) renderer->Resize(w,h);world.Resize(w,h); }
void KeyDown(unsigned char key,int,int) {
    key=Lower(key);
    if(!keys[key]) {
        if(key==27) {glutLeaveMainLoop();return;}
        if(key=='g') world.ToggleGrid();
        if(key=='r') world.Home();
        if(key=='e') world.Interact();
        if(key=='j') world.Journal();
        if(key=='[') world.Browse(-1);
        if(key==']') world.Browse(1);
        if(key>='1' && key<='3') world.Mood(key-'1');
        if(key=='+' || key=='=') world.Zoom(.1f);
        if(key=='-' || key=='_') world.Zoom(-.1f);
    }
    keys[key]=true;
}
void KeyUp(unsigned char key,int,int) {keys[Lower(key)]=false;}
void SpecialKey(int key,int,int) {
    if(!renderer) return;
    auto& fx=renderer->Effects().settings;
    switch(key) {
    case GLUT_KEY_F1: fx.enabled=!fx.enabled;break;
    case GLUT_KEY_F2: fx.bloom=!fx.bloom;break;
    case GLUT_KEY_F3: fx.vignette=!fx.vignette;break;
    case GLUT_KEY_F4: fx.edgeBlur=!fx.edgeBlur;break;
    case GLUT_KEY_F5: fx.exposure=(std::max)(.25f,fx.exposure-.1f);break;
    case GLUT_KEY_F6: fx.exposure=(std::min)(3.f,fx.exposure+.1f);break;
    case GLUT_KEY_F7: fx=PostProcessing::Settings();break;
    }
    glutPostRedisplay();
}
void Tick(int) {
    if(!renderer) return;
    auto now=Clock::now();
    float dt=std::chrono::duration<float>(now-lastTick).count();
    lastTick=now;
    dt=(std::min)(dt,.05f);
    // Windows focus loss must not leave movement keys stuck.
    bool focused=GetForegroundWindow()==GetActiveWindow();
    if(!focused) for(bool& key:keys) key=false;
    bool fast=focused && (GetAsyncKeyState(VK_SHIFT)&0x8000)!=0;
    world.Update(focused?dt:0.f,(keys['d']?1.f:0.f)-(keys['a']?1.f:0.f),
                    (keys['s']?1.f:0.f)-(keys['w']?1.f:0.f),fast,keys['x']);
    glutPostRedisplay();
    glutTimerFunc(16,Tick,0);
}
}
int main(int argc,char** argv)
{
    glutInit(&argc,argv);
    glutInitContextVersion(3,3);
    glutInitContextProfile(GLUT_COMPATIBILITY_PROFILE);
    glutInitDisplayMode(GLUT_DOUBLE|GLUT_RGBA);
    glutInitWindowSize(1280,800);
    glutCreateWindow("The Unwritten - 2.5D world prototype");
    glutSetOption(GLUT_ACTION_ON_WINDOW_CLOSE,GLUT_ACTION_GLUTMAINLOOP_RETURNS);
    glewExperimental=GL_TRUE;
    GLenum result=glewInit();
    if(result!=GLEW_OK || !GLEW_VERSION_3_3) {
        std::cerr << "OpenGL 3.3 compatibility context and successful GLEW initialization are required.\n";
        return 1;
    }
    renderer=new Renderer(1280,800);
    if(!renderer->IsInitialized()) {Cleanup();return 1;}
    world.OpenSave();
    glutDisplayFunc(Display);
    glutReshapeFunc(Resize);
    glutKeyboardFunc(KeyDown);
    glutKeyboardUpFunc(KeyUp);
    glutSpecialFunc(SpecialKey);
    glutCloseFunc(Cleanup); // Release GPU objects while the context still exists.
    glutIgnoreKeyRepeat(1);
    lastTick=Clock::now();
    glutTimerFunc(0,Tick,0);
    std::cout << "WASD move | E gather/meet | Hold X pass on | J memory | 1-3 mood | Esc save/exit\n";
    glutMainLoop();
    world.Save();
    return 0;
}
