#include <cmath>
#include <M5Unified.h>
#include <esp_heap_caps.h>
constexpr size_t RATE=16000, LIMIT=RATE*30, CHUNK=320;
int16_t* audio=nullptr;
size_t used=0;
bool recording=false, playing=false;
M5Canvas ui(&M5.Display);
float level=0;
void screen(const char* title){
 const uint16_t bg=0x0841, muted=0x94B2, accent=recording?0xFA49:0x2DDA;
 ui.fillSprite(bg);
 ui.setTextSize(1);
 ui.setTextColor(muted);
 ui.setCursor(10,8);ui.print("HELPERMIC");
 ui.setCursor(188,8);ui.printf("%d%%",int(M5.Power.getBatteryLevel()));
 ui.drawFastHLine(10,22,220,0x3186);
 ui.fillCircle(15,35,4,accent);
 ui.setTextColor(TFT_WHITE);ui.setCursor(25,31);ui.print(title);
 ui.setTextSize(2);ui.setCursor(10,47);ui.printf("%04.1f / 30s",double(used)/RATE);
 for(int i=0;i<36;i++){
  int h=recording?2+int(level*(0.25f+0.75f*abs(sinf(i*0.7f+millis()*0.008f)))):2;
  ui.fillRoundRect(12+i*6,84-h/2,3,h,1,accent);
 }
 ui.fillRoundRect(10,103,220,5,2,0x3186);
 int w=int(220.0*used/LIMIT);if(w>0)ui.fillRoundRect(10,103,w,5,2,accent);
 ui.setTextSize(1);ui.setTextColor(muted);ui.setCursor(10,119);
 ui.print(recording?"Release M5 to save":"M5: record   B: play");
 ui.pushSprite(0,0);
}
void stopRec(){
 recording=false;
 M5.Mic.end();
 screen("SAVED IN RAM");
}
void setup(){
 auto cfg=M5.config();
 M5.begin(cfg);
 M5.Display.setRotation(1);
 ui.setColorDepth(16);ui.createSprite(240,135);
 M5.Speaker.end();
 audio=(int16_t*)heap_caps_malloc(LIMIT*sizeof(int16_t),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
 screen(audio?"READY":"NO PSRAM");
}
void loop(){
 M5.update();
 if(!audio){delay(100);return;}
 if(playing && !M5.Speaker.isPlaying()){
  M5.Speaker.end();playing=false;screen("READY");
 }
 if(M5.BtnA.wasPressed() && !playing){
  used=0;
  M5.Speaker.end();
  recording=M5.Mic.begin();
  screen(recording?"RECORDING":"MIC ERROR");
 }
 if(recording){
  if(!M5.BtnA.isPressed() || used+CHUNK>LIMIT){stopRec();}
  else if(M5.Mic.record(audio+used,CHUNK,RATE)){
   while(M5.Mic.isRecording()){delay(1);}
   used+=CHUNK;
   int peak=0;for(size_t i=used-CHUNK;i<used;i++){int v=abs(int(audio[i]));if(v>peak)peak=v;}
   level=0.65f*level+0.35f*fminf(30.0f,peak/350.0f);
   if(used%(CHUNK*3)==0)screen("RECORDING");
  }
 }
 if(!recording && !playing && used && M5.BtnB.wasPressed()){
  M5.Mic.end();
  M5.Speaker.begin();
  M5.Speaker.setVolume(100);
  playing=M5.Speaker.playRaw(audio,used,RATE,false,1,0);
  screen(playing?"PLAYING":"PLAY ERROR");
 }
 delay(1);
}
