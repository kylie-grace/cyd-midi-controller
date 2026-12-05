// SPDX-License-Identifier: MIT
// Actual menu rendering/dispatch with display, transport and return stand-ins.
#include <cassert>
#include <cstdio>
#include <string>
#include <vector>
#include "menu_layout.h"
#include "board_port.h"
#ifdef NDEBUG
#error Assertions must stay enabled
#endif
using String = std::string;
enum AppMode {KEYBOARD,SEQUENCER,BOUNCING_BALL,PHYSICS_DROP,RANDOM_GENERATOR,XY_PAD,ARPEGGIATOR,GRID_PIANO,AUTO_CHORD,LFO};
constexpr unsigned THEME_BG=0, THEME_SURFACE=1, THEME_PRIMARY=2, THEME_TEXT=3, THEME_TEXT_DIM=4, THEME_ERROR=5, THEME_SUCCESS=6;
struct AppIcon { String name,symbol; uint16_t color; AppMode mode; };
AppIcon apps[]={
 {"KEYS","",7,KEYBOARD},{"BEATS","",7,SEQUENCER},{"ZEN","",7,BOUNCING_BALL},
 {"DROP","",7,PHYSICS_DROP},{"RNG","",7,RANDOM_GENERATOR},{"XY PAD","",7,XY_PAD},
 {"ARP","",7,ARPEGGIATOR},{"GRID","",7,GRID_PIANO},{"CHORD","",7,AUTO_CHORD},{"LFO","",7,LFO}};
int numApps=10;
struct {int x=0,y=0;} touch;
bool deviceConnected=false;
struct Text {String value;int x,y,font;};
struct Icon {int x,y,w,h;AppMode mode;};
struct Button {int x,y,w,h;String name;};
std::vector<Text> texts;
std::vector<Icon> icons;
std::vector<Button> buttons;
struct Display {
 void fillScreen(unsigned) {texts.clear();icons.clear();buttons.clear();}
 void fillRect(int,int,int,int,unsigned) {}
 void drawFastHLine(int,int,int,unsigned) {}
 void setTextColor(unsigned,unsigned) {}
 void drawString(const String& text,int x,int y,int font) {texts.push_back({text,x,y,font});}
 void drawCentreString(const String& text,int x,int y,int font) {texts.push_back({text,x,y,font});}
 void fillRoundRect(int,int,int,int,int,unsigned) {}
 void drawRoundRect(int,int,int,int,int,unsigned) {}
} tft;
void drawRoundButton(int x,int y,int w,int h,const String& name,unsigned) {buttons.push_back({x,y,w,h,name});}
void drawAppGraphics(AppMode mode,int x,int y,int size) {icons.push_back({x,y,size,size,mode});}
bool midiIsConnected() {return false;}
const char* midiConnectionLabel() {return "USB / Bluetooth waiting";}
bool returnWorks=true;
int returnCalls=0,modeCalls=0,selected=-1;
bool cydReturnToLauncher() {++returnCalls;return returnWorks;}
void enterMode(AppMode mode) {++modeCalls;selected=int(mode);}
#include "production-menu.h"
bool inside(int px,int py,int x,int y,int w,int h) {return px>=x&&py>=y&&px<x+w&&py<y+h;}
int main() {
 drawMenu();
 assert(icons.size()==10);
 for(int i=0;i<10;++i) assert(int(icons[i].mode)==i);
#if defined(CYD_FREENOVE)
 assert(buttons.size()==1 && buttons[0].name=="Launcher");
 const auto nav=buttons[0];
 assert(nav.y+nav.h<=34 && nav.x>=220 && nav.w>=80 && nav.h>=24);
 assert(icons[0].w*icons[0].h>=40*40*19/10); // At least90% more icon area.
 int lowerEdge=0;
 for(int i=0;i<10;++i) {
  const auto icon=icons[i];
  assert(icon.x>=0 && icon.y>nav.y+nav.h && icon.x+icon.w<=320);
  const Text* label=nullptr;
  for(const auto& text:texts) if(text.value==apps[i].name) label=&text;
  assert(label && label->font==2 && label->x==icon.x+icon.w/2 && label->y>=icon.y+icon.h);
  assert(label->y+16<=220);
  if(label->y+16>lowerEdge) lowerEdge=label->y+16;
 }
 assert(lowerEdge<=210);
 bool statusFound=false;
 for(const auto& text:texts) if(text.value==midiConnectionLabel()) {assert(text.y>=220);statusFound=true;}
 assert(statusFound);
 // Every real physical pixel dispatches to exactly the drawn icon+name or nav.
 for(int py=0;py<320;++py) for(int px=0;px<480;++px) {
  int x,y;assert(cydboard::logicalTouch(px,py,x,y));
  int expected=-1,matches=0;
  for(int i=0;i<10;++i) {
   const auto icon=icons[i];
   if(inside(x,y,icon.x,icon.y,icon.w,icon.h+4+16)) {expected=i;++matches;}
  }
  const bool navHit=inside(x,y,nav.x,nav.y,nav.w,nav.h);
  assert(matches<=1 && !(navHit && matches));
  touch.x=x;touch.y=y;modeCalls=returnCalls=0;selected=-1;
  handleMenuTouch();
  assert(returnCalls==(navHit?1:0));
  assert(modeCalls==(expected<0?0:1));assert(selected==expected);
 }
 // Failed return must leave modes idle and keep the error below their controls.
 returnWorks=false;touch.x=nav.x+nav.w/2;touch.y=nav.y+nav.h/2;
 modeCalls=returnCalls=0;handleMenuTouch();
 assert(returnCalls==1 && modeCalls==0);
 assert(texts.back().value=="Return unavailable. Try again." && texts.back().y>=220);
 puts("PASS Freenove menu: rendered layout, all153600 physical pixels, label targets, gaps, navigation isolation and return-error placement");
#else
 assert(buttons.empty());
 for(int i=0;i<10;++i) {
  const auto icon=icons[i];assert(icon.w==40 && icon.h==40);
  assert(icon.x==44+(i%5)*48 && icon.y==65+(i/5)*63);
  touch.x=icon.x+20;touch.y=icon.y+20;modeCalls=returnCalls=0;selected=-1;
  handleMenuTouch();assert(modeCalls==1&&selected==i&&returnCalls==0);
 }
 puts("PASS original CYD menu: unchanged geometry and ten mode selections");
#endif
}
