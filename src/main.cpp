#include <M5Unified.h>
#include <esp_heap_caps.h>
constexpr size_t RATE=16000, LIMIT=RATE*30, CHUNK=320;
int16_t* audio=nullptr;
size_t used=0;
bool recording=false, playing=false;
void screen(const char* title){
 M5.Display.fillScreen(TFT_BLACK);
 M5.Display.setCursor(6,8);
 M5.Display.setTextColor(TFT_WHITE);
 M5.Display.setTextSize(2);
 M5.Display.println(title);
 M5.Display.printf("%.1f / 30 s\n", double(used)/RATE);
 M5.Display.setTextSize(1);
 M5.Display.println("A: hold to record\nB: play last recording");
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
   if(used%RATE==0)screen("RECORDING");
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
