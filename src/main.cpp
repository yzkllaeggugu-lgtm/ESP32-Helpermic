#include <Arduino.h>

// Arduino-ESP32 2.0.17 calls the weak btInUse() hook in initArduino(),
// BEFORE setup(). Without a strong override it permanently releases BTDM
// controller memory, causing esp_bt_controller_init() to fail 0x103.
// Keep C linkage: the ESP32 Arduino core implementation is compiled as C.
extern "C" bool btInUse() { return true; }
#include <cmath>
#include <vector>
#include <algorithm>
#include <M5Unified.h>
#include <esp_heap_caps.h>
#include <esp_system.h>
#include "BluetoothLink.h"
#include "MathLayout.h"
#include "HudRenderer.h"
#include "LiveText.h"
#include "RichMarkdown.h"
#include "RichGlyphs.h"
#include "HybridText.h"
#include <atomic>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <Preferences.h>
#include <ArduinoJson.h>

constexpr char VERSION[] = "0.7.1";
// Buffer two blocks ahead: the previous 320-sample capture loop emptied
// M5Unified's recording queue every 20 ms, repeatedly resetting its filters.
constexpr size_t RATE = 16000, LIMIT = RATE * 30, CHUNK = 1024, HEADROOM = 1024;
constexpr size_t MAX_SETUP_BODY = 1536;
constexpr uint32_t HEALTH_INTERVAL_MS = 10000, INBOX_INTERVAL_MS = 2000;
constexpr uint16_t BG = hm::Background, MUTED = hm::Muted, LINE = 0x2148;
constexpr uint16_t UI_BLUE = hm::Blue, UI_RED = 0xFA49, UI_GREEN = hm::Green;

M5Canvas ui(&M5.Display);
Preferences prefs;
String phoneToken, message, title = "READY";
bool configuring = false;
helpermicbt::BluetoothLink bluetooth;
char bluetoothName[32]{}, bluetoothAddress[18]{};
String bluetoothError;
bool recording = false, busy = false, resultPage = false, uiReady = false;
bool aHeld = false, bHeld = false, pendingRecording = false, pendingSetup = false;
bool wasConnected = false, phoneOnline = false, phoneReady = false;
struct PhoneNote { String id, title; };
std::vector<PhoneNote> phoneNotes;
bool notesMenu = false, notesViewing = false, notesLoading = false, pendingNotesMenu = false;
size_t selectedNote = 0;
// Temporary display state only: the phone owns chat IDs, history and context.
static const char *const MENU_ITEMS[] = {"Continue chat", "New chat", "My chats", "Quick request", "Notes", "Settings", "Back"};
constexpr size_t MENU_COUNT = sizeof(MENU_ITEMS) / sizeof(MENU_ITEMS[0]);
struct ChatSummary { String id, title; unsigned count; };
std::vector<ChatSummary> phoneChats;
String activeChatTitle, menuError;
bool mainMenu = false, chatsMenu = false, chatsLoading = false, settingsMenu = false;
size_t selectedSetting = 0;
size_t selectedMenu = 0, selectedChat = 0;
uint32_t lastShortM5 = 0;
constexpr uint32_t DOUBLE_CLICK_MS = 370;
uint32_t aStart = 0, bStart = 0, lastDraw = 0, lastHealth = 0, lastInbox = 0;
String lastInboxId, pendingInboxId, pendingInboxTitle, pendingInboxText, pendingAck;
uint8_t *storage = nullptr;
int16_t *audio = nullptr;
size_t used = 0;
float level = 0;
// Completed buffers (only) are valid for upload. The producer owns reserved
// offsets; its release callback runs on the M5Unified capture task.
std::atomic<size_t> captureCompleted{0}, captureReserved{0};
std::atomic<bool> captureEnabled{false}, captureFailed{false};
std::atomic<bool> liveEnded{false}, liveAborted{false};
std::atomic<size_t> liveFinalSamples{0};
bool liveRecording=false, phoneLiveSpeech=false;
String livePreview;
hm::LiveText liveText;

void onMicrophoneBlock(void *, void *data, size_t samples) {
  // Library invokes us after releasing the filled buffer. Maintain a second
  // queued request BEFORE the current one finishes, so audio is gapless.
  const size_t at = captureCompleted.fetch_add(samples, std::memory_order_release);
  if (at + samples > LIMIT) { captureFailed.store(true, std::memory_order_release); return; }
  if (!captureEnabled.load(std::memory_order_acquire)) return;
  const size_t next = captureReserved.load(std::memory_order_relaxed);
  if (next >= LIMIT) return;
  const size_t count = std::min(CHUNK, LIMIT - next);
  captureReserved.store(next + count, std::memory_order_relaxed);
  // record() from this callback at the same rate is explicitly supported by
  // M5Unified 0.2.29. Never call begin() or end() in this callback.
  if (!M5.Mic.record(audio + next, count, RATE)) captureFailed.store(true, std::memory_order_release);
}

std::vector<String> lines;
std::vector<uint8_t> lineStyles;
std::vector<richmd::Row> richLines;
size_t topLine = 0, visibleResultEnd = 0;

enum class JobKind : uint8_t { LiveRecording, Health, Inbox, Acknowledge, Recording, BluetoothHello, NotesList, NoteDetail, ChatsList, ChatAction };
enum class JobStage : uint8_t { Connecting, Uploading, Queued, Transcribing, Thinking };
struct WorkerState {
  bool active = false, finished = false, success = false, ready = false;
  JobKind kind = JobKind::Health;
  JobStage stage = JobStage::Connecting;
  String result, heading, identifier, preview;
  bool liveCapable=false;
  uint32_t generation = 0;
  bool saveBluetooth = false, saveComplete = false, saveSuccess = false;
} worker;
SemaphoreHandle_t workerMutex = nullptr;
std::atomic<bool> cancelWorker(false);

bool phoneLinkReady() { return bluetooth.snapshot().authenticated; }
void startBluetoothSetup();
void startBluetooth(bool pairing);
bool workerActive();

bool validToken(const String &token) {
  if (token.length() != 64) return false;
  for (size_t i = 0; i < token.length(); ++i)
    if (!((token[i] >= '0' && token[i] <= '9') || (token[i] >= 'a' && token[i] <= 'f'))) return false;
  return true;
}
// Frame and transition state belong only to the UI task.
hm::Motion hudMotion;
hm::Tween menuMotion, selectionMotion;
uint32_t bootStarted=0, lastActivity=0, batteryAt=0, answerAt=0;
bool bootActive=false, revealAnswer=false, autoBlank=true;
bool swappedPixels=false, pixelFormatOK=false;
int batteryLevel=0;
uint8_t brightness=145, appliedBrightness=255;
uint16_t* previousFrame=nullptr;
constexpr size_t FramePixels=240*135;
struct MenuVisual {
  String title, label[4], footer;
  int row=-1, count=0, selected=0, first=0, kind=0;
} menuVisual;
const uint8_t BrightnessValues[]={90,145,220};
const char* BrightnessNames[]={"LOW","MEDIUM","HIGH"};
size_t brightnessIndex=1;

void applyBrightness(uint8_t value) {
  if(appliedBrightness!=value) { M5.Display.setBrightness(value); appliedBrightness=value; }
}
void touchUi() {
  lastActivity=millis();
  applyBrightness(brightness);
}
bool powerTick() {
  const uint32_t now=millis(),idle=now-lastActivity;
  const bool active=bootActive||recording||busy||bluetooth.snapshot().confirmation;
  const auto mode=hm::powerMode(idle,active,autoBlank);
  const uint8_t wanted=mode==hm::PowerMode::Off?0:mode==hm::PowerMode::Dim?uint8_t(24):brightness;
  const bool changed=wanted!=appliedBrightness;
  applyBrightness(wanted);
  if(wanted && now-batteryAt>=15000){batteryAt=now;batteryLevel=M5.Power.getBatteryLevel();}
  return changed;
}
void header() {
  hm::frame(ui,VERSION,bluetooth.snapshot().authenticated,batteryLevel);
  ui.setFont(&fonts::Font0);ui.setTextSize(1);ui.setTextWrap(false,false);
}
inline uint16_t nativePixel(uint16_t c) { return swappedPixels?uint16_t((c<<8)|(c>>8)):c; }
inline uint16_t mixPixel(uint16_t a,uint16_t b,int f) {
  a=nativePixel(a);b=nativePixel(b);
  const int g=256-f;
  return nativePixel(uint16_t((((a>>11)*g+(b>>11)*f)>>8)<<11 |
    (((((a>>5)&63)*g+((b>>5)&63)*f)>>8)<<5) | (((a&31)*g+(b&31)*f)>>8)));
}
void captureFrame() {
  if(previousFrame && pixelFormatOK)memcpy(previousFrame,ui.getBuffer(),FramePixels*2);
}
void compositeFrame(float opacity) {
  if(!previousFrame || !pixelFormatOK)return;
  auto* dst=static_cast<uint16_t*>(ui.getBuffer());
  const int a=int(hm::clamp(opacity)*256);
  for(size_t i=0;i<FramePixels;++i)dst[i]=mixPixel(previousFrame[i],dst[i],a);
}
int menuKind() { return mainMenu?1:chatsMenu?2:notesMenu?3:settingsMenu?4:0; }
bool animating() {
  return bootActive||menuMotion.start!=menuMotion.target||selectionMotion.start!=selectionMotion.target||revealAnswer||busy;
}
uint32_t redrawInterval() {
  if(appliedBrightness==0)return 30000;
  if(animating())return 33;
  if(recording)return 60;
  return appliedBrightness==24?30000:15000;
}
void draw();
void redrawIfDue() { if(appliedBrightness && millis()-lastDraw>=redrawInterval())draw(); }

void footer(const char *label) {
  ui.setFont(&fonts::Font0); ui.setTextSize(1); ui.setTextColor(MUTED);
  ui.setCursor(10, 119); ui.print(label);
}
// Match the 12 px body text for math scripts and use native 16 px for main symbols.
void selectMathFont(int size) {
  if(size>=16) ui.setFont(&fonts::efontCN_16_b);
  else ui.setFont(&fonts::efontCN_12);
  ui.setTextSize(1);
}
void selectBodyFont() {
  ui.setFont(&fonts::efontCN_12);
  ui.setTextSize(1);
}
// Use the pinned M5GFX efont variants, rather than faking emphasis with
// asterisks. Lookup the glyph itself: textWidth alone cannot detect missing
// glyphs, because the font returns a default advance for an absent codepoint.
const lgfx::IFont* richFont(uint8_t flags,int size) {
  if(size>=16)return &fonts::efontCN_16_b;
  if((flags&(richmd::Bold|richmd::Italic))==(richmd::Bold|richmd::Italic))return &fonts::efontCN_12_bi;
  if(flags&richmd::Bold)return &fonts::efontCN_12_b;
  if(flags&richmd::Italic)return &fonts::efontCN_12_i;
  return &fonts::efontCN_12;
}
enum GlyphMode:uint8_t { GlyphFont, GlyphNormal, GlyphIcon, GlyphScript, GlyphAccent, GlyphMissing, GlyphInvisible };
struct GlyphMetric {
  uint32_t cp=0xffffffff;
  const lgfx::IFont* font=nullptr;
  uint8_t size=0;
  GlyphMode mode=GlyphMissing;
  int width=0;
};
GlyphMetric glyphCache[192];
GlyphMetric glyphMetric(uint32_t cp,uint8_t flags,int size) {
  const lgfx::IFont* font=richFont(flags,size);
  const size_t key=(cp*31u+size*7u+(flags&3)*19u)%192;
  auto& cache=glyphCache[key];
  if(cache.cp==cp&&cache.font==font&&cache.size==size)return cache;
  GlyphMetric m; m.cp=cp;m.font=font;m.size=size;
  auto fontWidth=[&](const lgfx::IFont* f,uint32_t code)->int{
    if(code>65535)return -1;
    lgfx::FontMetrics fm{};
    f->getDefaultMetric(&fm);
    if(!f->updateFontMetric(&fm,static_cast<uint16_t>(code)))return -1;
    return std::max(1,int(fm.x_advance));
  };
  bool sub=false;
  if(richglyph::invisible(cp)||cp=='\n'||cp=='\r'){m.mode=GlyphInvisible;m.width=0;}
  else if(cp==0x0301||cp==0x0300||cp==0x0308){m.mode=GlyphAccent;m.width=0;}
  else if(richglyph::script(cp,sub)){m.mode=GlyphScript;m.width=6;}
  else {
    const char* normalized=richglyph::normalized(cp);
    const uint32_t lookup=normalized?uint32_t(normalized[0]):cp;
    int w=fontWidth(font,lookup);
    if(w>0){m.mode=GlyphFont;m.width=w;}
    else if(font!=&fonts::efontCN_12&&size<16&&(w=fontWidth(&fonts::efontCN_12,lookup))>0){m.mode=GlyphNormal;m.width=w;}
    else if(richglyph::icon(cp)){m.mode=GlyphIcon;m.width=size>=16?13:10;}
    else if(size>=16&&(w=fontWidth(&fonts::efontCN_12,lookup))>0){m.mode=GlyphNormal;m.width=w;}
    else {m.mode=GlyphMissing;m.width=6*richglyph::missing(cp).size();}
  }
  cache=m;return m;
}
int measureRich(const std::string& value,uint8_t flags,int size=12) {
  int w=0;
  for(size_t i=0;i<value.size();){
    size_t n=richmd::bytes(value,i);const uint32_t cp=richmd::codepoint(value,i,n);
    w+=glyphMetric(cp,flags,size).width;i+=n;
  }
  return w;
}
int paintRich(const std::string& value,uint8_t flags,int size,int x,int y,uint16_t color,bool decorations=true) {
  const int begin=x,w=measureRich(value,flags,size);
  if(decorations&&w>0){
    if(flags&richmd::Code)ui.fillRect(x,y,w,12,hm::rgb(24,44,55));
    else if(flags&richmd::Highlight)ui.fillRect(x,y,w,12,hm::rgb(70,54,22));
    if(flags&richmd::Link)color=UI_BLUE;
    else if(flags&richmd::Code)color=UI_GREEN;
  }
  ui.setTextSize(1);
  int previous=x;
  for(size_t i=0;i<value.size();){
    const size_t n=richmd::bytes(value,i);
    const uint32_t cp=richmd::codepoint(value,i,n);const auto m=glyphMetric(cp,flags,size);
    if(m.mode==GlyphFont||m.mode==GlyphNormal){
      ui.setFont(m.mode==GlyphFont?m.font:&fonts::efontCN_12);
      ui.setTextColor(color);ui.setCursor(x,y+(m.mode==GlyphNormal&&size>=16?3:0));
      const char* normalized=richglyph::normalized(cp);
      if(normalized)ui.print(normalized);
      else ui.print(value.substr(i,n).c_str());
    }else if(m.mode==GlyphScript){
      bool sub=false;char digit[2]={richglyph::script(cp,sub),0};
      ui.setFont(&fonts::Font0);ui.setTextColor(color);
      ui.setCursor(x,y+(sub?size-8:0));ui.print(digit);
    }else if(m.mode==GlyphIcon){
      const char* bitmap=richglyph::icon(cp);
      const int dim=size>=16?12:9,dy=(size-dim)/2;
      if(bitmap)for(int py=0;py<dim;++py)for(int px=0;px<dim;++px)
        if(bitmap[(py*9/dim)*9+px*9/dim]=='#')ui.drawPixel(x+px,y+dy+py,color);
    }else if(m.mode==GlyphMissing){
      ui.setFont(&fonts::Font0);ui.setTextColor(color);ui.setCursor(x,y+(size-8)/2);
      ui.print(richglyph::missing(cp).c_str());
    }else if(m.mode==GlyphAccent&&x>previous){
      int cx=(x+previous)/2;
      if(cp==0x0308){ui.drawPixel(cx-1,y,color);ui.drawPixel(cx+1,y,color);}
      else ui.drawLine(cx-1,y+(cp==0x0301?2:0),cx+1,y+(cp==0x0301?0:2),color);
    }
    if(m.width>0){previous=x;x+=m.width;}
    i+=n;
  }
  if(decorations&&x>begin){
    if(flags&richmd::Underline)ui.drawFastHLine(begin,y+12,x-begin,color);
    if(flags&richmd::Strike)ui.drawFastHLine(begin,y+6,x-begin,color);
  }
  return x-begin;
}
int measureMath(const std::string& text,int size) {
  return measureRich(text,0,size);
}
void paintMath(const stickmath::Box& box,int x,int baseline,uint16_t color) {
  ui.setTextColor(color);
  for(const auto& op:box.ops) {
    if(op.line) {
      ui.drawLine(x+op.x,baseline+op.y,x+op.x2,baseline+op.y2,color);
      // Keep long horizontal rules prominent without bloating small arrow heads.
      if(op.y==op.y2&&std::abs(op.x2-op.x)>=8)
        ui.drawLine(x+op.x,baseline+op.y+1,x+op.x2,baseline+op.y2+1,color);
    } else {
      paintRich(op.text,0,op.size,x+op.x,baseline+op.y,color,false);
    }
  }
  selectBodyFont();
}
String fitLabel(String label, int width) {
  while (label.length() && ui.textWidth(label.c_str()) > width) {
    size_t end = label.length() - 1;
    while (end && (uint8_t(label[end]) & 0xC0) == 0x80) --end;
    label.remove(end);
  }
  return label;
}
void drawLiveText(uint32_t now,bool speech) {
  const int top=speech?76:43,bottom=113,rows=speech?2:5;
  ui.fillRoundRect(8,top-4,224,bottom-top+4,4,hm::Panel);
  ui.drawRoundRect(8,top-4,224,bottom-top+4,4,hm::rgb(40,72,92));
  selectBodyFont();
  liveText.layout(212,[](const std::string& v){return measureRich(v,0);});
  liveText.advance(now,rows);
  ui.setClipRect(12,top,216,bottom-top);
  for(const auto& token:liveText.tokens) {
    const float y=top+token.row*14-liveText.scroll;
    if(y<top-16||y>bottom)continue;
    const float age=hm::ease(hm::elapsed(now,token.born,340));
    const float hot=1-hm::ease(hm::elapsed(now,token.born,900));
    const uint16_t ink=hm::blend(hm::Panel,hm::blend(TFT_WHITE,UI_BLUE,hot),age);
    if(token.text!="\n")paintRich(token.text,0,12,14+token.x,int(y+5*(1-age)),ink,false);
  }
  if(!liveText.tokens.empty()){
    const auto& t=liveText.tokens.back();const int x=std::min(226,14+t.x+measureRich(t.text,0));
    const int y=top+t.row*14-int(liveText.scroll);
    if((now/380)%2==0)ui.fillRect(x,y+1,1,11,UI_BLUE);
  }
  ui.clearClipRect();
}
void renderBase(uint32_t now) {
  header();
  const auto bt=bluetooth.snapshot();
  if(bt.confirmation) {
    ui.setTextColor(UI_BLUE); ui.setCursor(10,31); ui.print("COMPARE WITH PHONE");
    ui.setTextSize(3);ui.setTextColor(TFT_WHITE);ui.setCursor(57,55);ui.printf("%06u",unsigned(bt.number));
    ui.setTextSize(1);ui.setTextColor(MUTED);ui.setCursor(10,91);ui.print("Accept only matching numbers");
    footer("M5: yes   B: no");
  } else if(configuring) {
    hm::text(ui,"BLUETOOTH SETUP",120,30,UI_BLUE,true);
    hm::logo(ui,37,69,.65f,1,(now%600000u)/1000.f);
    ui.setTextColor(TFT_WHITE);ui.setCursor(72,49);ui.print(bluetoothName);
    hm::text(ui,"Pair in phone settings",72,65,MUTED);
    hm::text(ui,bt.serverReady?"Connect in HelperMic":"Starting SPP service",72,79,MUTED);
    if(bt.error){ui.setCursor(72,93);ui.printf("BT 0x%04X %s",unsigned(bt.error),bt.errorStep);}
    else if(!bluetoothError.isEmpty())hm::text(ui,bluetoothError.substring(0,26).c_str(),72,93,UI_RED);
    footer("B: back   M5: confirm code");
  } else if(recording && liveRecording) {
    ui.fillCircle(14,32,3,UI_RED);
    hm::text(ui,"LIVE RECORDING",23,28,UI_RED);
    char sec[16];snprintf(sec,sizeof(sec),"%.1fs",double(used)/RATE);
    hm::text(ui,sec,202,28,MUTED);
    for(int i=0;i<42;++i){
      const int h=3+int(level*(.25f+.75f*std::fabs(std::sin(i*.65f+now*.005f))));
      ui.fillRoundRect(12+i*5,55-h/2,3,h,1,UI_BLUE);
    }
    drawLiveText(now,true);
    if(liveText.tokens.empty())hm::text(ui,"Waiting for speech...",120,88,MUTED,true);
    footer("Release M5 to send");
  } else if(recording) {
      const uint16_t accent=UI_RED;
      ui.fillCircle(15,35,4,accent);ui.setTextColor(TFT_WHITE);ui.setCursor(25,31);ui.print(title);

      ui.setTextSize(2); ui.setCursor(10, 47); ui.printf("%04.1f / 30s", double(used) / RATE);
      for (int i = 0; i < 36; ++i) {
        const int h = 2 + int(level * (0.25f + 0.75f * fabsf(sinf(i * 0.7f + millis() * 0.008f))));
        ui.fillRoundRect(12 + i * 6, 84 - h / 2, 3, h, 1, accent);
      }
      ui.fillRoundRect(10, 103, 220, 5, 2, LINE);
      const int w = int(220.0 * used / LIMIT);
      if (w > 0) ui.fillRoundRect(10, 103, w, 5, 2, accent);
      footer("Release M5 to send");

  } else if(busy && title=="THINKING" && !livePreview.isEmpty()) {
    const float p=hm::ease(hm::elapsed(now,liveText.firstAt,650));
    hm::text(ui,"AI GENERATING",10,29,UI_GREEN);
    hm::text(ui,"LIVE",204,29,UI_BLUE);
    drawLiveText(now,false);
    if(p<1)ui.drawCircle(120,72,8+int(100*p),hm::fade(UI_BLUE,std::sin(3.14159265f*p)*.5f));
    footer("Streaming answer...");
  } else if(busy) {
    hm::Stage stage=hm::Send;
    if(title=="TRANSCRIBING")stage=hm::Wave;
    else if(title=="THINKING")stage=hm::Think;
    hudMotion.set(stage,now);
    hm::busy(ui,hudMotion,now,title.c_str(),message.c_str());
  } else if(resultPage) {
    ui.fillRoundRect(7,25,226,90,4,hm::rgb(9,18,27));
    ui.drawRoundRect(7,25,226,90,4,hm::rgb(40,72,92));
    if(title=="AI ANSWER"||title=="TRANSCRIPT")ui.fillRoundRect(7,30,2,80,1,UI_BLUE);

    ui.setTextColor(UI_BLUE); ui.setCursor(10, 29); ui.print(title);
    ui.setTextColor(MUTED); ui.setCursor(184, 29);
    ui.printf("%u/%u", unsigned(topLine + 1), unsigned(lines.size()));
    ui.setFont(&fonts::efontCN_12); ui.setTextSize(1); ui.setTextColor(TFT_WHITE);
    int y = 42;
    visibleResultEnd = topLine;
    for (size_t i = topLine; i < lines.size(); ++i) {
      const uint8_t style = i < lineStyles.size() ? lineStyles[i] : 0;
      stickmath::Box math;
      const bool formula = style == 4;
      if (formula) math = stickmath::fit(lines[i].c_str(),measureMath,218,72);
      const int h = formula && math.ok ? std::max(14,math.above+math.below+4) : 14;
      if (y+h>116) break;
      if (formula) ui.fillRoundRect(7,y-1,226,h,3,TFT_BLACK);
      else if (style==2) ui.fillRoundRect(7,y-1,226,h,3,0x2104);
      const uint16_t color=formula?TFT_WHITE:style==1?UI_BLUE:style==2?UI_GREEN:style==3?MUTED:TFT_WHITE;
      if (formula && math.ok) paintMath(math,(240-math.w)/2,y+2+math.above,color);
      else {
        int x=style==2||formula?12:10;
        if(i<richLines.size()&&!richLines[i].empty()){
          for(const auto& run:richLines[i])x+=paintRich(run.text,run.style,12,x,y,color);
        }else paintRich(lines[i].c_str(),0,12,x,y,color,false);
        selectBodyFont();
      }
      y+=h;visibleResultEnd=i+1;
    }
    footer(notesViewing ? "M5 up B down Hold B: notes" : "2x M5 menu  M5 up  B down");

  } else {
    const bool ready=bt.authenticated&&phoneOnline&&phoneReady;
    const float t=(now-lastActivity<5000?now%600000u:0)/1000.f;
    hm::logo(ui,120,63,.85f,1,t);
    hm::text(ui,ready?"READY TO RECORD":bt.authenticated?(phoneOnline?"CHECK MODEL IN APP":"OPEN HELPERMIC APP"):"WAITING FOR PHONE",120,96,ready?UI_GREEN:UI_BLUE,true);
    selectBodyFont();ui.setTextColor(MUTED);
    String label=bt.authenticated?(activeChatTitle.isEmpty()?String("Quick request / no context"):String("Chat: ")+activeChatTitle):String("Open Bluetooth in HelperMic");
    label=fitLabel(label,224);ui.setCursor((240-ui.textWidth(label.c_str()))/2,104);ui.print(label);
    footer("Hold M5: REC   2x M5: menu");
  }
}

void snapshotMenu(int kind,uint32_t now) {
  if(!kind)return;
  const bool changed=kind!=menuVisual.kind;
  size_t count=0,selected=0;
  if(kind==1){count=MENU_COUNT;selected=selectedMenu;menuVisual.title="MAIN MENU";}
  else if(kind==2){count=phoneChats.size();selected=selectedChat;menuVisual.title="PHONE CHATS";}
  else if(kind==3){count=phoneNotes.size();selected=selectedNote;menuVisual.title="PHONE NOTES";}
  else {count=4;selected=selectedSetting;menuVisual.title="SETTINGS";}
  const size_t first=count>4?std::min(selected>2?selected-2:0,count-4):0;
  menuVisual.kind=kind;menuVisual.count=int(count);menuVisual.selected=int(selected);menuVisual.first=int(first);
  menuVisual.row=count?int(selected-first):-1;
  menuVisual.footer=menuError.isEmpty()?String("M5 select   B next   Hold B back"):menuError;
  for(int j=0;j<4;++j)menuVisual.label[j]="";
  if((kind==2&&chatsLoading)||(kind==3&&notesLoading)) { menuVisual.row=-1;menuVisual.label[0]="Loading from phone..."; }
  else if(!count) {menuVisual.label[0]=kind==2?"No chats on phone":"No notes on phone";}
  else for(size_t j=0;j<4&&first+j<count;++j) {
    const size_t i=first+j;
    if(kind==1)menuVisual.label[j]=MENU_ITEMS[i];
    else if(kind==2)menuVisual.label[j]=phoneChats[i].title;
    else if(kind==3)menuVisual.label[j]=phoneNotes[i].title;
    else {
      switch(i){
      case 0:menuVisual.label[j]="Bluetooth pairing";break;
      case 1:menuVisual.label[j]=String("Brightness: ")+BrightnessNames[brightnessIndex];break;
      case 2:menuVisual.label[j]=String("Auto screen off: ")+(autoBlank?"ON":"OFF");break;
      default:menuVisual.label[j]="Back";break;
      }
    }
  }
  if(changed) {
    selectionMotion.start=selectionMotion.target=float(std::max(0,menuVisual.row));
    selectionMotion.since=now-270;
  } else if(menuVisual.row>=0)selectionMotion.set(float(menuVisual.row),now,270);
}
void drawMenu(uint32_t now) {
  const int kind=menuKind();
  if(kind)snapshotMenu(kind,now);
  menuMotion.set(kind?1.f:0.f,now,480);
  const float p=menuMotion.at(now);
  if(!menuMotion.moving(now))menuMotion.start=menuMotion.target;
  if(!selectionMotion.moving(now))selectionMotion.start=selectionMotion.target;
  if(p<.005f){if(!kind)selectionMotion.start=selectionMotion.target;return;}
  if(previousFrame&&pixelFormatOK) {
    captureFrame();
    auto* out=static_cast<uint16_t*>(ui.getBuffer());
    const int scale=int(256*(1-.09f*p)),shift=int(22*p);
    const int dim=int(207*p);const uint16_t bg=nativePixel(BG);
    int sx[240];for(int x=0;x<240;++x)sx[x]=120+(x-120+shift)*256/scale;
    for(int y=23;y<116;++y){
      int sy=70+(y-70)*256/scale;
      for(int x=0;x<240;++x) {
        uint16_t src=sy>=23&&sy<116&&sx[x]>=0&&sx[x]<240?previousFrame[sy*240+sx[x]]:bg;
        out[y*240+x]=mixPixel(src,bg,dim);
      }
    }
  }
  const int x=20+int(220*(1-p));
  ui.fillRoundRect(x,23,214,91,6,hm::Panel);
  ui.drawRoundRect(x,23,214,91,6,hm::rgb(53,90,114));
  ui.fillRoundRect(x,28,2,81,1,UI_BLUE);
  hm::text(ui,menuVisual.title.c_str(),x+10,29,UI_BLUE);
  char page[20];snprintf(page,sizeof(page),"%02d/%02d",menuVisual.count?menuVisual.selected+1:0,menuVisual.count);
  hm::text(ui,page,x+169,29,MUTED);
  if(menuVisual.row>=0) {
    const int y=41+int(17*selectionMotion.at(now));
    ui.fillRoundRect(x+6,y,202,17,4,hm::rgb(32,68,92));
    ui.drawRoundRect(x+6,y,202,17,4,hm::rgb(59,135,168));
  }
  selectBodyFont();
  for(int j=0;j<4;++j) {
    if(menuVisual.label[j].isEmpty())continue;
    ui.setTextColor(j==menuVisual.row?TFT_WHITE:MUTED);
    ui.setCursor(x+14,43+j*17);ui.print(fitLabel(menuVisual.label[j],190));
  }
  if(p>.45f) {
    ui.fillRect(0,118,240,17,BG);
    hm::text(ui,menuVisual.footer.c_str(),10,121,hm::fade(MUTED,hm::ease((p-.45f)/.55f)));
  }
}

void draw() {
  if(!uiReady)return;
  const uint32_t now=millis();
  if(!appliedBrightness){lastDraw=now;return;}
  if(bootActive&&now-bootStarted>=3800)bootActive=false;
  if(bluetooth.snapshot().confirmation)bootActive=false;
  if(bootActive) {
    const uint32_t age=now-bootStarted;
    const auto bt=bluetooth.snapshot();
    hm::boot(ui,VERSION,std::min<uint32_t>(age,3100u),storage!=nullptr,bt.serverReady,bt.authenticated,batteryLevel);
    if(age>=3100) {
      if(previousFrame&&pixelFormatOK) {
        captureFrame();renderBase(now);compositeFrame(hm::ease(float(age-3100)/700));
      } else if(age>=3500)renderBase(now);
    }
  } else {
    if(revealAnswer&&resultPage&&!menuKind()&&now-answerAt<hm::Motion::duration) {
      const float p=hm::ease(hm::elapsed(now,answerAt,hm::Motion::duration));
      if(previousFrame&&pixelFormatOK) {
        header();hm::busy(ui,hudMotion,now,title.c_str(),"");
        captureFrame();renderBase(now);compositeFrame(p);
      } else renderBase(now);
      const float flash=std::sin(3.14159265f*p);
      if(flash>.04f)ui.drawCircle(120,71,7+int(106*p),hm::fade(UI_BLUE,flash*.65f));
    } else {revealAnswer=false;renderBase(now);}
    if(!recording&&!busy&&!configuring&&!bluetooth.snapshot().confirmation)drawMenu(now);
    else { menuMotion.start=menuMotion.target=0;selectionMotion.start=selectionMotion.target=0;menuVisual.kind=0; }
  }
  ui.pushSprite(0,0);lastDraw=millis();
}
// Block-level styling remains deliberately compact for the 240x135 LCD.
// Inline styles are parsed into runs and wrapped by actual glyph widths.
richmd::Row markdownLine(const String& input,uint8_t& kind,bool& fenced) {
  String text=input,trimmed=input;trimmed.trim();
  if(trimmed.startsWith("~~~")||(trimmed.length()>=3&&trimmed[0]==char(96)&&trimmed[1]==char(96)&&trimmed[2]==char(96))){
    fenced=!fenced;kind=2;return richmd::Row{{fenced?"CODE:":"",richmd::Code}};
  }
  if(fenced){kind=2;return richmd::Row{{text.c_str(),richmd::Code}};}
  text=trimmed;uint8_t flags=0;
  size_t hashes=0;while(hashes<text.length()&&text[hashes]=='#')++hashes;
  if(hashes>=1&&hashes<=6&&hashes<text.length()&&text[hashes]==' '){
    text.remove(0,hashes+1);text.trim();kind=1;flags=richmd::Bold;
  }else if(text.startsWith(">")){
    text.remove(0,1);text.trim();text="│ "+text;kind=3;flags=richmd::Italic;
  }else if(text.startsWith("- [ ] ")||text.startsWith("- [x] ")||text.startsWith("- [X] ")){
    text=(text[3]==' '?"☐ ":"☑ ")+text.substring(6);
  }else if(text.startsWith("- ")||text.startsWith("* ")||text.startsWith("+ ")){
    text="• "+text.substring(2);
  }
  if(text=="---"||text=="***"||text=="___")return richmd::Row{{"──────────────────",0}};
  return richmd::parse(text.c_str(),flags);
}
void showResult(const String &name,const String &text) {
  touchUi();
  revealAnswer=(name=="AI ANSWER"||name=="TRANSCRIPT")&&busy;
  answerAt=millis();if(revealAnswer)hudMotion.set(hm::Answer,answerAt);
  recording=false;busy=false;resultPage=true;title=name;
  lines.clear();lineStyles.clear();richLines.clear();topLine=0;visibleResultEnd=0;
  selectBodyFont();
  bool codeFence=false;
  auto addWrapped=[&](const richmd::Row& content,uint8_t style){
    if(lines.size()>=500)return;
    const int width=style==2?208:218;
    const auto rows=richmd::wrap(content,width,[](const std::string& glyph,uint8_t flags){return measureRich(glyph,flags);},500-lines.size());
    for(const auto& row:rows){lines.push_back("");lineStyles.push_back(style);richLines.push_back(row);}
  };
  String raw=text;
  size_t cap=std::min(size_t(raw.length()),size_t(notesViewing?9000:6000));
  // Do not truncate inside the continuation bytes of a Unicode character.
  while(cap<raw.length()&&cap&&(uint8_t(raw[cap])&0xc0)==0x80)--cap;
  raw.remove(cap);
  raw.replace("\r\n","\n");
  stickmath::Splitter splitter;
  auto addPlain=[&](String segment){
    uint8_t style=0;
    auto content=markdownLine(segment,style,codeFence);
    addWrapped(content,style);
  };
  auto addMath=[&](const std::string& source){
    for(const auto& row:stickmath::wrap(source,measureMath,218,72)){
      if(lines.size()>=500)break;
      if(row.math){lines.push_back(String(row.source.c_str()));lineStyles.push_back(4);richLines.emplace_back();}
      else addWrapped(richmd::Row{{row.source,richmd::Code}},2);
    }
  };
  for(size_t from=0;from<raw.length()&&lines.size()<500;){
    int end=raw.indexOf('\n',from);if(end<0)end=raw.length();
    String segment=raw.substring(from,size_t(end)),trimmed=segment;trimmed.trim();
    const bool fenceMark=trimmed.startsWith("~~~")||(trimmed.length()>=3&&trimmed[0]==char(96)&&trimmed[1]==char(96)&&trimmed[2]==char(96));
    if(codeFence||(!splitter.pending()&&fenceMark))addPlain(segment);
    else{
      std::string merged;
      if(!splitter.pending()&&hybrid::inlineOnly(segment.c_str(),merged)){
        addPlain(String(merged.c_str()));
        from=size_t(end)+1;continue;
      }
      auto spans=stickmath::displaySpans(splitter.line(segment.c_str()));
      // A matched Markdown delimiter must not become a math subscript
      // merely because bareMath sees e.g. "_word_" or a Unicode index.
      if(spans.size()==1&&spans[0].math&&spans[0].text==std::string(segment.c_str())&&richmd::styled(richmd::parse(segment.c_str())))
        addPlain(segment);
      else for(const auto& span:spans){
        if(lines.size()>=500)break;
        if(span.math)addMath(span.text);
        else addPlain(String(span.text.c_str()));
      }
    }
    from=size_t(end)+1;
  }
  if(splitter.pending())addPlain(String(splitter.finish().c_str()));
  if(lines.empty()){lines.push_back("(empty)");lineStyles.push_back(0);richLines.emplace_back();}
  draw();
}

void error(const String &text) { showResult("ERROR", text); }
void working(const char *name, const char *detail) {
  touchUi(); revealAnswer=false;
  hudMotion.snap(hm::Idle,millis());busy = true; resultPage = false; title = name; message = detail; draw();
}

void loadConfig() {
  // Retain a previous authenticated Bluetooth pairing; never import a legacy
  // Wi-Fi pairing token or start a hotspot. No Wi-Fi driver is initialized.
  const String config=prefs.getString("phone_cfg","");
  JsonDocument doc;
  if(config.length()&&config.length()<=MAX_SETUP_BODY&&!deserializeJson(doc,config)) {
    const String transport=doc["transport"]|"",token=doc["token"]|"";
    if(transport=="bluetooth"&&validToken(token))phoneToken=token;
  }
  brightnessIndex=std::min(size_t(2),size_t(prefs.getUChar("bright_idx",1)));
  brightness=BrightnessValues[brightnessIndex];
  autoBlank=prefs.getBool("auto_blank",true);
}
void startBluetooth(bool pairing) {
  configuring=pairing;
  busy=recording=resultPage=pendingRecording=pendingSetup=false;
  mainMenu=chatsMenu=notesMenu=settingsMenu=notesViewing=false;
  chatsLoading=notesLoading=pendingNotesMenu=false;
  menuMotion.start=menuMotion.target=0;menuVisual.kind=0;
  aHeld=bHeld=false;lastShortM5=0;
  phoneOnline=phoneReady=wasConnected=false;bluetoothError="";
  pendingInboxId="";pendingInboxTitle="";pendingInboxText="";pendingAck="";lastInboxId="";
  M5.Mic.end();touchUi();
  if(pairing)bluetooth.disconnect(bluetooth.snapshot().generation);
  if(!bluetooth.begin(bluetoothName)) {
    bluetoothError="Bluetooth init failed. Try restart.";configuring=true;draw();return;
  }
  bluetooth.setPairing(pairing);
  lastHealth=millis()-HEALTH_INTERVAL_MS;lastInbox=millis()-INBOX_INTERVAL_MS;
  draw();
}
void startBluetoothSetup(){startBluetooth(true);}
void put16(uint8_t *p, uint16_t n) { p[0] = n & 255; p[1] = n >> 8; }
void put32(uint8_t *p, uint32_t n) { for (int i = 0; i < 4; ++i) p[i] = (n >> (8 * i)) & 255; }
void wav(uint8_t *h, uint32_t bytes) {
  memcpy(h, "RIFF", 4); put32(h + 4, bytes + 36); memcpy(h + 8, "WAVEfmt ", 8); put32(h + 16, 16);
  put16(h + 20, 1); put16(h + 22, 1); put32(h + 24, RATE); put32(h + 28, RATE * 2);
  put16(h + 32, 2); put16(h + 34, 16); memcpy(h + 36, "data", 4); put32(h + 40, bytes);
}
void setStage(JobStage stage) {
  xSemaphoreTake(workerMutex, portMAX_DELAY); worker.stage = stage; xSemaphoreGive(workerMutex);
}
void finishWorker(bool success, const String &heading, const String &text, bool ready = false, const String &id = "") {
  xSemaphoreTake(workerMutex, portMAX_DELAY);
  worker.success = success; worker.heading = heading; worker.result = text; worker.ready = ready; worker.identifier = id; worker.finished = true;
  xSemaphoreGive(workerMutex);
}
bool bluetoothReadExact(uint32_t generation, uint8_t *output, size_t count,
                        uint32_t started, uint32_t timeout, String &detail) {
  size_t offset = 0;
  while (offset < count) {
    if (cancelWorker.load() || millis() - started >= timeout) {
      detail = cancelWorker.load() ? "Cancelled" : "Bluetooth frame timed out";
      bluetooth.disconnect(generation); return false;
    }
    const int received = bluetooth.read(generation, output + offset, min(size_t(512), count - offset));
    if (received < 0) { detail = "Bluetooth disconnected. Reconnect in the app."; return false; }
    if (!received) vTaskDelay(pdMS_TO_TICKS(5));
    else offset += size_t(received);
  }
  return true;
}
bool bluetoothReadHeader(uint32_t generation, JsonDocument &doc, uint32_t started, uint32_t timeout, String &detail) {
  helpermicbt::HeaderAccumulator header;
  uint8_t chunk[128];
  while (!header.ready() && !header.failed()) {
    const size_t count = min(header.wanted(), sizeof(chunk));
    if (!bluetoothReadExact(generation, chunk, count, started, timeout, detail)) return false;
    if (header.consume(chunk, count) != count) { detail = "Invalid Bluetooth header boundary"; break; }
  }
  if (!header.ready() || !helpermicbt::validHeaderText(header.data(), header.length()) ||
      deserializeJson(doc, header.data(), header.length()) || !doc.is<JsonObject>()) {
    detail = "Invalid Bluetooth frame header"; bluetooth.disconnect(generation); return false;
  }
  return true;
}
bool bluetoothJsonString(JsonVariantConst value, const char *expected) {
  if (!value.is<const char *>()) return false;
  const JsonString text = value.as<JsonString>();
  const size_t size = strlen(expected);
  return text.size() == size && memcmp(text.c_str(), expected, size) == 0;
}
bool bluetoothWriteHeader(uint32_t generation, const JsonDocument &doc,
                          uint32_t started, uint32_t timeout, String &detail) {
  String header;
  const size_t expected = measureJson(doc);
  if (doc.overflowed() || expected == 0 || expected > helpermicbt::HeaderMax ||
      serializeJson(doc, header) != expected || header.length() != expected) {
    detail = "Bluetooth header allocation failed"; bluetooth.disconnect(generation); return false;
  }
  uint8_t prefix[4];
  if (!helpermicbt::encodeHeaderLength(uint32_t(expected), prefix) ||
      !bluetooth.write(generation, prefix, sizeof(prefix), started, timeout, &cancelWorker) ||
      !bluetooth.write(generation, reinterpret_cast<const uint8_t *>(header.c_str()), header.length(), started, timeout, &cancelWorker)) {
    detail = cancelWorker.load() ? "Cancelled" : "Bluetooth send failed. Reconnect in the app.";
    bluetooth.disconnect(generation); return false;
  }
  return true;
}
bool bluetoothHexId(const String &id) {
  if (id.length() != 32) return false;
  for (size_t i = 0; i < id.length(); ++i)
    if (!((id[i] >= '0' && id[i] <= '9') || (id[i] >= 'a' && id[i] <= 'f'))) return false;
  return true;
}
bool bluetoothRoute(const String &path, const char *method, const String &contentType, size_t count) {
  if (!strcmp(method, "GET") && count == 0 && contentType.isEmpty())
    return path == "/v1/health" || path == "/v1/inbox" || path == "/v1/notes" || path == "/v1/chats" ||
        (path.startsWith("/v1/notes/") && bluetoothHexId(path.substring(10))) ||
        (path.startsWith("/v1/jobs/") && bluetoothHexId(path.substring(9)));
  if (strcmp(method, "POST")) return false;
  if (path == "/v1/jobs") return contentType == "audio/wav" && count >= 44 && count <= helpermicbt::RequestBodyMax;
  if(path=="/v1/live/start")return count==0&&contentType.isEmpty();
  if(path.startsWith("/v1/live/")&&path.length()>42&&bluetoothHexId(path.substring(9,41))&&path[41]=='/'){
    String action=path.substring(42);
    if(action=="cancel")return count==0&&contentType.isEmpty();
    const bool chunk=action.startsWith("chunk/"),finish=action.startsWith("finish/");
    if(!chunk&&!finish)return false;
    String n=action.substring(chunk?6:7);
    if(!n.length()||n.length()>6)return false;
    for(size_t i=0;i<n.length();++i)if(n[i]<'0'||n[i]>'9')return false;
    return chunk?contentType=="audio/pcm"&&count>=2&&count<=8192&&count%2==0:count==0&&contentType.isEmpty();
  }
  if (count != 0 || !contentType.isEmpty()) return false;
  if (path == "/v1/chats/new" || path == "/v1/chats/resume" || path == "/v1/chats/quick") return true;
  if (path.startsWith("/v1/chats/") && path.endsWith("/select") &&
      path.length() == 49 && bluetoothHexId(path.substring(10,42))) return true;
  return path.startsWith("/v1/inbox/") && path.endsWith("/ack") &&
      path.length() == 46 && bluetoothHexId(path.substring(10, 42));
}
bool bluetoothHandshake(uint32_t generation, const String &savedToken, String &detail);
bool requestBluetooth(const String &path, const char *method, const String &contentType,
                      uint8_t *data, size_t count, String &response, String &detail, int &status) {
  auto connection = bluetooth.snapshot();
  // An accepted recording may be polling while the phone reconnects. Let its
  // existing worker authenticate that fresh stream; never replay the WAV POST.
  if (connection.connected && !connection.authenticated) {
    if (!bluetoothHandshake(connection.generation, phoneToken, detail)) return false;
    connection = bluetooth.snapshot();
  }
  const uint32_t generation = connection.generation;
  if (!connection.authenticated || !bluetoothRoute(path, method, contentType, count)) {
    detail = "Bluetooth link unavailable or invalid request. Connect in the app."; return false;
  }
  const uint32_t id = bluetooth.beginRequest(generation);
  if (!id) { detail = "Bluetooth session must reconnect"; bluetooth.disconnect(generation); return false; }
  const uint32_t started = millis();
  const uint32_t timeout = path.startsWith("/v1/live/") ? 5000 : 90000;
  JsonDocument header;
  header["v"] = 1; header["type"] = "request"; header["id"] = id;
  header["method"] = method; header["path"] = path; header["content_type"] = contentType; header["length"] = count;
  if (!bluetoothWriteHeader(generation, header, started, timeout, detail) ||
      (count && !bluetooth.write(generation, data, count, started, timeout, &cancelWorker))) {
    if (detail.isEmpty()) detail = "Bluetooth upload failed. Check phone history before recording again.";
    bluetooth.disconnect(generation); return false;
  }
  header.clear();
  if (!bluetoothReadHeader(generation, header, started, timeout, detail)) { bluetooth.disconnect(generation); return false; }
  if (!header["v"].is<uint32_t>() || !header["id"].is<uint32_t>() || !header["length"].is<uint32_t>() ||
      !header["status"].is<uint32_t>() || !bluetoothJsonString(header["type"], "response") ||
      !bluetoothJsonString(header["content_type"], "application/json") ||
      !helpermicbt::validResponse(header["v"].as<uint32_t>(), header["id"].as<uint32_t>(), header["length"].as<uint32_t>(),
          header["status"].as<uint32_t>(), id, "application/json")) {
    detail = "Invalid Bluetooth response or request ID"; bluetooth.disconnect(generation); return false;
  }
  const size_t length = header["length"].as<uint32_t>();
  status = header["status"].as<int>(); response = "";
  if (length && !response.reserve(length)) { detail = "Response memory unavailable"; bluetooth.disconnect(generation); return false; }
  uint8_t chunk[512];
  for (size_t offset = 0; offset < length;) {
    const size_t take = min(sizeof(chunk), length - offset);
    if (!bluetoothReadExact(generation, chunk, take, started, timeout, detail) ||
        !response.concat(reinterpret_cast<const char *>(chunk), unsigned(take))) {
      if (detail.isEmpty()) detail = "Response memory unavailable";
      bluetooth.disconnect(generation); return false;
    }
    offset += take;
  }
  JsonDocument body;
  if (length && (!helpermicbt::validJsonObjectText(response.c_str(), response.length(), helpermicbt::ResponseBodyMax) || deserializeJson(body, response))) {
    detail = "Invalid Bluetooth response JSON"; bluetooth.disconnect(generation); return false;
  }
  if (!bluetooth.finishResponse(generation, id)) {
    detail = "Bluetooth session changed during response"; bluetooth.disconnect(generation); return false;
  }
  if (status < 200 || status >= 300) {
    if (body["error"].is<const char *>()) detail = body["error"].as<String>();
    if (detail.isEmpty()) detail = "Check recognition/API settings in the phone app.";
    detail = "Phone " + String(status) + "\n" + detail;
    return false;
  }
  return true;
}

bool bluetoothHandshake(uint32_t generation, const String &savedToken, String &detail) {
  const auto connection = bluetooth.snapshot();
  if (!connection.connected || connection.generation != generation) { detail = "Phone disconnected"; return false; }
  const uint32_t started = connection.connectedAt;
  constexpr uint32_t timeout = 25000;
  JsonDocument header;
  if (!bluetoothReadHeader(generation, header, started, timeout, detail) ||
      !header["v"].is<uint32_t>() || !header["id"].is<uint32_t>() || !header["length"].is<uint32_t>() ||
      !bluetoothJsonString(header["type"], "hello") || !header["token"].is<const char *>() ||
      !helpermicbt::validHello(header["v"].as<uint32_t>(), header["id"].as<uint32_t>(), header["length"].as<uint32_t>(),
          header["token"].as<JsonString>().c_str(), header["token"].as<JsonString>().size())) {
    bluetooth.disconnect(generation); if (detail.isEmpty()) detail = "Invalid Bluetooth handshake"; return false;
  }
  const String supplied = header["token"].as<String>();
  const auto current = bluetooth.snapshot();
  const bool physicalSetup = current.connected && current.generation == generation && current.pairing;
  const auto decision = helpermicbt::tokenDecision(savedToken.c_str(), savedToken.length(), supplied.c_str(), supplied.length(), physicalSetup);
  bool accepted = decision != helpermicbt::TokenDecision::Reject;
  if (!accepted) detail = "Hold B for Bluetooth setup";
  if (accepted && physicalSetup) {
    // Preferences and shared config Strings are main-task-owned. Request the
    // atomic NVS update and wait within this connection's handshake deadline.
    xSemaphoreTake(workerMutex, portMAX_DELAY);
    worker.identifier = supplied; worker.saveBluetooth = true;
    worker.saveComplete = false; worker.saveSuccess = false;
    xSemaphoreGive(workerMutex);
    bool complete = false;
    while (millis() - started < timeout && !cancelWorker.load()) {
      const auto live = bluetooth.snapshot();
      if (!live.connected || live.generation != generation) break;
      xSemaphoreTake(workerMutex, portMAX_DELAY);
      complete = worker.saveComplete;
      if (complete) accepted = worker.saveSuccess;
      xSemaphoreGive(workerMutex);
      if (complete) break;
      vTaskDelay(pdMS_TO_TICKS(5));
    }
    if (!complete) { bluetooth.disconnect(generation); detail = "Bluetooth setup interrupted"; return false; }
    if (!accepted) detail = "Could not save pairing. Hold B and retry.";
  }
  header.clear();
  header["v"] = 1; header["type"] = "hello_ack"; header["id"] = 0; header["length"] = 0; header["ok"] = accepted;
  if (accepted) {
    header["device"] = "HelperMic"; header["version"] = VERSION; header["device_id"] = bluetoothAddress;
  } else header["error"] = detail;
  if (!bluetoothWriteHeader(generation, header, started, timeout, detail) || !accepted || !bluetooth.authorize(generation)) {
    bluetooth.disconnect(generation);
    if (detail.isEmpty()) detail = "Bluetooth handshake failed"; return false;
  }
  return true;
}

bool validJobId(const String &id) {
  if (id.isEmpty() || id.length() > 80) return false;
  for (size_t i = 0; i < id.length(); ++i) {
    const char c = id[i];
    if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_')) return false;
  }
  return true;
}
void publishPreview(const String& value) {
  xSemaphoreTake(workerMutex,portMAX_DELAY);worker.preview=value;xSemaphoreGive(workerMutex);
}
void pollPhoneJob(const String& id) {
  String response,detail;int status=0;JsonDocument doc;
  const String route = "/v1/jobs/" + id;
  const uint32_t started = millis(); int consecutiveErrors = 0;
  while (millis() - started < 300000 && !cancelWorker.load()) {
    vTaskDelay(pdMS_TO_TICKS(250)); response = ""; detail = ""; status = 0;
    if (!requestBluetooth(route, "GET", "", nullptr, 0, response, detail, status)) {
      if (cancelWorker.load()) break;
      // An accepted job survives a Bluetooth reconnect. Never replay the WAV.
      if (!phoneLinkReady()) { setStage(JobStage::Connecting); continue; }
      if ((status > 0 && status < 500) || ++consecutiveErrors >= 5) { finishWorker(false, "PHONE ERROR", detail); return; }
      continue;
    }
    consecutiveErrors = 0; doc.clear();
    if (deserializeJson(doc, response)) { finishWorker(false, "PHONE ERROR", "Invalid job result JSON"); return; }
    const String state = doc["status"] | "";
    if (state == "done") {
      String text = doc["answer"] | "";
      const bool answer = text.length() > 0;
      if (!answer) text = doc["transcript"] | "";
      text.trim();
      if (text.isEmpty()) finishWorker(false, "NO SPEECH", "No speech detected. Speak closer to the microphone.");
      else finishWorker(true, answer ? "AI ANSWER" : "TRANSCRIPT", text);
      return;
    }
    if (state == "error") {
      const String why = doc["error"] | "Phone processing failed";
      finishWorker(false, "PHONE ERROR", why); return;
    }
    if (state == "queued") setStage(JobStage::Queued);
    else if (state == "transcribing") setStage(JobStage::Transcribing);
    else if (state == "thinking") { setStage(JobStage::Thinking); publishPreview(String(doc["answer"] | "")); }
    else { finishWorker(false, "PHONE ERROR", "Unknown job state. Update both app and firmware."); return; }
  }
  finishWorker(false, cancelWorker.load() ? "CANCELLED" : "TIMEOUT", cancelWorker.load() ? "Cancelled on stick. Check history in the app." : "Phone processing exceeded 5 minutes. Check the app.");
}
void performPhoneRecording() {
  setStage(JobStage::Uploading);
  String response, detail; int status = 0;
  uint8_t *body = storage + HEADROOM - 44; wav(body, used * 2);
  // The POST is deliberately never retried automatically: it could create a
  // duplicate paid AI request if the original response was lost.
  if (!requestBluetooth("/v1/jobs", "POST", "audio/wav", body, used * 2 + 44, response, detail, status)) {
    finishWorker(false, "PHONE ERROR", detail); return;
  }
  JsonDocument doc;
  if (status != 202 || deserializeJson(doc, response)) { finishWorker(false, "PHONE ERROR", "Invalid job acknowledgement"); return; }
  const String id = doc["id"] | "";
  if (!validJobId(id)) { finishWorker(false, "PHONE ERROR", "Invalid job ID"); return; }
  pollPhoneJob(id);
}
void performLiveRecording() {
  String response,detail,id;int status=0;JsonDocument doc;
  bool streaming=requestBluetooth("/v1/live/start","POST","",nullptr,0,response,detail,status)
    && status==201&&!deserializeJson(doc,response);
  if(streaming){id=String(doc["id"]|"");streaming=bluetoothHexId(id);}
  size_t sent=0;
  while(!liveEnded.load(std::memory_order_acquire)&&!cancelWorker.load()) {
    const size_t available=captureCompleted.load(std::memory_order_acquire)*2;
    if(streaming&&available>=sent+8192){
      response="";detail="";status=0;doc.clear();
      streaming=requestBluetooth("/v1/live/"+id+"/chunk/"+String(sent),"POST","audio/pcm",
        reinterpret_cast<uint8_t*>(audio)+sent,8192,response,detail,status)
        && !deserializeJson(doc,response) && doc["received"].as<size_t>()==sent+8192;
      if(streaming){sent+=8192;publishPreview(String(doc["partial"]|""));}
    } else vTaskDelay(pdMS_TO_TICKS(15));
  }
  if(cancelWorker.load()||liveAborted.load()){
    if(id.length()&&phoneLinkReady())requestBluetooth("/v1/live/"+id+"/cancel","POST","",nullptr,0,response,detail,status);
    finishWorker(false,"RECORDING ERROR","Recording stopped or too short.");return;
  }
  const size_t total=liveFinalSamples.load(std::memory_order_acquire)*2;
  setStage(JobStage::Uploading);
  while(streaming&&sent<total&&!cancelWorker.load()){
    const size_t count=std::min(size_t(8192),total-sent);
    response="";detail="";status=0;doc.clear();
    streaming=requestBluetooth("/v1/live/"+id+"/chunk/"+String(sent),"POST","audio/pcm",
        reinterpret_cast<uint8_t*>(audio)+sent,count,response,detail,status)
        &&!deserializeJson(doc,response)&&doc["received"].as<size_t>()==sent+count;
    if(streaming)sent+=count;
  }
  if(cancelWorker.load()){finishWorker(false,"CANCELLED","Cancelled.");return;}
  if(!streaming){
    publishPreview("");
    // No FINISH was sent, so a full WAV cannot duplicate an AI job.
    const uint32_t start=millis();
    while(!bluetooth.snapshot().connected&&millis()-start<20000&&!cancelWorker.load())vTaskDelay(pdMS_TO_TICKS(100));
    if(cancelWorker.load()){finishWorker(false,"CANCELLED","Cancelled.");return;}
    performPhoneRecording();return;
  }
  publishPreview("");setStage(JobStage::Transcribing);
  const String route="/v1/live/"+id+"/finish/"+String(total);
  const uint32_t start=millis();
  // FINISH is idempotent by session ID. Never fall back to a second WAV after it.
  while(millis()-start<25000&&!cancelWorker.load()){
    response="";detail="";status=0;doc.clear();
    if(requestBluetooth(route,"POST","",nullptr,0,response,detail,status)
       &&status==202&&!deserializeJson(doc,response)&&String(doc["id"]|"")==id){
      pollPhoneJob(id);return;
    }
    if(status>=400&&status<500){finishWorker(false,"PHONE ERROR",detail);return;}
    vTaskDelay(pdMS_TO_TICKS(300));
  }
  finishWorker(false,"PHONE ERROR","Live finish unconfirmed. Check phone history.");
}
void performChatsList() {
  String response, detail; int status = 0;
  if (!requestBluetooth("/v1/chats", "GET", "", nullptr, 0, response, detail, status)) {
    finishWorker(false, "CHATS", detail); return;
  }
  JsonDocument doc;
  if (deserializeJson(doc, response) || !doc["chats"].is<JsonArray>() || doc["chats"].as<JsonArray>().size() > 50) {
    finishWorker(false, "CHATS", "Invalid chats list. Update Android to 0.6.0."); return;
  }
  for (JsonObjectConst item : doc["chats"].as<JsonArrayConst>()) {
    const String id = item["id"] | "", name = item["title"] | "";
    if (!bluetoothHexId(id) || name.isEmpty() || name.length() > 96 || !item["count"].is<unsigned>() || item["count"].as<unsigned>() > 200) {
      finishWorker(false, "CHATS", "Malformed chat entry"); return;
    }
  }
  finishWorker(true, "CHATS", response);
}
void performChatAction(const String &action) {
  String path = "/v1/chats/";
  if (action == "new" || action == "resume" || action == "quick") path += action;
  else if (bluetoothHexId(action)) path += action + "/select";
  else { finishWorker(false, "CHAT", "Invalid chat ID"); return; }
  String response, detail; int status = 0;
  // Never replay a mutating POST: a lost response may have created a chat.
  if (!requestBluetooth(path, "POST", "", nullptr, 0, response, detail, status)) {
    finishWorker(false, "CHAT", detail); return;
  }
  JsonDocument doc;
  if (deserializeJson(doc, response) ||
      (action == "quick" ? !(doc["quick"] | false) :
       (!bluetoothHexId(String(doc["id"] | "")) || !doc["title"].is<const char*>() ||
        !doc["question"].is<const char*>() || !doc["answer"].is<const char*>()))) {
    finishWorker(false, "CHAT", "Invalid phone response. Update both devices."); return;
  }
  finishWorker(true, "CHAT", response);
}
void performNotesList() {
  String response, detail; int status = 0;
  if (!requestBluetooth("/v1/notes", "GET", "",
                   nullptr, 0, response, detail, status)) {
    finishWorker(false, "NOTES", detail); return;
  }
  if (status != 200) { finishWorker(false, "NOTES", "Phone refused notes list (HTTP " + String(status) + ")"); return; }
  JsonDocument doc;
  if (deserializeJson(doc, response) || !doc["notes"].is<JsonArray>() ||
      doc["notes"].as<JsonArray>().size() > 80) {
    finishWorker(false, "NOTES", "Invalid notes list from phone"); return;
  }
  for (JsonObjectConst item : doc["notes"].as<JsonArrayConst>()) {
    const String id = item["id"] | "";
    const String title = item["title"] | "";
    if (!bluetoothHexId(id) || title.isEmpty() || title.length() > 100) {
      finishWorker(false, "NOTES", "Malformed note entry"); return;
    }
  }
  finishWorker(true, "NOTES", response);
}
void performNoteDetail(const String &id) {
  if (!bluetoothHexId(id)) { finishWorker(false, "NOTES", "Invalid note ID"); return; }
  String response, detail; int status = 0;
  if (!requestBluetooth("/v1/notes/" + id, "GET", "",
                   nullptr, 0, response, detail, status)) {
    finishWorker(false, "NOTES", detail); return;
  }
  if (status == 404) { finishWorker(false, "NOTES", "Note was deleted on phone. Open notes again."); return; }
  if (status != 200) { finishWorker(false, "NOTES", "Cannot read note (HTTP " + String(status) + ")"); return; }
  JsonDocument doc;
  if (deserializeJson(doc, response) || !doc["title"].is<const char *>() ||
      !doc["body"].is<const char *>() || !doc["id"].is<const char *>() ||
      String(doc["id"].as<const char *>()) != id) {
    finishWorker(false, "NOTES", "Invalid note text from phone"); return;
  }
  finishWorker(true, "NOTE", response);
}
void performInbox() {
  String response, detail; int status = 0;
  if (!requestBluetooth("/v1/inbox", "GET", "", nullptr, 0, response, detail, status)) {
    finishWorker(false, "", ""); return;
  }
  JsonDocument doc;
  if (deserializeJson(doc, response) || !doc.is<JsonObject>()) { finishWorker(false, "", ""); return; }
  if (doc["job"].isNull()) { finishWorker(true, "", ""); return; }
  const String id = doc["job"]["id"] | "";
  const String state = doc["job"]["status"] | "";
  if (!validJobId(id) || (state != "done" && state != "error")) { finishWorker(false, "", ""); return; }
  String text, heading;
  if (state == "error") { text = doc["job"]["error"] | "Phone processing failed"; heading = "PHONE ERROR"; }
  else {
    text = doc["job"]["answer"] | "";
    heading = text.length() ? "AI ANSWER" : "TRANSCRIPT";
    if (text.isEmpty()) text = doc["job"]["transcript"] | "";
    text.trim();
    if (text.isEmpty()) { text = "No speech detected. Check the phone app."; heading = "NO SPEECH"; }
  }
  finishWorker(true, heading, text, false, id);
}
void performAcknowledgement(const String &id) {
  String response, detail; int status = 0;
  const bool ok = validJobId(id) && requestBluetooth("/v1/inbox/" + id + "/ack", "POST", "", nullptr, 0, response, detail, status);
  finishWorker(ok, "", "", false, id);
}
void workerTask(void *) {
  // FreeRTOS task deletion does not unwind C++ locals. End their scope first.
  {
    xSemaphoreTake(workerMutex, portMAX_DELAY);
    const JobKind kind = worker.kind; const String id = worker.identifier; const uint32_t generation = worker.generation;
    xSemaphoreGive(workerMutex);
    if (kind == JobKind::BluetoothHello) {
      String detail;
      const bool ok = bluetoothHandshake(generation, id, detail);
      finishWorker(ok, "BLUETOOTH", detail);
    }
    else if (kind == JobKind::Health) {
      String response, detail; int status = 0;
      bool ok = requestBluetooth("/v1/health", "GET", "", nullptr, 0, response, detail, status);
      JsonDocument doc;
      if (ok) ok = !deserializeJson(doc, response) && doc["protocol"].as<int>() == 1;
      xSemaphoreTake(workerMutex,portMAX_DELAY);worker.liveCapable=ok&&(doc["liveSpeech"]|false);xSemaphoreGive(workerMutex);
      finishWorker(ok, "", ok ? String(doc["chatTitle"] | "") : String(""), ok && (doc["ready"] | false));
    } else if (kind == JobKind::NotesList) performNotesList();
    else if (kind == JobKind::NoteDetail) performNoteDetail(id);
    else if (kind == JobKind::ChatsList) performChatsList();
    else if (kind == JobKind::ChatAction) performChatAction(id);
    else if (kind == JobKind::Inbox) performInbox();
    else if (kind == JobKind::Acknowledge) performAcknowledgement(id);
    else if (kind == JobKind::Recording) performPhoneRecording();
    else if (kind == JobKind::LiveRecording) performLiveRecording();
  }
  vTaskDelete(nullptr);
}
bool workerActive() {
  xSemaphoreTake(workerMutex, portMAX_DELAY); const bool active = worker.active; xSemaphoreGive(workerMutex); return active;
}
void startWorker(JobKind kind, const String &id = "") {
  cancelWorker.store(false);
  xSemaphoreTake(workerMutex, portMAX_DELAY);
  worker.active = true; worker.finished = false; worker.success = false; worker.ready = false;
  worker.preview="";worker.liveCapable=false;
  worker.kind = kind; worker.stage = JobStage::Uploading; worker.result = ""; worker.heading = ""; worker.identifier = id;
  worker.generation = bluetooth.snapshot().generation;
  worker.saveBluetooth = worker.saveComplete = worker.saveSuccess = false;
  xSemaphoreGive(workerMutex);
  if (xTaskCreate(workerTask, "helpermic-net", 16384, nullptr, 1, nullptr) != pdPASS)
    finishWorker(false, "MEMORY ERROR", "Could not start network worker. Restart the stick.");
}
void openNotesMenu(bool refresh = true) {
  if (!phoneLinkReady()) {
    notesMenu = false; notesViewing = false;
    showResult("NOTES OFFLINE", "Enable the HelperMic Bluetooth link on your phone.");
    return;
  }
  notesMenu = true; mainMenu = chatsMenu = false; busy = false;
  lastShortM5 = 0;
  if (refresh) {
    selectedNote = 0; notesLoading = true; phoneNotes.clear();
    if (workerActive()) { pendingNotesMenu = true; draw(); return; }
    startWorker(JobKind::NotesList);
  }
  draw();
}
void openSelectedNote() {
  if (notesLoading || phoneNotes.empty() || workerActive() || selectedNote >= phoneNotes.size()) return;
  const String id = phoneNotes[selectedNote].id;
  notesMenu = false; notesViewing = false;
  working("OPENING NOTE", "Reading text from phone...");
  startWorker(JobKind::NoteDetail, id);
}

void openMainMenu() {
  if (recording || busy || configuring) return;
  mainMenu = true; chatsMenu = notesMenu = settingsMenu = false; chatsLoading = notesLoading = false;
  selectedMenu = 0; menuError = ""; lastShortM5 = 0; aHeld = bHeld = false;
  phoneChats.clear();
  draw();
}
void closeMainMenu() {
  mainMenu = chatsMenu = notesMenu = settingsMenu = false; chatsLoading = notesLoading = pendingNotesMenu = false;
  lastShortM5 = 0; aHeld = bHeld = false; menuError = ""; phoneChats.clear();
  draw();
}
bool canOpenPhoneMenu() {
  if (!phoneLinkReady()) {
    menuError = "Connect HelperMic phone"; draw(); return false;
  }
  if (workerActive()) { menuError = "Link busy - press M5 again"; draw(); return false; }
  return true;
}
void openChatsMenu() {
  if (!canOpenPhoneMenu()) return;
  mainMenu = false; chatsMenu = true; chatsLoading = true; menuError = "";
  selectedChat = 0; phoneChats.clear();
  startWorker(JobKind::ChatsList); draw();
}
void chooseChatAction(const String &action) {
  if (!canOpenPhoneMenu()) return;
  mainMenu = chatsMenu = notesMenu = notesViewing = false;
  chatsLoading = notesLoading = pendingNotesMenu = false; menuError = "";
  phoneChats.clear(); lastShortM5 = 0;
  working("PHONE CHAT", "Reading chat from phone...");
  startWorker(JobKind::ChatAction, action);
}
void chooseMainMenuItem() {
  menuError = "";
  switch (selectedMenu) {
    case 0: chooseChatAction("resume"); break;
    case 1: chooseChatAction("new"); break;
    case 2: openChatsMenu(); break;
    case 3: chooseChatAction("quick"); break;
    case 4: if (canOpenPhoneMenu()) openNotesMenu(true); break;
    case 5: if (workerActive()) { menuError = "Link busy - press M5 again"; draw(); }
            else {mainMenu=false;settingsMenu=true;selectedSetting=0;draw();} break;
    default: closeMainMenu(); break;
  }
}
void serviceWorker() {
  bool finished, success, ready; JobKind kind; JobStage stage; String result, heading, id;
  xSemaphoreTake(workerMutex, portMAX_DELAY);
  if (!worker.active) { xSemaphoreGive(workerMutex); return; }
  finished = worker.finished; kind = worker.kind; stage = worker.stage;
  success = worker.success; ready = worker.ready;
  const bool capable=worker.liveCapable;
  const String preview=worker.preview;
  const bool saveBluetooth = !finished && kind == JobKind::BluetoothHello && worker.saveBluetooth;
  const uint32_t generation = worker.generation;
  if (saveBluetooth) { id = worker.identifier; worker.saveBluetooth = false; }
  if (finished) { result = worker.result; heading = worker.heading; id = worker.identifier; worker.result = ""; worker.heading = ""; worker.identifier = ""; worker.active = false; }
  xSemaphoreGive(workerMutex);
  if (saveBluetooth) {
    const auto connection = bluetooth.snapshot();
    bool saved = !cancelWorker.load() && connection.connected && connection.generation == generation && connection.pairing && validToken(id);
    if (saved) {
      JsonDocument config;
      config["transport"] = "bluetooth"; config["token"] = id;
      String stored; serializeJson(config, stored);
      saved = !config.overflowed() && stored.length() && stored.length() <= MAX_SETUP_BODY && prefs.putString("phone_cfg", stored) == stored.length();
      if (saved) {
        prefs.remove("wifi_selected"); prefs.remove("local_token"); prefs.remove("paired_phone");
        phoneToken = id;
        bluetooth.setPairing(false); configuring = false;
      }
    }
    xSemaphoreTake(workerMutex, portMAX_DELAY);
    worker.saveSuccess = saved; worker.saveComplete = true;
    xSemaphoreGive(workerMutex);
  }
  if (!finished) {
    if ((kind==JobKind::Recording||kind==JobKind::LiveRecording)&&preview!=livePreview){livePreview=preview;liveText.update(stage==JobStage::Thinking?richmd::preview(preview.c_str()):std::string(preview.c_str()),millis());}
    if ((kind == JobKind::Recording||kind==JobKind::LiveRecording) && !recording && !pendingSetup) {
      switch (stage) {
        case JobStage::Connecting: title = "CONNECTING"; message = "Waiting for Bluetooth..."; break;
        case JobStage::Uploading: title = "SENDING VOICE"; message = "Sending to phone..."; break;
        case JobStage::Queued: title = "QUEUED"; message = "Waiting for phone..."; break;
        case JobStage::Transcribing: title = "TRANSCRIBING"; message = "Recognizing speech..."; break;
        case JobStage::Thinking: title = "THINKING"; message = "Waiting for AI..."; break;
      }
    }
    return;
  }
  if(pendingSetup) {
    pendingSetup=false;pendingRecording=false;busy=false;startBluetoothSetup();return;
  }
  if (kind == JobKind::BluetoothHello) {
    bluetoothError = success ? "" : result;
    if (success) {
      bluetooth.setPairing(false); configuring = false;
      lastHealth = millis() - HEALTH_INTERVAL_MS; lastInbox = millis() - INBOX_INTERVAL_MS;
    }
    if (pendingRecording) {
      pendingRecording = false;
      if (success) startWorker(JobKind::Recording);
      else showResult("BLUETOOTH", result);
      return;
    }
    if (!recording) draw();
    return;
  }
  if (kind == JobKind::Recording||kind==JobKind::LiveRecording) { liveRecording=false;livePreview="";liveText.reset(); showResult(heading, result); return; }
  if (kind == JobKind::ChatsList) {
    chatsLoading = false;
    if (!chatsMenu) return;
    if (!success) { menuError = "Cannot load. Hold B to retry"; draw(); return; }
    JsonDocument doc;
    if (deserializeJson(doc, result) || !doc["chats"].is<JsonArray>()) {
      menuError = "Invalid chat list"; draw(); return;
    }
    phoneChats.clear();
    for (JsonObjectConst item : doc["chats"].as<JsonArrayConst>()) {
      phoneChats.push_back({String(item["id"] | ""), String(item["title"] | ""), item["count"] | 0u});
    }
    selectedChat = 0;
    const String active = doc["active"] | "";
    for (size_t i = 0; i < phoneChats.size(); ++i)
      if (phoneChats[i].id == active) { selectedChat = i; break; }
    menuError = ""; draw(); return;
  }
  if (kind == JobKind::ChatAction) {
    busy = false;
    if (!success) { showResult("CHAT ERROR", result); return; }
    JsonDocument doc;
    if (deserializeJson(doc, result)) { showResult("CHAT ERROR", "Invalid phone response"); return; }
    if (doc["quick"] | false) {
      activeChatTitle = ""; showResult("QUICK REQUEST", "No context. Hold M5 to record.");
      return;
    }
    activeChatTitle = String(doc["title"] | "Chat");
    String q = doc["question"] | "", a = doc["answer"] | "";
    String body = "# " + activeChatTitle;
    if (q.length()) body += "\n\n" + q;
    if (a.length()) body += "\n\n" + a;
    else body += "\n\nHold M5 to record a message.";
    if (doc["truncated"] | false) body += "\n\n[Full answer on phone]";
    showResult("CHAT", body);
    return;
  }
  if (kind == JobKind::NotesList) {
    if (!notesMenu) { notesLoading = false; return; }
    notesLoading = false;
    if (!success) {
      notesMenu = false;
      showResult("NOTES ERROR", result); return;
    }
    JsonDocument doc;
    if (deserializeJson(doc, result) || !doc["notes"].is<JsonArray>()) {
      notesMenu = false; showResult("NOTES ERROR", "Invalid phone response"); return;
    }
    phoneNotes.clear();
    for (JsonObjectConst item : doc["notes"].as<JsonArrayConst>()) {
      phoneNotes.push_back({String(item["id"] | ""), String(item["title"] | "")});
    }
    if (!phoneNotes.empty() && selectedNote >= phoneNotes.size()) selectedNote = 0;
    notesMenu = true; busy = false; draw(); return;
  }
  if (kind == JobKind::NoteDetail) {
    busy = false;
    if (!success) { notesViewing = false; notesMenu = false; showResult("NOTES ERROR", result); return; }
    JsonDocument doc;
    if (deserializeJson(doc, result) || !doc["title"].is<const char *>() || !doc["body"].is<const char *>()) {
      notesMenu = false; notesViewing = false; showResult("NOTES ERROR", "Invalid phone response"); return;
    }
    notesViewing = true; notesMenu = false;
    showResult(String(doc["title"] | "NOTE"), String(doc["body"] | ""));
    return;
  }
  const bool healthChanged=kind==JobKind::Health&&(phoneOnline!=success||phoneReady!=ready||(success&&activeChatTitle!=result));
  if (kind == JobKind::Health) { phoneOnline = success; phoneReady = ready; phoneLiveSpeech=capable; if (success) activeChatTitle = result; }
  if (pendingNotesMenu && !pendingSetup && !recording) {
    pendingNotesMenu = false;
    openNotesMenu(true);
    return;
  }
  if (kind == JobKind::Inbox && success && id.length()) {
    if (id == lastInboxId) pendingAck = id;
    else { pendingInboxId = id; pendingInboxTitle = heading; pendingInboxText = result; }
  }
  if (kind == JobKind::Acknowledge && success && pendingAck == id) pendingAck = "";
  if (pendingRecording) { pendingRecording = false; startWorker(JobKind::Recording); }
  else if (healthChanged && !recording && !resultPage) draw();
}
void serviceInboxDisplay() {
  if (pendingInboxId.isEmpty() || recording || busy || pendingSetup || configuring || mainMenu || chatsMenu || notesMenu || notesViewing || settingsMenu) return;
  lastInboxId = pendingInboxId; pendingAck = pendingInboxId; pendingInboxId = "";
  showResult(pendingInboxTitle, pendingInboxText);
  pendingInboxTitle = ""; pendingInboxText = "";
}
void sendRecording() {
  recording = false;
  captureEnabled.store(false, std::memory_order_release);
  // This waits for the capture task to finish; no released buffers are in use
  // by the main task until end() has returned.
  M5.Mic.end();
  M5.Mic.setBufferReleaseCallback(nullptr, nullptr);
  used = captureCompleted.load(std::memory_order_acquire);
  level = 0;
  if(liveRecording){
    liveFinalSamples.store(used,std::memory_order_release);
    liveAborted.store(used<RATE/4||captureFailed.load(),std::memory_order_release);
    livePreview="";liveText.reset();working("TRANSCRIBING","Finishing live speech...");
    liveEnded.store(true,std::memory_order_release);return;
  }
  if (captureFailed.load(std::memory_order_acquire)) {
    error("Microphone buffer queue failed. Try recording again."); return;
  }
  // Suppress start-of-recording mic/DC transient and release-button pop without
  // cropping consonants or changing the normal recording gain.
  const size_t fadeIn = std::min(used, size_t(RATE * 12 / 100));
  for (size_t i = 0; i < fadeIn; ++i) audio[i] = int16_t(int32_t(audio[i]) * int32_t(i) / int32_t(fadeIn));
  const size_t fadeOut = std::min(used / 2, size_t(RATE * 3 / 100));
  for (size_t i = 0; i < fadeOut; ++i) {
    const size_t index = used - fadeOut + i;
    audio[index] = int16_t(int32_t(audio[index]) * int32_t(fadeOut - i - 1) / int32_t(fadeOut));
  }
  if (used < RATE / 4) { error("Recording too short. Hold M5 while speaking."); return; }
  if(!phoneLinkReady()) {
    error("Connect the stick in HelperMic over Bluetooth. Hold B for setup.");return;
  }
  working("SENDING VOICE","Sending to phone...");
  if (workerActive()) pendingRecording = true;
  else startWorker(JobKind::Recording);
}
void beginRecording() {
  mainMenu = chatsMenu = chatsLoading = settingsMenu = false; phoneChats.clear(); menuError = "";
  notesMenu = false; notesViewing = false; notesLoading = false; pendingNotesMenu = false;
  lastShortM5 = 0;
  if (busy || pendingSetup) return;
  touchUi();revealAnswer=false;
  if (!storage) { error("PSRAM unavailable"); return; }
  if (!M5.Mic.begin()) { error("Microphone failed"); return; }
  used = 0; level = 0;
  captureCompleted.store(0, std::memory_order_relaxed);
  captureReserved.store(CHUNK * 2, std::memory_order_relaxed);
  captureFailed.store(false, std::memory_order_relaxed);
  captureEnabled.store(true, std::memory_order_release);
  M5.Mic.setBufferReleaseCallback(nullptr, onMicrophoneBlock);
  // Prequeue BOTH buffers. The capture task can refill a released slot itself
  // while another request is already in flight; no 20-ms restart gaps.
  if (!M5.Mic.record(audio, CHUNK, RATE) ||
      !M5.Mic.record(audio + CHUNK, CHUNK, RATE)) {
    captureEnabled.store(false, std::memory_order_release);
    M5.Mic.end();
    M5.Mic.setBufferReleaseCallback(nullptr, nullptr);
    error("Microphone could not start continuous recording."); return;
  }
  livePreview="";liveText.reset();liveRecording=phoneLiveSpeech&&phoneLinkReady()&&!workerActive();
  liveEnded.store(false);liveAborted.store(false);liveFinalSamples.store(0);
  recording = true; resultPage = false; title = "RECORDING";
  if(liveRecording)startWorker(JobKind::LiveRecording);
  draw();
}
void setup() {
  auto cfg = M5.config(); cfg.internal_imu=false; M5.begin(cfg); M5.Display.setRotation(1);
  ui.setColorDepth(16); uiReady = ui.createSprite(240, 135) != nullptr;
  M5.Speaker.end(); M5.Mic.end();
  if (!uiReady) { M5.Display.fillScreen(TFT_BLACK); M5.Display.setTextColor(TFT_WHITE); M5.Display.print("UI memory error. Restart."); return; }
  workerMutex = xSemaphoreCreateMutex();
  if (!workerMutex) { uiReady = false; M5.Display.print("Mutex memory error. Restart."); return; }
  storage = reinterpret_cast<uint8_t *>(heap_caps_malloc(HEADROOM + LIMIT * 2 + 64, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  if (storage) audio = reinterpret_cast<int16_t *>(storage + HEADROOM);
  previousFrame=static_cast<uint16_t*>(heap_caps_malloc(FramePixels*2,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
  ui.fillSprite(TFT_RED);const uint16_t marker=*static_cast<uint16_t*>(ui.getBuffer());
  swappedPixels=marker==0x00F8;pixelFormatOK=swappedPixels||marker==0xF800;
  ui.fillSprite(BG);batteryLevel=M5.Power.getBatteryLevel();batteryAt=millis();
  if (!prefs.begin("helpermic", false)) { error("Settings memory unavailable. Restart the stick."); uiReady = false; return; }
  uint8_t address[6]{};
  if (esp_read_mac(address, ESP_MAC_BT) != ESP_OK) { error("Bluetooth address unavailable. Restart the stick."); uiReady = false; return; }
  snprintf(bluetoothAddress, sizeof(bluetoothAddress), "%02X:%02X:%02X:%02X:%02X:%02X",
      address[0], address[1], address[2], address[3], address[4], address[5]);
  snprintf(bluetoothName, sizeof(bluetoothName), "HelperMic-%02X%02X%02X", address[3], address[4], address[5]);
  loadConfig();touchUi();M5.update();
  bootStarted=millis();bootActive=true;
  startBluetooth(M5.BtnB.isPressed()||!validToken(phoneToken));
}
void chooseSettings() {
  if(selectedSetting==0) {
    if(workerActive()){menuError="Link busy - press M5 again";draw();return;}
    startBluetoothSetup();return;
  }
  if(selectedSetting==1) {
    brightnessIndex=(brightnessIndex+1)%3;brightness=BrightnessValues[brightnessIndex];
    prefs.putUChar("bright_idx",uint8_t(brightnessIndex));touchUi();
  } else if(selectedSetting==2) { autoBlank=!autoBlank;prefs.putBool("auto_blank",autoBlank); }
  else {openMainMenu();return;}
  draw();
}
void requestPairing() {
  if(workerActive()) {
    pendingSetup=true;pendingRecording=false;cancelWorker.store(true);
    bluetooth.disconnect(bluetooth.snapshot().generation);
    working("CANCELLING","Opening Bluetooth setup...");
  } else startBluetoothSetup();
}
// Maintain the authenticated stream even in menus. Keepalive never interrupts
// recording or an active request; do not fetch inbox entries while browsing.
void serviceBackgroundLink(bool menu) {
  if(busy||recording||configuring||pendingSetup||pendingRecording||aHeld||bHeld||workerActive()||!phoneLinkReady())return;
  const uint32_t now=millis(),idle=now-lastActivity;
  const auto task=hm::backgroundPoll(now-lastHealth,now-lastInbox,idle,appliedBrightness==0,menu,pendingAck.length()!=0,!pendingInboxId.isEmpty());
  if(task==hm::Poll::Health){lastHealth=now;startWorker(JobKind::Health);}
  else if(task==hm::Poll::Ack){lastInbox=now;startWorker(JobKind::Acknowledge,pendingAck);}
  else if(task==hm::Poll::Inbox){lastInbox=now;startWorker(JobKind::Inbox);}
}
void loop() {
  M5.update();
  if(!uiReady){delay(100);return;}
  const bool pressed=M5.BtnA.wasPressed()||M5.BtnB.wasPressed();
  if(pressed){touchUi();if(bootActive)bootActive=false;draw();}
  bluetooth.service();
  const auto confirmation=bluetooth.snapshot();
  if(confirmation.confirmation) {
    touchUi();bootActive=false;aHeld=bHeld=false;
    if(M5.BtnA.wasPressed())bluetooth.confirm(true);
    else if(M5.BtnB.wasPressed())bluetooth.confirm(false);
    if(millis()-lastDraw>=150)draw();
    delay(5);return;
  }
  serviceWorker();
  const bool changedPower=powerTick();
  if(changedPower&&appliedBrightness)draw();
  auto connection=bluetooth.snapshot();
  if(connection.connected&&!connection.authenticated&&millis()-connection.connectedAt>=25000) {
    bluetooth.disconnect(connection.generation);connection=bluetooth.snapshot();
  }
  if(connection.authenticated!=wasConnected) {
    activeChatTitle="";wasConnected=connection.authenticated;phoneOnline=phoneReady=false;
    lastHealth=millis()-HEALTH_INTERVAL_MS;lastInbox=millis()-INBOX_INTERVAL_MS;
    if(!recording&&!busy)draw();
  }
  if(connection.connected&&!connection.authenticated&&!workerActive()&&!pendingSetup)
    startWorker(JobKind::BluetoothHello,phoneToken);
  if(bootActive) {
    redrawIfDue();delay(5);return;
  }
  if(configuring) {
    if(M5.BtnB.wasPressed())bHeld=true;
    if(M5.BtnB.wasReleased()&&bHeld&&!pendingSetup) {
      bHeld=false;
      if(validToken(phoneToken)&&!workerActive()){startBluetooth(false);return;}
      if(!connection.enabled&&!workerActive()){startBluetoothSetup();return;}
      touchUi();
    }
    redrawIfDue();delay(appliedBrightness?10:25);return;
  }
  serviceInboxDisplay();
  if(configuring)return;
  if(mainMenu||chatsMenu||settingsMenu) {
    if(M5.BtnB.wasPressed()){bStart=millis();bHeld=true;}
    if(bHeld&&M5.BtnB.isPressed()&&millis()-bStart>=950) {
      bHeld=false;if(chatsMenu||settingsMenu)openMainMenu();else closeMainMenu();return;
    }
    if(M5.BtnB.wasReleased()&&bHeld) {
      bHeld=false;menuError="";
      if(mainMenu)selectedMenu=(selectedMenu+1)%MENU_COUNT;
      else if(settingsMenu)selectedSetting=(selectedSetting+1)%4;
      else if(!chatsLoading&&!phoneChats.empty())selectedChat=(selectedChat+1)%phoneChats.size();
      draw();
    }
    if(M5.BtnA.wasReleased()) {
      if(mainMenu)chooseMainMenuItem();
      else if(settingsMenu)chooseSettings();
      else if(!chatsLoading&&selectedChat<phoneChats.size()) {
        String id=phoneChats[selectedChat].id;chooseChatAction(id);
      }
      return;
    }
    serviceBackgroundLink(true);
    redrawIfDue();delay(appliedBrightness?5:25);return;
  }
  if(notesMenu) {
    if(M5.BtnB.wasPressed()){bStart=millis();bHeld=true;}
    if(bHeld&&M5.BtnB.isPressed()&&millis()-bStart>=950) {
      bHeld=false;notesMenu=false;notesLoading=false;pendingNotesMenu=false;openMainMenu();return;
    }
    if(M5.BtnB.wasReleased()&&bHeld) {
      bHeld=false;if(!notesLoading&&!phoneNotes.empty())selectedNote=(selectedNote+1)%phoneNotes.size();draw();
    }
    if(M5.BtnA.wasReleased()&&!notesLoading){openSelectedNote();return;}
    serviceBackgroundLink(true);
    redrawIfDue();delay(appliedBrightness?5:25);return;
  }
  if(M5.BtnA.wasPressed()){aStart=millis();aHeld=!busy;}
  if(M5.BtnB.wasPressed()){bStart=millis();bHeld=true;}
  if(recording) {
    const size_t ready=captureCompleted.load(std::memory_order_acquire);
    if(captureFailed.load(std::memory_order_acquire)){sendRecording();return;}
    if(!M5.BtnA.isPressed()||ready>=LIMIT){aHeld=false;sendRecording();return;}
    if(ready>used) {
      int peak=0;for(size_t i=used;i<ready;++i){const int v=abs(int(audio[i]));if(v>peak)peak=v;}
      used=ready;level=.65f*level+.35f*fminf(30.f,peak/350.f);
    }
    if(millis()-lastDraw>=(liveRecording?33:60))draw();delay(1);return;
  }
  if(!busy&&aHeld&&M5.BtnA.isPressed()&&millis()-aStart>=350){aHeld=false;beginRecording();return;}
  if(notesViewing&&bHeld&&M5.BtnB.isPressed()&&millis()-bStart>=950) {
    bHeld=aHeld=false;notesViewing=resultPage=false;notesMenu=true;notesLoading=false;draw();return;
  }
  if(bHeld&&M5.BtnB.isPressed()&&millis()-bStart>=2500) {
    bHeld=aHeld=false;requestPairing();return;
  }
  if(M5.BtnA.wasReleased()&&aHeld) {
    aHeld=false;const uint32_t now=millis();
    if(lastShortM5&&now-lastShortM5<=DOUBLE_CLICK_MS){lastShortM5=0;openMainMenu();return;}
    if(lastShortM5&&resultPage&&topLine){--topLine;revealAnswer=false;draw();}
    lastShortM5=now;
  }
  if(lastShortM5&&!aHeld&&millis()-lastShortM5>DOUBLE_CLICK_MS) {
    lastShortM5=0;if(resultPage&&topLine){--topLine;revealAnswer=false;draw();}
  }
  if(M5.BtnB.wasReleased()&&bHeld) {
    bHeld=false;if(resultPage&&visibleResultEnd<lines.size()){++topLine;revealAnswer=false;draw();}
  }
  serviceBackgroundLink(false);
  redrawIfDue();
  delay(appliedBrightness?(busy?5:10):25);
}
