#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WINVER 0x0A00
#define _WIN32_WINNT 0x0A00
#include "skin.hpp"
#include "engine.hpp"
#include <windowsx.h>
#include <deque>
#include <set>

using namespace pulse;
constexpr wchar_t APPCLASS[]=L"PulseClicker.Main.1";
constexpr wchar_t DIALOGCLASS[]=L"Bakston Clicker.Dialog.1";
constexpr wchar_t TESTCLASS[]=L"Bakston Clicker.Tester.1";
constexpr UINT WM_TRAY=WM_APP+40;
constexpr int DESIGN_H=804;
enum Id {
    ADD=100,DEL,DUP,IMPORT,EXPORT,LANG,SETTINGS,TESTER,HELP,BASIC,ADVANCED,
    ENABLED,TRIGGER,OUTPUT,HOLD,TOGGLE,CONSUME,LEFT,RIGHT,MIDDLE,UNLIMITED,RANDOM,FIXPOS,PICK,APPS,CLEARAPPS,START,STOP,
    NAME=200,CPS,INTERVAL,VARIATION,DUTY,LIMIT,DURATION,DELAY,XPOS,YPOS,APPFILTER,
    DIALOG_OK=300,DIALOG_CANCEL,DIALOG_AUTO,DIALOG_TRAY,DIALOG_PAUSE,DIALOG_FOLDER,DIALOG_RESET,TEST_RESET=350,
    TRAY_SHOW=400,TRAY_STOP,TRAY_EXIT
};
class App;
struct Popup {
    App* app=nullptr;HWND window=nullptr,list=nullptr;
    enum Kind { CaptureOutput,CaptureTrigger,Apps,Options } kind=CaptureOutput;
    std::vector<std::wstring> exeNames;
    bool autoStart=false,tray=true,pause=true;
};
struct Tester {
    App* app=nullptr;HWND window=nullptr;
    std::uint64_t left=0,right=0,middle=0,keyboard=0,other=0;
    std::wstring last=L"—";
    std::deque<ULONGLONG> arrivals;
    double peak=0;
    bool dirty=false;
    std::uint64_t total() const {return left+right+middle+keyboard+other;}
};
LRESULT CALLBACK MainProc(HWND,UINT,WPARAM,LPARAM);
LRESULT CALLBACK PopupProc(HWND,UINT,WPARAM,LPARAM);
LRESULT CALLBACK TesterProc(HWND,UINT,WPARAM,LPARAM);
int runSelfTest(const std::wstring& reportPath);

class App {
public:
    HWND window=nullptr,tooltip=nullptr;
    Skin skin;Engine engine;Settings settings;
    std::map<int,HWND> controls;
    std::map<HWND,std::wstring> tips;
    std::vector<Snapshot> stats;
    std::wstring settingsPath,status;
    ULONGLONG statusUntil=0;
    std::string lastSaved;
    int selected=0,page=0,scroll=0,listScroll=0,logicalWidth=1056,rateSource=0;
    bool loading=false,dirty=false,engineReady=false,hasTray=false,positionPicking=false;
    ULONGLONG pickAt=0;
    HWND popup=nullptr,tester=nullptr;
    HICON icon=nullptr;
    HDC bgDc=nullptr,frameDc=nullptr;
    HBITMAP bgBmp=nullptr,frameBmp=nullptr;
    HGDIOBJ bgOld=nullptr,frameOld=nullptr;
    int bufW=0,bufH=0;
    bool bgDirty=true,windowVisible=false;
    UINT uiTimerMs=0;
    std::uint64_t lastEngineSeq=0;

    void releaseBuffers() {
        if(bgDc){SelectObject(bgDc,bgOld);DeleteObject(bgBmp);DeleteDC(bgDc);bgDc=nullptr;bgBmp=nullptr;bgOld=nullptr;}
        if(frameDc){SelectObject(frameDc,frameOld);DeleteObject(frameBmp);DeleteDC(frameDc);frameDc=nullptr;frameBmp=nullptr;frameOld=nullptr;}
        bufW=0;bufH=0;bgDirty=true;
    }
    ~App(){releaseBuffers();}
    void markBgDirty() {bgDirty=true;if(window)InvalidateRect(window,nullptr,FALSE);}
    void syncUiTimer() {
        if(!window) return;
        bool visible=windowVisible && !IsIconic(window);
        UINT want=0;
        if(positionPicking) want=100;
        else if(visible && (engine.anyActive() || statusUntil>0)) want=250;
        if(want!=uiTimerMs) {
            if(uiTimerMs) KillTimer(window,1);
            if(want) SetTimer(window,1,want,nullptr);
            uiTimerMs=want;
        }
    }
    const wchar_t* tr(const wchar_t* pl,const wchar_t* en) const {return settings.english?en:pl;}
    Profile* profile(){return selected>=0&&selected<static_cast<int>(settings.profiles.size())?&settings.profiles[selected]:nullptr;}
    const Snapshot* snapshot() const {
        if(selected<0||selected>=static_cast<int>(settings.profiles.size())) return nullptr;
        for(auto& s:stats) if(s.id==settings.profiles[selected].id) return &s;return nullptr;
    }
    HWND h(int id) const {auto i=controls.find(id);return i==controls.end()?nullptr:i->second;}
    void invalidateArea(float x,float y,float w,float height) {
        RECT r=skin.rect(x,y-scroll,w,height);InvalidateRect(window,&r,FALSE);
    }
    void setTextIfChanged(int id,const std::wstring& text) {
        if(windowText(h(id))!=text)SetWindowTextW(h(id),text.c_str());
    }
    void say(const std::wstring& text) {status=text;statusUntil=GetTickCount64()+6000;invalidateArea(268,781,logicalWidth-292,23);syncUiTimer();}
    void error(const std::wstring& text) {MessageBoxW(window,text.c_str(),L"Bakston Clicker",MB_ICONWARNING|MB_OK);}
    void setTip(HWND target,const wchar_t* value) {
        bool exists=tips.find(target)!=tips.end();
        tips[target]=value;TOOLINFOW t{};t.cbSize=sizeof(t);t.uFlags=TTF_IDISHWND|TTF_SUBCLASS;t.hwnd=window;
        t.uId=reinterpret_cast<UINT_PTR>(target);t.lpszText=tips[target].data();
        SendMessageW(tooltip,exists?TTM_UPDATETIPTEXTW:TTM_ADDTOOLW,0,reinterpret_cast<LPARAM>(&t));
    }
    void updateTips() {
        setTip(h(TRIGGER),tr(L"Kliknij, a potem naciśnij klawisz lub przycisk myszy. F12 zatrzymuje wszystkie makra. Esc anuluje wybór.",L"Click, then press a key or mouse button. F12 stops all macros. Esc cancels."));
        setTip(h(OUTPUT),tr(L"Wybierz przycisk myszy lub klawisz klawiatury, naciskając go w oknie przechwytywania.",L"Choose a mouse button or keyboard key by pressing it in the capture dialog."));
        setTip(h(CPS),tr(L"Częstotliwość w akcjach na sekundę (0,1–10 000). Zmiana automatycznie przelicza odstęp w ms.",L"Frequency in actions per second (0.1–10,000). Editing automatically updates Interval (ms)."));
        setTip(h(INTERVAL),tr(L"Czas w milisekundach między kolejnymi akcjami (0,1–3 600 000 ms). 500 ms = 2 CPS. Zmiana automatycznie przelicza CPS.",L"Time in milliseconds between actions (0.1–3,600,000 ms). 500 ms = 2 CPS. Editing automatically updates CPS."));
        setTip(h(DUTY),tr(L"Procent cyklu, przez który przycisk pozostaje wciśnięty. Przy 20 CPS i 20%: 10 ms wciśnięcia, 40 ms przerwy.",L"Percentage of each cycle the input stays held down. At 20 CPS and 20%: 10 ms pressed, 40 ms released."));
        setTip(h(UNLIMITED),tr(L"Maksymalna możliwa szybkość. Wynik zależy od Windows i aplikacji. Największą szybkość daje czas wciśnięcia 0%.",L"Maximum achievable speed. Actual throughput depends on Windows and the target app. Fastest at 0% press duration."));
        setTip(h(CONSUME),tr(L"Blokuje fizyczny skrót w docelowej aplikacji. Wygenerowane kliknięcia nadal są wysyłane. Gdy edytor ma fokus, skrót pozostaje dostępny.",L"Blocks the physical hotkey from reaching the target app. Generated actions are still sent. Remains usable while the editor is focused."));
        setTip(h(APPFILTER),tr(L"Puste pole = wszystkie aplikacje. Kilka nazw rozdziel średnikiem, np. notepad.exe; calc.exe. Makro działa tylko wtedy, gdy wybrana aplikacja jest na pierwszym planie.",L"Empty = all applications. Separate multiple EXE names with semicolons, e.g. notepad.exe; calc.exe. Runs only when a listed app is focused."));
    }
    void button(int id,const wchar_t* label){controls[id]=skin.makeButton(window,id,label);}
    void edit(int id,int max=32){controls[id]=skin.makeEdit(window,id,max);}
    Profile newProfile() {
        Profile p;p.id=uniqueId();p.name=narrow(tr(L"Profil ",L"Profile "))+std::to_string(settings.profiles.size()+1);
        int candidates[]={VK_F6,VK_F7,VK_F8,VK_F9,VK_F10,VK_F11,VK_F5,VK_F4,VK_F3,VK_F2,VK_F1,VK_F13,VK_F14,VK_F15,VK_F16,VK_F17,VK_F18,VK_F19,VK_F20,VK_F21,VK_F22,VK_F23,VK_F24};
        for(int vk:candidates) {bool used=false;for(auto& q:settings.profiles) if(q.trigger.vk==vk) used=true;if(!used){p.trigger={vk,0,false};break;}}
        return p;
    }
    void load() {
        try {
            settingsPath=configDir()+L"\\profiles.json";
            if(GetFileAttributesW(settingsPath.c_str())!=INVALID_FILE_ATTRIBUTES) {
                try {settings=decodeSettings(readFile(settingsPath));}
                catch(...) {
                    auto corrupt=settingsPath+L".corrupt-"+std::to_wstring(GetTickCount64());CopyFileW(settingsPath.c_str(),corrupt.c_str(),FALSE);
                    try {settings=decodeSettings(readFile(settingsPath+L".bak"));status=L"Odtworzono profile z kopii zapasowej.";}
                    catch(...) {settings=Settings{};settings.profiles.push_back(newProfile());status=L"Uszkodzone ustawienia zachowano jako kopię. Utworzono nowy profil.";}
                    statusUntil=GetTickCount64()+15000;
                }
            } else settings.profiles.push_back(newProfile());
            std::set<std::string> ids;
            for(auto& p:settings.profiles) {if(p.id.empty()||ids.count(p.id)) p.id=uniqueId();ids.insert(p.id);}
            settings.autostart=getAutostart();
            if(settings.autostart) setAutostart(true);
            lastSaved=encodeSettings(settings);
            if(GetFileAttributesW(settingsPath.c_str())==INVALID_FILE_ATTRIBUTES) atomicSave(settingsPath,settings);
            selected=settings.profiles.empty()?-1:0;
        } catch(const std::exception&) {
            settings.profiles.push_back(newProfile());settingsPath.clear();status=L"Nie można otworzyć AppData. Ustawienia będą działać tylko w tej sesji.";
            statusUntil=GetTickCount64()+30000;
        }
    }
    void createControls() {
        tooltip=CreateWindowExW(WS_EX_TOPMOST,TOOLTIPS_CLASSW,nullptr,WS_POPUP|TTS_ALWAYSTIP,0,0,0,0,window,nullptr,GetModuleHandleW(nullptr),nullptr);
        SendMessageW(tooltip,TTM_SETMAXTIPWIDTH,0,420);
        for(int id:{ADD,DEL,DUP,IMPORT,EXPORT,LANG,SETTINGS,TESTER,HELP,BASIC,ADVANCED,ENABLED,TRIGGER,OUTPUT,HOLD,TOGGLE,CONSUME,LEFT,RIGHT,MIDDLE,UNLIMITED,RANDOM,FIXPOS,PICK,APPS,CLEARAPPS,START,STOP}) button(id,L"");
        for(int id:{CPS,INTERVAL,VARIATION,DUTY,LIMIT,DURATION,DELAY,XPOS,YPOS}) edit(id);
        edit(NAME,80);edit(APPFILTER,4096);
        translate();loadFields();
    }
    void translate() {
        auto set=[&](int id,const wchar_t* pl,const wchar_t* en){setTextIfChanged(id,tr(pl,en));};
        set(ADD,L"+  Dodaj profil",L"+  Add profile");set(DEL,L"Usuń",L"Delete");set(DUP,L"Duplikuj",L"Duplicate");
        set(IMPORT,L"Import",L"Import");set(EXPORT,L"Eksport",L"Export");set(LANG,L"PL  /  EN",L"PL  /  EN");
        set(SETTINGS,L"Ustawienia",L"Settings");set(TESTER,L"Tester CPS",L"CPS tester");set(HELP,L"Pomoc",L"Help");
        set(BASIC,L"Podstawowe",L"Basic");set(ADVANCED,L"Zaawansowane",L"Advanced");
        set(ENABLED,L"Profil włączony",L"Profile enabled");set(HOLD,L"Hold / przytrzymaj",L"Hold");set(TOGGLE,L"Toggle / przełącz",L"Toggle");
        set(CONSUME,L"Blokuj skrót w aplikacji",L"Block activation input");set(LEFT,L"LPM",L"Left");set(RIGHT,L"PPM",L"Right");set(MIDDLE,L"Środkowy",L"Middle");
        set(UNLIMITED,L"Unlimited",L"Unlimited");set(RANDOM,L"Losowe CPS ±%",L"Random CPS ±%");
        set(FIXPOS,L"Stała pozycja",L"Fixed position");set(PICK,L"Wskaż za 3 s",L"Pick in 3 sec");
        set(APPS,L"Wybierz aplikacje",L"Choose apps");set(CLEARAPPS,L"Wyczyść",L"Clear");
        set(START,L"Uruchom profil",L"Start profile");set(STOP,L"■  STOP ALL · F12",L"■  STOP ALL · F12");
        updateTips();
        markBgDirty();
    }
    void loadFields() {
        loading=true;rateSource=0;auto p=profile();
        auto set=[&](int id,const std::wstring& text){setTextIfChanged(id,text);};
        if(p) {
            set(NAME,wide(p->name));
            set(CPS,number(effectiveCps(*p),4));
            set(INTERVAL,number(effectiveIntervalMs(*p),4));
            set(VARIATION,number(p->variation));set(DUTY,number(p->duty));
            set(LIMIT,std::to_wstring(p->clickLimit));set(DURATION,number(p->duration));set(DELAY,number(p->delay));
            set(XPOS,std::to_wstring(p->x));set(YPOS,std::to_wstring(p->y));set(APPFILTER,wide(p->apps));
            set(TRIGGER,keyName(p->trigger,settings.english));set(OUTPUT,keyName(p->output,settings.english));
        } else {
            for(int id:{NAME,CPS,INTERVAL,VARIATION,DUTY,LIMIT,DURATION,DELAY,XPOS,YPOS,APPFILTER,TRIGGER,OUTPUT}) set(id,L"");
        }
        for(int id:{NAME,CPS,INTERVAL,VARIATION,DUTY,LIMIT,DURATION,DELAY,XPOS,YPOS,APPFILTER,ENABLED,TRIGGER,OUTPUT,HOLD,TOGGLE,CONSUME,LEFT,RIGHT,MIDDLE,UNLIMITED,RANDOM,FIXPOS,PICK,APPS,CLEARAPPS,START,DEL,DUP}) EnableWindow(h(id),p!=nullptr);
        if(p) {
            EnableWindow(h(CPS),!p->unlimited);
            EnableWindow(h(INTERVAL),!p->unlimited);
            EnableWindow(h(VARIATION),p->random&&!p->unlimited);
            EnableWindow(h(RANDOM),!p->unlimited);
            EnableWindow(h(XPOS),p->fixed&&p->output.mouse());
            EnableWindow(h(YPOS),p->fixed&&p->output.mouse());
            EnableWindow(h(PICK),p->output.mouse());
            EnableWindow(h(FIXPOS),p->output.mouse());
        }
        loading=false;dirty=false;markBgDirty();
        for(auto [id,c]:controls) if(id<NAME) InvalidateRect(c,nullptr,FALSE);
    }
    void onEditChange(int id) {
        if(loading) return;
        dirty=true;
        if(id==CPS) {
            rateSource=1;
            double v=0;
            if(parseNumber(windowText(h(CPS)),v)&&v>=0.1&&v<=10000.0) {
                loading=true;
                setTextIfChanged(INTERVAL,number(1000.0/v,4));
                loading=false;
            }
        } else if(id==INTERVAL) {
            rateSource=2;
            double v=0;
            if(parseNumber(windowText(h(INTERVAL)),v)&&v>=0.1&&v<=3600000.0) {
                loading=true;
                setTextIfChanged(CPS,number(1000.0/v,4));
                loading=false;
            }
        }
        SetTimer(window,2,700,nullptr);
    }
    bool saveDirect() {
        auto data=encodeSettings(settings);if(data==lastSaved) return true;
        try {
            if(settingsPath.empty()) throw std::runtime_error("No settings directory");
            atomicSave(settingsPath,settings);lastSaved=data;engine.configure(settings);
            say(tr(L"Zapisano automatycznie",L"Saved automatically"));return true;
        } catch(...) {engine.configure(settings);say(tr(L"Błąd zapisu ustawień — zmiany działają w tej sesji",L"Settings could not be saved — changes work in this session"));return false;}
    }
    bool commit(bool notify=false) {
        auto p=profile();if(!p||loading||!dirty) return true;
        Profile next=*p;std::wstring issue;
        auto parse=[&](int id,double lo,double hi,double& value,const wchar_t* label) {
            double v;if(!parseNumber(windowText(h(id)),v)||v<lo||v>hi) {if(issue.empty()) issue=std::wstring(label)+L": "+number(lo)+L" – "+number(hi);return false;}
            value=v;return true;
        };
        next.name=narrow(windowText(h(NAME)));if(next.name.empty()) next.name=narrow(tr(L"Profil",L"Profile"));
        bool useInterval=(rateSource==2)||(rateSource==0&&next.intervalMode);
        if(useInterval) {
            double ms=next.intervalMs;
            if(parse(INTERVAL,.1,3600000,ms,tr(L"Odstęp (ms)",L"Interval (ms)"))) applyIntervalMs(next,ms);
        } else {
            double c=next.cps;
            if(parse(CPS,.1,10000,c,L"CPS")) applyCps(next,c);
        }
        parse(VARIATION,0,90,next.variation,L"Random %");parse(DUTY,0,90,next.duty,L"Duty %");
        double limit=static_cast<double>(next.clickLimit),x=next.x,y=next.y;
        parse(LIMIT,0,1e12,limit,tr(L"Limit kliknięć",L"Click limit"));if(std::floor(limit)!=limit) issue=tr(L"Limit kliknięć musi być liczbą całkowitą.",L"Click limit must be an integer.");
        parse(DURATION,0,604800,next.duration,tr(L"Limit czasu (s)",L"Duration (sec)"));parse(DELAY,0,3600,next.delay,tr(L"Opóźnienie (s)",L"Delay (sec)"));
        parse(XPOS,-100000,100000,x,L"X");parse(YPOS,-100000,100000,y,L"Y");
        if(!issue.empty()) {say(issue);if(notify) error(std::wstring(tr(L"Popraw pole przed kontynuowaniem:\n",L"Correct the field before continuing:\n"))+issue);return false;}
        next.clickLimit=static_cast<std::uint64_t>(limit);next.x=static_cast<int>(x);next.y=static_cast<int>(y);next.apps=narrow(windowText(h(APPFILTER)));
        normalize(next);*p=next;dirty=false;rateSource=0;saveDirect();markBgDirty();return true;
    }
    void place(int id,float x,float y,float w,float height,bool visible=true) {
        auto r=skin.rect(x,y-scroll,w,height);SetWindowPos(h(id),nullptr,r.left,r.top,r.right-r.left,r.bottom-r.top,SWP_NOZORDER|SWP_NOACTIVATE);
        ShowWindow(h(id),visible?SW_SHOW:SW_HIDE);
    }
    void layout() {
        RECT client;GetClientRect(window,&client);logicalWidth=std::max(920,static_cast<int>((client.right-client.left)/skin.scale));
        int view=static_cast<int>((client.bottom-client.top)/skin.scale);scroll=std::clamp(scroll,0,std::max(0,DESIGN_H-view));
        SCROLLINFO si{sizeof(si),SIF_RANGE|SIF_PAGE|SIF_POS,0,DESIGN_H-1,static_cast<UINT>(view),scroll,0};SetScrollInfo(window,SB_VERT,&si,TRUE);
        float left=268,w=logicalWidth-left-24,half=(w-14)/2;
        place(TESTER,logicalWidth-360,32,124,38);place(SETTINGS,logicalWidth-226,32,120,38);place(HELP,logicalWidth-96,32,72,38);
        place(ADD,24,170,220,42);place(DUP,24,646,104,36);place(DEL,138,646,106,36);
        place(IMPORT,24,696,104,34);place(EXPORT,138,696,106,34);place(LANG,24,744,220,34);
        place(NAME,left+12,117,w-207,32);place(ENABLED,left+w-181,112,181,42);
        place(BASIC,left,174,154,36);place(ADVANCED,left+164,174,174,36);
        bool basic=page==0,p=profile()!=nullptr;
        place(TRIGGER,left+18,282,half-36,42,basic&&p);place(HOLD,left+18,338,(half-42)/2,37,basic&&p);place(TOGGLE,left+24+(half-42)/2,338,(half-42)/2,37,basic&&p);
        place(CONSUME,left+18,384,half-36,30,basic&&p);
        place(OUTPUT,left+half+32,282,half-36,42,basic&&p);
        float quick=(half-48)/3;place(LEFT,left+half+32,338,quick,37,basic&&p);place(RIGHT,left+half+38+quick,338,quick,37,basic&&p);place(MIDDLE,left+half+44+2*quick,338,quick,37,basic&&p);
        place(CPS,left+26,512,82,26,basic&&p);
        place(INTERVAL,left+136,512,98,26,basic&&p);
        float mid=left+std::max(258.0f,w*.37f);
        place(UNLIMITED,mid,483,152,34,basic&&p);place(RANDOM,mid,523,160,34,basic&&p);place(VARIATION,mid+172,529,44,22,basic&&p);
        place(DUTY,left+w-130,512,76,26,basic&&p);
        float third=(w-52)/3;
        place(LIMIT,left+26,308,third-20,26,!basic&&p);place(DURATION,left+44+third,308,third-20,26,!basic&&p);place(DELAY,left+62+third*2,308,third-20,26,!basic&&p);
        place(FIXPOS,left+18,433,150,38,!basic&&p);place(XPOS,left+196,440,74,26,!basic&&p);place(YPOS,left+298,440,74,26,!basic&&p);place(PICK,left+w-176,433,158,38,!basic&&p);
        place(APPFILTER,left+26,581,w-244,28,!basic&&p);place(APPS,left+w-196,575,178,40,!basic&&p);place(CLEARAPPS,left+w-110,621,92,24,!basic&&p);
        place(START,left,670,w/2-7,44,p);place(STOP,left+w/2+7,670,w/2-7,44,true);
        markBgDirty();
    }
    void ensureBuffers(HDC target,int cx,int cy) {
        cx=std::max(1,cx);cy=std::max(1,cy);
        if(bgDc && frameDc && bufW==cx && bufH==cy) return;
        releaseBuffers();
        bgDc=CreateCompatibleDC(target);bgBmp=CreateCompatibleBitmap(target,cx,cy);bgOld=SelectObject(bgDc,bgBmp);
        frameDc=CreateCompatibleDC(target);frameBmp=CreateCompatibleBitmap(target,cx,cy);frameOld=SelectObject(frameDc,frameBmp);
        bufW=cx;bufH=cy;bgDirty=true;
    }
    void paintStatic(HDC dc,int cx,int cy) {
        RECT full{0,0,cx,cy};
        FillRect(dc,&full,skin.bgBrush);
        SetViewportOrgEx(dc,0,-skin.px(static_cast<float>(scroll)),nullptr);
        float width=static_cast<float>(logicalWidth),left=268,w=width-left-24,half=(w-14)/2;
        skin.fill(dc,0,96,256,DESIGN_H-96,SIDE);
        {
            Gdiplus::Graphics g(dc);g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
            skin.line(g,0,96,width,96,BORDER);
            skin.round(g,209,121,35,25,7,CARD,BORDER);
            int visibleRows=6;
            listScroll=std::clamp(listScroll,0,std::max(0,static_cast<int>(settings.profiles.size())-visibleRows));
            for(int row=0;row<visibleRows;++row) {
                int i=row+listScroll;if(i>=static_cast<int>(settings.profiles.size())) break;auto& p=settings.profiles[i];
                float y=228+row*65;bool chosen=i==selected,active=false,paused=false;
                for(auto& s:stats) if(s.id==p.id){active=s.active;paused=s.paused;break;}
                skin.round(g,24,y,220,57,9,chosen?RGB(24,52,59):CARD,chosen?RGB(52,133,122):BORDER);
                skin.dot(g,40,y+17,3.5f,active?(paused?VIOLET:ACCENT):(p.enabled?MUTED:RGB(65,77,97)));
            }
            skin.line(g,24,684,244,684,BORDER);
            skin.round(g,left,109,w-195,45,8,FIELD,BORDER);
            auto p=profile();
            if(p && page==0) {
                skin.round(g,left,226,half,202,12,CARD);skin.round(g,left+half+14,226,half,202,12,CARD);
                skin.round(g,left,442,w,164,12,CARD);
                skin.round(g,left+18,506,98,38,8,FIELD);
                skin.round(g,left+128,506,114,38,8,FIELD);
                float mid=left+std::max(258.0f,w*.37f);skin.round(g,mid+166,523,56,34,7,FIELD);
                skin.round(g,left+w-138,506,92,38,8,FIELD);
            } else if(p) {
                float third=(w-52)/3;
                skin.round(g,left,226,w,146,12,CARD);
                skin.round(g,left+18,302,third-4,38,8,FIELD);skin.round(g,left+36+third,302,third-4,38,8,FIELD);skin.round(g,left+54+third*2,302,third-4,38,8,FIELD);
                skin.round(g,left,386,w,136,12,CARD);
                skin.round(g,left+190,433,86,38,7,FIELD);skin.round(g,left+292,433,86,38,7,FIELD);
                skin.round(g,left,536,w,114,12,CARD);skin.round(g,left+18,575,w-228,40,8,FIELD);
            }
            skin.round(g,left,730,w,50,10,CARD);
        }
        DrawIconEx(dc,skin.px(24),skin.px(28),icon,skin.px(42),skin.px(42),0,nullptr,DI_NORMAL);
        skin.text(dc,L"Bakston Clicker",80,22,230,34,TEXT,skin.title);skin.text(dc,tr(L"Wiele makr",L"Multiple macros"),81,59,270,20,MUTED,skin.tinyFont);
        skin.text(dc,tr(L"PROFILE",L"PROFILES"),24,123,152,25,MUTED,skin.bold);
        skin.text(dc,std::to_wstring(settings.profiles.size()),209,121,35,25,ACCENT,skin.bold,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
        for(int row=0;row<6;++row) {
            int i=row+listScroll;if(i>=static_cast<int>(settings.profiles.size())) break;auto& p=settings.profiles[i];
            float y=228+row*65;bool chosen=i==selected;
            skin.text(dc,wide(p.name),51,y+4,137,24,p.enabled?TEXT:MUTED,skin.bold);
            skin.text(dc,keyName(p.output,settings.english),39,y+28,161,21,MUTED,skin.tinyFont);
            skin.text(dc,keyName(p.trigger,settings.english),183,y+6,50,23,chosen?ACCENT:MUTED,skin.tinyFont,DT_RIGHT|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS);
        }
        if(settings.profiles.size()>6) skin.text(dc,tr(L"Przewiń listę kółkiem myszy",L"Scroll the list with the mouse wheel"),24,620,220,20,MUTED,skin.tinyFont);
        auto p=profile();
        if(!p) {
            skin.text(dc,tr(L"Dodaj pierwszy profil",L"Add your first profile"),left,330,w,50,TEXT,skin.title,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
            skin.text(dc,tr(L"Kliknij Dodaj profil po lewej, aby utworzyć makro.",L"Click Add profile on the left to create a macro."),left,391,w,30,MUTED,skin.body,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
        } else if(page==0) {
            skin.text(dc,tr(L"01 / AKTYWACJA",L"01 / ACTIVATION"),left+18,241,half-36,24,ACCENT,skin.bold);
            skin.text(dc,tr(L"Klawisz lub przycisk uruchamiający",L"Activation key or mouse button"),left+18,264,half-36,18,MUTED,skin.tinyFont);
            skin.text(dc,tr(L"02 / AKCJA",L"02 / ACTION"),left+half+32,241,half-36,24,VIOLET,skin.bold);
            skin.text(dc,tr(L"Co ma być klikane? Naciśnij, aby wybrać.",L"What should repeat? Click to capture."),left+half+32,264,half-36,18,MUTED,skin.tinyFont);
            skin.text(dc,p->output.mouse()?tr(L"Przycisk myszy",L"Mouse button"):tr(L"Klawisz klawiatury",L"Keyboard key"),left+half+32,386,half-36,26,MUTED,skin.tinyFont);
            skin.text(dc,tr(L"03 / TEMPO",L"03 / RATE"),left+18,456,w-36,24,ACCENT,skin.bold);
            skin.text(dc,L"CPS",left+18,483,98,18,MUTED,skin.tinyFont);
            skin.text(dc,tr(L"Odstęp (ms)",L"Interval (ms)"),left+128,483,114,18,MUTED,skin.tinyFont);
            skin.text(dc,tr(L"Czas wciśnięcia",L"Press duration"),left+w-138,483,128,18,MUTED,skin.tinyFont);
            skin.text(dc,L"%",left+w-38,510,24,28,MUTED,skin.bold);
            skin.text(dc,tr(L"0% = krótki klik",L"0% = instant tap"),left+w-138,548,128,20,MUTED,skin.tinyFont);
            double period=intervalSeconds(*p,.5)*1000;
            auto detail=p->unlimited?tr(L"Unlimited: szybkość zależy od aplikacji i systemu",L"Unlimited: throughput depends on the app and system"):
                (tr(L"Cykl: ",L"Cycle: ")+number(period,2)+L" ms  ·  "+number(1000.0/period,4)+L" CPS  ·  "+tr(L"Wciśnięcie: ",L"Pressed: ")+number(period*p->duty/100,2)+L" ms");
            skin.text(dc,detail,left+18,574,w-36,21,MUTED,skin.tinyFont);
            skin.text(dc,tr(L"Skróty działają globalnie. F12 zatrzymuje wszystkie profile.",L"Hotkeys work globally. F12 stops every profile."),left,620,w,26,MUTED,skin.body);
        } else {
            float third=(w-52)/3;
            skin.text(dc,tr(L"04 / LIMITY I OPÓŹNIENIE",L"04 / LIMITS & DELAY"),left+18,241,w-36,25,ACCENT,skin.bold);
            skin.text(dc,tr(L"Limit kliknięć",L"Click limit"),left+18,275,third,19,MUTED,skin.tinyFont);
            skin.text(dc,tr(L"Limit czasu (s)",L"Duration (sec)"),left+36+third,275,third,19,MUTED,skin.tinyFont);
            skin.text(dc,tr(L"Opóźnienie startu (s)",L"Start delay (sec)"),left+54+third*2,275,third,19,MUTED,skin.tinyFont);
            skin.text(dc,tr(L"0 = bez limitu / bez opóźnienia. Limity liczą się od aktywacji.",L"0 = no limit / no delay. Limits count from activation."),left+18,343,w-36,21,MUTED,skin.tinyFont);
            skin.text(dc,tr(L"05 / POZYCJA KURSORA",L"05 / CURSOR POSITION"),left+18,400,w-36,25,VIOLET,skin.bold);
            skin.text(dc,L"X",left+178,434,16,32,MUTED,skin.bold);skin.text(dc,L"Y",left+280,434,16,32,MUTED,skin.bold);
            skin.text(dc,p->output.mouse()?tr(L"Wyłączone: klikaj w aktualnej pozycji. Włączone: przesuń kursor do X, Y.",L"Off: click at the current cursor. On: move the cursor to X, Y."):tr(L"Pozycja dotyczy tylko akcji przyciskiem myszy.",L"Position applies only to mouse button actions."),left+18,480,w-36,24,MUTED,skin.tinyFont);
            skin.text(dc,tr(L"06 / WYBRANE APLIKACJE",L"06 / SELECTED APPLICATIONS"),left+18,549,w-36,24,ACCENT,skin.bold);
            skin.text(dc,tr(L"Puste = wszystkie. Nazwy EXE rozdziel średnikiem.",L"Empty = all apps. Separate EXE names with semicolons."),left+18,620,w-138,24,MUTED,skin.tinyFont);
        }
        SetViewportOrgEx(dc,0,0,nullptr);
    }
    void paint(HDC target,const RECT& clip) {
        RECT client;GetClientRect(window,&client);int cx=client.right,cy=client.bottom;
        if(cx<=0||cy<=0) return;
        ensureBuffers(target,cx,cy);
        if(bgDirty) {paintStatic(bgDc,cx,cy);bgDirty=false;}
        RECT rc;
        if(!IntersectRect(&rc,&client,&clip)) rc=client;
        int rw=rc.right-rc.left,rh=rc.bottom-rc.top;
        BitBlt(frameDc,rc.left,rc.top,rw,rh,bgDc,rc.left,rc.top,SRCCOPY);
        float width=static_cast<float>(logicalWidth),left=268,w=width-left-24;
        RECT dynArea=skin.rect(left,730-static_cast<float>(scroll),w,76);
        RECT dummy;
        if(IntersectRect(&dummy,&rc,&dynArea)) {
            int saved=SaveDC(frameDc);
            IntersectClipRect(frameDc,rc.left,rc.top,rc.right,rc.bottom);
            SetViewportOrgEx(frameDc,0,-skin.px(static_cast<float>(scroll)),nullptr);
            int active=0;for(auto& st:stats) if(st.active) ++active;
            auto s=snapshot();
            skin.fastDot(frameDc,left+18,755,4,s&&s->active?(s->paused?VIOLET:ACCENT):MUTED);
            skin.text(frameDc,s&&s->active?(s->paused?tr(L"Wstrzymany",L"Paused"):tr(L"Działa",L"Running")):tr(L"Gotowy",L"Ready"),left+30,740,140,29,TEXT,skin.bold);
            skin.text(frameDc,number(s?s->actualCps:0,1)+L" CPS",left+w-278,740,131,29,ACCENT,skin.bold,DT_RIGHT|DT_VCENTER|DT_SINGLELINE);
            skin.text(frameDc,std::to_wstring(active)+tr(L" aktywnych",L" active"),left+w-137,740,116,29,MUTED,skin.tinyFont,DT_RIGHT|DT_VCENTER|DT_SINGLELINE);
            if(statusUntil>GetTickCount64()) skin.text(frameDc,status,left,782,w,20,status.find(L"Błąd")!=std::wstring::npos?DANGER:MUTED,skin.tinyFont);
            else skin.text(frameDc,tr(L"Ustawienia zapisują się w AppData  ·  v1.0.6",L"Settings save to AppData  ·  v1.0.6"),left,782,w,20,MUTED,skin.tinyFont);
            RestoreDC(frameDc,saved);
        }
        BitBlt(target,rc.left,rc.top,rw,rh,frameDc,rc.left,rc.top,SRCCOPY);
    }
    void drawButton(const DRAWITEMSTRUCT& d) {
        auto p=profile();bool checked=false,primary=d.CtlID==ADD||d.CtlID==START;
        if(p) switch(d.CtlID) {
            case ENABLED:checked=p->enabled;break;case HOLD:checked=p->hold;break;case TOGGLE:checked=!p->hold;break;
            case CONSUME:checked=p->consume;break;case UNLIMITED:checked=p->unlimited;break;case RANDOM:checked=p->random;break;
            case FIXPOS:checked=p->fixed;break;case LEFT:checked=p->output.vk==VK_LBUTTON;break;case RIGHT:checked=p->output.vk==VK_RBUTTON;break;case MIDDLE:checked=p->output.vk==VK_MBUTTON;break;
        }
        if(d.CtlID==BASIC) checked=page==0;if(d.CtlID==ADVANCED) checked=page==1;
        bool checkbox=d.CtlID==ENABLED||d.CtlID==CONSUME||d.CtlID==UNLIMITED||d.CtlID==RANDOM||d.CtlID==FIXPOS;
        COLORREF surround=CARD;
        switch(d.CtlID) {
            case ADD:case DEL:case DUP:case IMPORT:case EXPORT:case LANG:surround=SIDE;break;
            case TESTER:case SETTINGS:case HELP:case BASIC:case ADVANCED:case ENABLED:case START:case STOP:surround=BG;break;
        }
        skin.button(d,checked,primary,d.CtlID==STOP||d.CtlID==DEL,checkbox,surround);
    }
    void tray(bool add) {
        NOTIFYICONDATAW n{};n.cbSize=sizeof(n);n.hWnd=window;n.uID=1;n.uFlags=NIF_ICON|NIF_MESSAGE|NIF_TIP;n.uCallbackMessage=WM_TRAY;n.hIcon=icon;
        wcscpy_s(n.szTip,L"Bakston Clicker • F12 = STOP ALL");
        if(add) {hasTray=Shell_NotifyIconW(NIM_ADD,&n)!=FALSE;n.uVersion=NOTIFYICON_VERSION_4;Shell_NotifyIconW(NIM_SETVERSION,&n);}
        else {Shell_NotifyIconW(NIM_DELETE,&n);hasTray=false;}
    }
    void show(){ShowWindow(window,SW_RESTORE);SetForegroundWindow(window);tick();}
    void trayMenu() {
        auto menu=CreatePopupMenu();AppendMenuW(menu,MF_STRING,TRAY_SHOW,tr(L"Pokaż Bakston Clicker",L"Show Bakston Clicker"));AppendMenuW(menu,MF_STRING,TRAY_STOP,L"STOP ALL  ·  F12");AppendMenuW(menu,MF_SEPARATOR,0,nullptr);AppendMenuW(menu,MF_STRING,TRAY_EXIT,tr(L"Zakończ",L"Exit"));
        POINT p;GetCursorPos(&p);SetForegroundWindow(window);int id=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_RIGHTBUTTON,p.x,p.y,0,window,nullptr);DestroyMenu(menu);
        if(id==TRAY_SHOW) show();if(id==TRAY_STOP) engine.stopAll();if(id==TRAY_EXIT) PostMessageW(window,WM_CLOSE,0,0);
    }
    void openPopup(Popup::Kind kind);
    void openTester();
    void command(int id) {
        if(id==STOP) {engine.stopAll();say(tr(L"Zatrzymano wszystkie profile",L"All profiles stopped"));return;}
        if(id==HELP) {
            error(tr(L"1. Dodaj profil tworzy nowe makro.\n2. Kliknij pole AKTYWACJA i naciśnij skrót.\n3. Kliknij pole AKCJA i naciśnij klawisz lub przycisk myszy.\n4. Wpisz wartość w polu CPS albo Odstęp (ms) — drugie pole przeliczy się automatycznie.\n5. Toggle: skrót włącza i wyłącza. Hold: działa podczas trzymania.\n\nF12 zatrzymuje wszystko. Profile mogą działać równocześnie, także po minimalizacji.\nDomyślnie makra są wstrzymane podczas pracy w edytorze.\nTester CPS pozwala sprawdzić odbierane kliknięcia.\nW Zaawansowanych ustawisz limity, pozycję i aplikacje.",L"1. Add profile creates a macro.\n2. Click ACTIVATION and press your hotkey.\n3. Click ACTION and press a keyboard key or mouse button.\n4. Enter a value in CPS or Interval (ms) — the other field updates automatically.\n5. Toggle: press to start/stop. Hold: run while held.\n\nF12 stops everything. Profiles can run together, even when minimized.\nMacros pause in the editor by default.\nUse the CPS tester to verify received input.\nAdvanced contains limits, position and application filters."));return;
        }
        if(!commit(true)) return;
        auto p=profile();
        if(id==ADD) {
            if(settings.profiles.size()>=256) {error(tr(L"Maksymalnie 256 profili.",L"Maximum: 256 profiles."));return;}
            settings.profiles.push_back(newProfile());selected=static_cast<int>(settings.profiles.size())-1;listScroll=std::max(0,selected-5);saveDirect();loadFields();layout();return;
        }
        if(id==DEL&&p) {settings.profiles.erase(settings.profiles.begin()+selected);selected=std::min(selected,static_cast<int>(settings.profiles.size())-1);saveDirect();loadFields();layout();return;}
        if(id==DUP&&p) {if(settings.profiles.size()>=256) return;Profile q=*p;q.id=uniqueId();q.name+=narrow(tr(L" — kopia",L" — copy"));q.trigger=newProfile().trigger;settings.profiles.push_back(q);selected=static_cast<int>(settings.profiles.size())-1;listScroll=std::max(0,selected-5);saveDirect();loadFields();layout();return;}
        if(id==BASIC||id==ADVANCED){page=id==BASIC?0:1;layout();return;}
        if(id==LANG){settings.english=!settings.english;translate();saveDirect();loadFields();return;}
        if(id==SETTINGS){openPopup(Popup::Options);return;}if(id==TESTER){openTester();return;}
        if(id==EXPORT) {auto file=chooseFile(window,true);if(file.empty()) return;try{writeFile(file,encodeSettings(settings));say(tr(L"Wyeksportowano profile",L"Profiles exported"));}catch(...){error(tr(L"Nie udało się zapisać pliku.",L"Could not save the file."));}return;}
        if(id==IMPORT) {
            engine.stopAll();auto file=chooseFile(window,false);if(file.empty()) return;
            try {
                auto incoming=decodeSettings(readFile(file));
                if(incoming.profiles.empty()) {say(tr(L"Plik nie zawiera profili",L"The file contains no profiles"));return;}
                if(settings.profiles.size()+incoming.profiles.size()>256) throw std::runtime_error("Too many profiles");
                for(auto q:incoming.profiles){q.id=uniqueId();settings.profiles.push_back(q);}
                selected=settings.profiles.empty()?-1:static_cast<int>(settings.profiles.size()-incoming.profiles.size());
                saveDirect();loadFields();layout();say(tr(L"Dodano zaimportowane profile",L"Imported profiles added"));
            }catch(...){error(tr(L"Nieprawidłowy plik profili (lub więcej niż 256 profili).",L"Invalid profile file (or more than 256 profiles)."));}return;
        }
        if(!p) return;
        if(id==TRIGGER||id==OUTPUT){openPopup(id==TRIGGER?Popup::CaptureTrigger:Popup::CaptureOutput);return;}
        if(id==START){engine.toggleManual(p->id);say(tr(L"Profil uruchomi się po przejściu do innego okna lub testera",L"The profile will run when you switch to another window or the tester"));return;}
        if(id==APPS){openPopup(Popup::Apps);return;}
        if(id==PICK){engine.stopAll();positionPicking=true;pickAt=GetTickCount64()+3000;say(tr(L"Ustaw kursor nad docelowym punktem. Zapis za 3 sekundy…",L"Move the cursor to the target point. Capturing in 3 seconds…"));ShowWindow(window,SW_MINIMIZE);syncUiTimer();return;}
        switch(id) {
            case ENABLED:p->enabled=!p->enabled;break;case HOLD:p->hold=true;break;case TOGGLE:p->hold=false;break;
            case CONSUME:p->consume=!p->consume;break;case UNLIMITED:p->unlimited=!p->unlimited;break;case RANDOM:p->random=!p->random;break;
            case FIXPOS:p->fixed=!p->fixed;break;
            case LEFT:p->output={VK_LBUTTON,0,false};break;case RIGHT:p->output={VK_RBUTTON,0,false};break;case MIDDLE:p->output={VK_MBUTTON,0,false};break;
            case CLEARAPPS:p->apps.clear();break;default:return;
        }
        saveDirect();loadFields();
    }
    void tick() {
        auto seq=engine.sequence();
        if(seq!=lastEngineSeq) {
            lastEngineSeq=seq;
            auto next=engine.snapshots();
            bool listChanged=next.size()!=stats.size(),cpsChanged=listChanged;
            if(!listChanged) for(std::size_t i=0;i<next.size();++i) {
                auto& a=next[i];auto& b=stats[i];
                if(a.id!=b.id||a.active!=b.active||a.paused!=b.paused) listChanged=true;
                if(std::llround(a.actualCps*10.0)!=std::llround(b.actualCps*10.0)) cpsChanged=true;
            }
            stats=std::move(next);auto s=snapshot();
            setTextIfChanged(START,s&&s->active?tr(L"Zatrzymaj profil",L"Stop profile"):tr(L"Uruchom profil",L"Start profile"));
            if(listChanged) {bgDirty=true;invalidateArea(24,228,220,390);}
            if(listChanged||cpsChanged) invalidateArea(268,730,logicalWidth-292,50);
            for(auto& stat:stats) if(stat.errors&&statusUntil<GetTickCount64()) {say(tr(L"Windows odrzucił wysyłanie wejścia. Sprawdź uprawnienia aplikacji.",L"Windows rejected input. Check application permissions."));break;}
        }
        if(statusUntil&&statusUntil<=GetTickCount64()) {
            statusUntil=0;invalidateArea(268,781,logicalWidth-292,23);
        }
        if(positionPicking&&GetTickCount64()>=pickAt) {
            positionPicking=false;POINT point;GetCursorPos(&point);if(auto p=profile()){p->x=point.x;p->y=point.y;p->fixed=true;saveDirect();loadFields();}
            show();say(tr(L"Zapisano pozycję kursora",L"Cursor position saved"));
        }
        syncUiTimer();
    }
};

static void positionChild(Skin& s,HWND h,int x,int y,int w,int height) {auto r=s.rect(static_cast<float>(x),static_cast<float>(y),static_cast<float>(w),static_cast<float>(height));MoveWindow(h,r.left,r.top,r.right-r.left,r.bottom-r.top,TRUE);}
static HWND dialogButton(Popup& p,int id,const wchar_t* label,int x,int y,int w,int h) {
    auto target=p.app->skin.makeButton(p.window,id,label);positionChild(p.app->skin,target,x,y,w,h);return target;
}
static HWND centeredWindow(App& app,const wchar_t* klass,const wchar_t* title,int w,int height,DWORD style,HWND owner,void* data) {
    RECT parent;GetWindowRect(app.window,&parent);RECT size{0,0,app.skin.px(static_cast<float>(w)),app.skin.px(static_cast<float>(height))};
    AdjustWindowRectEx(&size,style,FALSE,WS_EX_APPWINDOW);
    int ww=size.right-size.left,hh=size.bottom-size.top;
    return CreateWindowExW(WS_EX_APPWINDOW,klass,title,style,(parent.left+parent.right-ww)/2,(parent.top+parent.bottom-hh)/2,ww,hh,owner,nullptr,GetModuleHandleW(nullptr),data);
}
void App::openPopup(Popup::Kind kind) {
    if(popup){SetForegroundWindow(popup);return;}
    engine.stopAll();auto p=new Popup;p->app=this;p->kind=kind;
    p->autoStart=settings.autostart;p->tray=settings.tray;p->pause=settings.pauseInEditor;
    int height=kind==Popup::Apps?488:(kind==Popup::Options?378:258);
    auto title=kind==Popup::Options?tr(L"Ustawienia Bakston Clicker",L"Bakston Clicker settings"):(kind==Popup::Apps?tr(L"Wybierz aplikacje",L"Choose applications"):tr(L"Naciśnij przycisk",L"Press an input"));
    popup=centeredWindow(*this,DIALOGCLASS,title,570,height,WS_POPUP|WS_CAPTION|WS_SYSMENU|WS_CLIPCHILDREN,window,p);
    if(!popup){delete p;return;}EnableWindow(window,FALSE);ShowWindow(popup,SW_SHOW);SetForegroundWindow(popup);
    if(kind==Popup::CaptureOutput||kind==Popup::CaptureTrigger) engine.capture(popup);
}
LRESULT CALLBACK PopupProc(HWND hwnd,UINT msg,WPARAM w,LPARAM l) {
    auto p=reinterpret_cast<Popup*>(GetWindowLongPtrW(hwnd,GWLP_USERDATA));
    if(msg==WM_NCCREATE) {p=reinterpret_cast<Popup*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams);p->window=hwnd;SetWindowLongPtrW(hwnd,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(p));}
    if(!p) return DefWindowProcW(hwnd,msg,w,l);
    auto& a=*p->app;auto& s=a.skin;
    switch(msg) {
        case WM_CREATE: {
            darkTitle(hwnd);SendMessageW(hwnd,WM_SETICON,ICON_SMALL,reinterpret_cast<LPARAM>(a.icon));
            if(p->kind==Popup::CaptureOutput||p->kind==Popup::CaptureTrigger) {
                auto cancel=dialogButton(*p,DIALOG_CANCEL,a.tr(L"Anuluj / Esc",L"Cancel / Esc"),205,190,160,40);SetPropW(cancel,L"PulseCancel",reinterpret_cast<HANDLE>(1));
            } else if(p->kind==Popup::Apps) {
                p->exeNames=runningApps();p->list=CreateWindowExW(0,L"LISTBOX",L"",WS_CHILD|WS_VISIBLE|WS_TABSTOP|WS_VSCROLL|LBS_MULTIPLESEL|LBS_NOINTEGRALHEIGHT,0,0,0,0,hwnd,reinterpret_cast<HMENU>(350),GetModuleHandleW(nullptr),nullptr);
                positionChild(s,p->list,24,107,522,298);SendMessageW(p->list,WM_SETFONT,reinterpret_cast<WPARAM>(s.body),FALSE);
                for(std::size_t i=0;i<p->exeNames.size();++i) {
                    SendMessageW(p->list,LB_ADDSTRING,0,reinterpret_cast<LPARAM>(p->exeNames[i].c_str()));
                    if(auto profile=a.profile()) if(!profile->apps.empty()&&appAllowed(profile->apps,narrow(p->exeNames[i]))) SendMessageW(p->list,LB_SETSEL,TRUE,static_cast<LPARAM>(i));
                }
                dialogButton(*p,DIALOG_OK,a.tr(L"Zastosuj",L"Apply"),270,429,132,38);dialogButton(*p,DIALOG_CANCEL,a.tr(L"Anuluj",L"Cancel"),414,429,132,38);
            } else {
                dialogButton(*p,DIALOG_AUTO,a.tr(L"Uruchamiaj z Windows",L"Start with Windows"),24,80,522,40);
                dialogButton(*p,DIALOG_TRAY,a.tr(L"Minimalizuj do zasobnika",L"Minimize to tray"),24,130,522,40);
                dialogButton(*p,DIALOG_PAUSE,a.tr(L"Wstrzymaj makra podczas edycji w tej aplikacji",L"Pause macros while editing in this app"),24,180,522,40);
                dialogButton(*p,DIALOG_FOLDER,a.tr(L"Folder ustawień",L"Settings folder"),24,244,250,36);
                dialogButton(*p,DIALOG_RESET,a.tr(L"Resetuj ustawienia",L"Reset settings"),286,244,260,36);
                dialogButton(*p,DIALOG_OK,a.tr(L"Zapisz",L"Save"),270,317,132,38);dialogButton(*p,DIALOG_CANCEL,a.tr(L"Anuluj",L"Cancel"),414,317,132,38);
            }
            return 0;
        }
        case WM_PAINT: {
            PAINTSTRUCT ps;HDC dc=BeginPaint(hwnd,&ps);RECT client;GetClientRect(hwnd,&client);FillRect(dc,&client,s.bgBrush);
            if(p->kind==Popup::CaptureOutput||p->kind==Popup::CaptureTrigger) {
                s.text(dc,a.tr(L"Naciśnij klawisz lub przycisk myszy",L"Press a key or mouse button"),24,28,522,42,TEXT,s.title,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
                s.text(dc,p->kind==Popup::CaptureTrigger?a.tr(L"Ten przycisk będzie uruchamiać makro.",L"This input will activate your macro."):a.tr(L"Makro będzie powtarzać ten przycisk.",L"The macro will repeat this input."),24,79,522,28,MUTED,s.body,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
                s.round(dc,24,121,522,46,9,CARD);s.text(dc,a.tr(L"Czekam na wejście…  ·  Esc anuluje  ·  F12 zarezerwowany",L"Listening…  ·  Esc cancels  ·  F12 is reserved"),35,125,500,36,ACCENT,s.body,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
            } else if(p->kind==Popup::Apps) {
                s.text(dc,a.tr(L"Wybierz aplikacje na pierwszym planie",L"Select foreground applications"),24,23,522,36,TEXT,s.title);
                s.text(dc,a.tr(L"Kliknij kilka nazw. Brak zaznaczenia = wszystkie aplikacje.",L"Click multiple names. No selection = all applications."),24,65,522,26,MUTED,s.tinyFont);
                s.text(dc,a.tr(L"Nieuruchomione EXE można wpisać ręcznie w profilu.",L"You can type names of other EXEs in the profile."),24,409,522,18,MUTED,s.tinyFont);
            } else {
                s.text(dc,a.tr(L"Ustawienia aplikacji",L"Application settings"),24,23,522,37,TEXT,s.title);
                s.text(dc,a.tr(L"Autostart otwiera aplikację w zasobniku; makra pozostają wyłączone.",L"Autostart opens in the tray; macros remain stopped."),24,287,522,24,MUTED,s.tinyFont);
            }
            EndPaint(hwnd,&ps);return 0;
        }
        case WM_ERASEBKGND:return 1;
        case WM_CTLCOLORLISTBOX:{HDC dc=reinterpret_cast<HDC>(w);SetTextColor(dc,TEXT);SetBkColor(dc,FIELD);return reinterpret_cast<LRESULT>(s.fieldBrush);}
        case WM_DRAWITEM: {
            auto& d=*reinterpret_cast<DRAWITEMSTRUCT*>(l);bool check=d.CtlID==DIALOG_AUTO||d.CtlID==DIALOG_TRAY||d.CtlID==DIALOG_PAUSE;
            bool on=d.CtlID==DIALOG_AUTO?p->autoStart:(d.CtlID==DIALOG_TRAY?p->tray:(d.CtlID==DIALOG_PAUSE?p->pause:false));
            s.button(d,on,d.CtlID==DIALOG_OK,d.CtlID==DIALOG_RESET,check);return TRUE;
        }
        case WM_CAPTURED: {
            int vk=static_cast<int>(w);
            if(vk==VK_ESCAPE){DestroyWindow(hwnd);return 0;}
            if(vk==VK_F12) {MessageBeep(MB_ICONWARNING);a.engine.capture(hwnd);return 0;}
            if(auto profile=a.profile()) {
                Key k{vk,static_cast<int>(l&0xffff),(l&0x10000)!=0};
                if(p->kind==Popup::CaptureTrigger) profile->trigger=k;else profile->output=k;
                a.engine.endCapture();a.saveDirect();a.loadFields();
                a.say(a.tr(L"Przypisano przycisk",L"Input assigned"));
            }
            DestroyWindow(hwnd);return 0;
        }
        case WM_COMMAND: {
            int id=LOWORD(w);
            if(id==DIALOG_CANCEL){DestroyWindow(hwnd);return 0;}
            if(id==DIALOG_AUTO)p->autoStart=!p->autoStart;
            if(id==DIALOG_TRAY)p->tray=!p->tray;
            if(id==DIALOG_PAUSE)p->pause=!p->pause;
            if(id==DIALOG_FOLDER) {try{auto folder=configDir();ShellExecuteW(hwnd,L"open",folder.c_str(),nullptr,nullptr,SW_SHOW);}catch(...){a.error(a.tr(L"Nie można otworzyć AppData.",L"Cannot open AppData."));}return 0;}
            if(id==DIALOG_RESET) {
                if(MessageBoxW(hwnd,a.tr(L"Usunąć profile i przywrócić ustawienia domyślne?",L"Remove profiles and restore default settings?"),L"Bakston Clicker",MB_YESNO|MB_ICONQUESTION)!=IDYES) return 0;
                bool en=a.settings.english;a.settings=Settings{};a.settings.english=en;a.settings.profiles.push_back(a.newProfile());a.selected=0;a.listScroll=0;
                setAutostart(false);a.saveDirect();a.loadFields();a.layout();DestroyWindow(hwnd);return 0;
            }
            if(id==DIALOG_OK) {
                if(p->kind==Popup::Options) {
                    if(p->autoStart!=a.settings.autostart&&!setAutostart(p->autoStart)) {a.error(a.tr(L"Nie udało się zmienić autostartu.",L"Could not change autostart."));return 0;}
                    a.settings.autostart=p->autoStart;a.settings.tray=p->tray;a.settings.pauseInEditor=p->pause;
                } else if(p->kind==Popup::Apps) {
                    std::string filter;for(std::size_t i=0;i<p->exeNames.size();++i) if(SendMessageW(p->list,LB_GETSEL,static_cast<WPARAM>(i),0)>0) {if(!filter.empty()) filter+="; ";filter+=narrow(p->exeNames[i]);}
                    if(auto profile=a.profile()) profile->apps=filter;
                }
                a.saveDirect();a.loadFields();DestroyWindow(hwnd);return 0;
            }
            InvalidateRect(GetDlgItem(hwnd,id),nullptr,FALSE);return 0;
        }
        case WM_KEYDOWN:if(w==VK_ESCAPE){DestroyWindow(hwnd);return 0;}break;
        case WM_CLOSE:DestroyWindow(hwnd);return 0;
        case WM_DESTROY:a.engine.endCapture();a.popup=nullptr;EnableWindow(a.window,TRUE);SetForegroundWindow(a.window);return 0;
        case WM_NCDESTROY:SetWindowLongPtrW(hwnd,GWLP_USERDATA,0);delete p;return DefWindowProcW(hwnd,msg,w,l);
    }
    return DefWindowProcW(hwnd,msg,w,l);
}
void App::openTester() {
    if(tester) {ShowWindow(tester,SW_RESTORE);SetForegroundWindow(tester);return;}
    auto t=new Tester;t->app=this;
    tester=centeredWindow(*this,TESTCLASS,tr(L"Bakston Clicker — Tester CPS",L"Bakston Clicker — CPS tester"),620,420,WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX|WS_CLIPCHILDREN,nullptr,t);
    if(!tester){delete t;return;}engine.setTestWindow(tester);ShowWindow(tester,SW_SHOW);SetForegroundWindow(tester);
}
LRESULT CALLBACK TesterProc(HWND hwnd,UINT msg,WPARAM w,LPARAM l) {
    auto t=reinterpret_cast<Tester*>(GetWindowLongPtrW(hwnd,GWLP_USERDATA));
    if(msg==WM_NCCREATE) {t=reinterpret_cast<Tester*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams);t->window=hwnd;SetWindowLongPtrW(hwnd,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(t));}
    if(!t)return DefWindowProcW(hwnd,msg,w,l);
    auto& a=*t->app;auto& s=a.skin;
    auto arrival=[&](){t->arrivals.push_back(GetTickCount64());t->dirty=true;};
    switch(msg) {
        case WM_CREATE:{darkTitle(hwnd);auto b=s.makeButton(hwnd,TEST_RESET,a.tr(L"Wyzeruj licznik",L"Reset counter"));positionChild(s,b,220,350,180,40);SetTimer(hwnd,1,100,nullptr);return 0;}
        case WM_PAINT: {
            PAINTSTRUCT ps;auto dc=BeginPaint(hwnd,&ps);RECT client;GetClientRect(hwnd,&client);FillRect(dc,&client,s.bgBrush);
            s.text(dc,a.tr(L"Tester wejścia",L"Input tester"),26,20,568,38,TEXT,s.title);
            s.text(dc,a.tr(L"Klikaj w tym oknie lub uruchom makro skrótem. F12 zatrzymuje makra.",L"Click here or activate a macro with its hotkey. F12 stops macros."),26,67,568,26,MUTED,s.tinyFont);
            s.round(dc,26,112,568,130,14,CARD);
            s.text(dc,std::to_wstring(t->total()),42,131,270,58,ACCENT,s.big,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
            s.text(dc,a.tr(L"odebranych naciśnięć",L"received actions"),42,198,270,27,MUTED,s.body,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
            s.text(dc,std::to_wstring(t->arrivals.size())+L" CPS",326,132,246,57,TEXT,s.big,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
            s.text(dc,a.tr(L"w ostatniej sekundzie",L"over the last second"),326,198,246,27,MUTED,s.body,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
            s.text(dc,L"LPM: "+std::to_wstring(t->left)+L"    PPM: "+std::to_wstring(t->right)+L"    MMB/X: "+std::to_wstring(t->middle+t->other),26,258,568,29,TEXT,s.body,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
            s.text(dc,a.tr(L"Klawiatura: ",L"Keyboard: ")+std::to_wstring(t->keyboard)+a.tr(L"    Ostatnio: ",L"    Last: ")+t->last,26,297,568,28,MUTED,s.body,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
            EndPaint(hwnd,&ps);return 0;
        }
        case WM_LBUTTONDOWN:++t->left;t->last=L"LPM";arrival();SetFocus(hwnd);return 0;
        case WM_RBUTTONDOWN:++t->right;t->last=L"PPM";arrival();SetFocus(hwnd);return 0;
        case WM_MBUTTONDOWN:++t->middle;t->last=L"MMB";arrival();SetFocus(hwnd);return 0;
        case WM_XBUTTONDOWN:++t->other;t->last=GET_XBUTTON_WPARAM(w)==XBUTTON1?L"Mouse X1":L"Mouse X2";arrival();return TRUE;
        case WM_KEYDOWN:case WM_SYSKEYDOWN:if(w!=VK_F12){++t->keyboard;t->last=keyName({static_cast<int>(w),static_cast<int>((l>>16)&0xff),(l&(1LL<<24))!=0},a.settings.english);arrival();}return 0;
        case WM_TIMER: {
            auto now=GetTickCount64();bool changed=false;
            while(!t->arrivals.empty()&&now-t->arrivals.front()>=1000){t->arrivals.pop_front();changed=true;}
            if(changed||t->dirty){t->dirty=false;t->peak=std::max(t->peak,static_cast<double>(t->arrivals.size()));InvalidateRect(hwnd,nullptr,FALSE);}
            return 0;
        }
        case WM_COMMAND:if(LOWORD(w)==TEST_RESET){t->left=t->right=t->middle=t->other=t->keyboard=0;t->arrivals.clear();t->last=L"—";t->dirty=false;SetFocus(hwnd);InvalidateRect(hwnd,nullptr,FALSE);}return 0;
        case WM_DRAWITEM:s.button(*reinterpret_cast<DRAWITEMSTRUCT*>(l),false,false,false,false);return TRUE;
        case WM_ERASEBKGND:return 1;
        case WM_CONTEXTMENU:return 0;
        case WM_CLOSE:DestroyWindow(hwnd);return 0;
        case WM_DESTROY:KillTimer(hwnd,1);a.tester=nullptr;a.engine.setTestWindow(nullptr);return 0;
        case WM_NCDESTROY:SetWindowLongPtrW(hwnd,GWLP_USERDATA,0);delete t;return DefWindowProcW(hwnd,msg,w,l);
    }
    return DefWindowProcW(hwnd,msg,w,l);
}
LRESULT CALLBACK MainProc(HWND hwnd,UINT msg,WPARAM w,LPARAM l) {
    auto a=reinterpret_cast<App*>(GetWindowLongPtrW(hwnd,GWLP_USERDATA));
    if(msg==WM_NCCREATE) {a=reinterpret_cast<App*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams);a->window=hwnd;SetWindowLongPtrW(hwnd,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(a));}
    if(!a)return DefWindowProcW(hwnd,msg,w,l);
    switch(msg) {
        case WM_CREATE:{darkTitle(hwnd);a->createControls();a->engineReady=a->engine.start(hwnd);a->engine.configure(a->settings);a->tray(true);a->layout();a->syncUiTimer();if(!a->engineReady)a->error(a->tr(L"Nie udało się uruchomić globalnej obsługi wejścia.",L"Could not start global input hooks."));return 0;}
        case WM_ENGINE_NOTIFY:a->engine.clearNotify();a->tick();return 0;
        case WM_SHOWWINDOW:a->windowVisible=(w!=FALSE);a->syncUiTimer();if(w)a->tick();break;
        case WM_SIZE:
            if(w==SIZE_MINIMIZED&&a->settings.tray&&a->hasTray) ShowWindow(hwnd,SW_HIDE);
            else if(w!=SIZE_MINIMIZED) a->layout();
            a->syncUiTimer();
            if(w!=SIZE_MINIMIZED) a->tick();
            return 0;
        case WM_GETMINMAXINFO:{auto m=reinterpret_cast<MINMAXINFO*>(l);m->ptMinTrackSize={a->skin.px(950),a->skin.px(470)};return 0;}
        case WM_DPICHANGED:{auto r=reinterpret_cast<RECT*>(l);a->skin.fonts(HIWORD(w)/96.0f);for(auto [id,h]:a->controls)SendMessageW(h,WM_SETFONT,reinterpret_cast<WPARAM>(a->skin.body),FALSE);SetWindowPos(hwnd,nullptr,r->left,r->top,r->right-r->left,r->bottom-r->top,SWP_NOZORDER|SWP_NOACTIVATE);a->layout();return 0;}
        case WM_PAINT:{PAINTSTRUCT ps;auto dc=BeginPaint(hwnd,&ps);a->paint(dc,ps.rcPaint);EndPaint(hwnd,&ps);return 0;}
        case WM_ERASEBKGND:return 1;
        case WM_CTLCOLOREDIT:case WM_CTLCOLORSTATIC:{auto dc=reinterpret_cast<HDC>(w);HWND ctl=reinterpret_cast<HWND>(l);SetTextColor(dc,ctl&&!IsWindowEnabled(ctl)?MUTED:TEXT);SetBkColor(dc,FIELD);return reinterpret_cast<LRESULT>(a->skin.fieldBrush);}
        case WM_DRAWITEM:a->drawButton(*reinterpret_cast<DRAWITEMSTRUCT*>(l));return TRUE;
        case WM_COMMAND:
            if(HIWORD(w)==EN_CHANGE&&!a->loading){a->onEditChange(LOWORD(w));return 0;}
            if(HIWORD(w)==BN_CLICKED){a->command(LOWORD(w));return 0;}break;
        case WM_TIMER:if(w==1)a->tick();if(w==2){KillTimer(hwnd,2);a->commit(false);}return 0;
        case WM_LBUTTONDOWN: {
            int x=a->skin.px(1)?static_cast<int>(GET_X_LPARAM(l)/a->skin.scale):0;
            int y=static_cast<int>(GET_Y_LPARAM(l)/a->skin.scale)+a->scroll;
            if(x>=24&&x<244&&y>=228&&y<618) {
                int index=(y-228)/65+a->listScroll;
                if(index<static_cast<int>(a->settings.profiles.size())&&a->commit(true)){a->selected=index;a->loadFields();a->layout();}
            }SetFocus(hwnd);return 0;
        }
        case WM_MOUSEWHEEL: {
            POINT point{GET_X_LPARAM(l),GET_Y_LPARAM(l)};ScreenToClient(hwnd,&point);int delta=GET_WHEEL_DELTA_WPARAM(w)/WHEEL_DELTA;
            if(point.x<a->skin.px(256)&&a->settings.profiles.size()>6){a->listScroll-=delta;a->markBgDirty();}
            else {a->scroll-=delta*42;a->layout();}return 0;
        }
        case WM_VSCROLL: {
            SCROLLINFO si{sizeof(si),SIF_ALL,0,0,0,0,0};GetScrollInfo(hwnd,SB_VERT,&si);
            switch(LOWORD(w)){case SB_LINEUP:a->scroll-=24;break;case SB_LINEDOWN:a->scroll+=24;break;case SB_PAGEUP:a->scroll-=static_cast<int>(si.nPage)-36;break;case SB_PAGEDOWN:a->scroll+=static_cast<int>(si.nPage)-36;break;case SB_THUMBTRACK:a->scroll=si.nTrackPos;break;}a->layout();return 0;
        }
        case WM_TRAY:if(LOWORD(l)==NIN_SELECT||LOWORD(l)==NIN_KEYSELECT||LOWORD(l)==WM_LBUTTONDBLCLK)a->show();if(LOWORD(l)==WM_CONTEXTMENU||LOWORD(l)==WM_RBUTTONUP)a->trayMenu();return 0;
        case WM_QUERYENDSESSION:a->engine.stopAll();a->commit(false);return TRUE;
        case WM_CLOSE:
            a->engine.stopAll();if(!a->commit(true))return 0;if(a->popup)DestroyWindow(a->popup);if(a->tester)DestroyWindow(a->tester);DestroyWindow(hwnd);return 0;
        case WM_DESTROY:if(a->uiTimerMs){KillTimer(hwnd,1);a->uiTimerMs=0;}a->tray(false);a->engine.shutdown();a->releaseBuffers();PostQuitMessage(0);return 0;
    }
    static UINT taskbarCreated=RegisterWindowMessageW(L"TaskbarCreated");if(msg==taskbarCreated){a->tray(true);return 0;}
    return DefWindowProcW(hwnd,msg,w,l);
}
static void dpiAwareness() {
    auto user=GetModuleHandleW(L"user32.dll");using Fn=BOOL(WINAPI*)(HANDLE);
    auto fn=functionAddress<Fn>(user,"SetProcessDpiAwarenessContext");
    if(fn) fn(reinterpret_cast<HANDLE>(-4));else SetProcessDPIAware();
}
int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,LPWSTR commandLine,int show) {
    dpiAwareness();INITCOMMONCONTROLSEX controls{sizeof(controls),ICC_STANDARD_CLASSES|ICC_WIN95_CLASSES};InitCommonControlsEx(&controls);CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    Gdiplus::GdiplusStartupInput startup;ULONG_PTR graphics=0;if(Gdiplus::GdiplusStartup(&graphics,&startup,nullptr)!=Gdiplus::Ok)return 1;
    std::wstring args=commandLine?commandLine:L"";
    if(args.find(L"--self-test")!=std::wstring::npos) {
        int result=runSelfTest(L"bakston-self-test.txt");Gdiplus::GdiplusShutdown(graphics);CoUninitialize();return result;
    }
    HANDLE single=CreateMutexW(nullptr,TRUE,L"Local\\PulseClicker-1.0");
    if(single&&GetLastError()==ERROR_ALREADY_EXISTS) {
        if(auto previous=FindWindowW(APPCLASS,nullptr)){ShowWindow(previous,SW_RESTORE);SetForegroundWindow(previous);}CloseHandle(single);Gdiplus::GdiplusShutdown(graphics);CoUninitialize();return 0;
    }
    int code=0;
    {
        App app;app.load();HDC screen=GetDC(nullptr);app.skin.fonts(GetDeviceCaps(screen,LOGPIXELSX)/96.0f);ReleaseDC(nullptr,screen);
        app.icon=LoadIconW(instance,MAKEINTRESOURCEW(101));if(!app.icon)app.icon=LoadIconW(nullptr,IDI_APPLICATION);
        WNDCLASSEXW cls{};cls.cbSize=sizeof(cls);cls.style=CS_HREDRAW|CS_VREDRAW;cls.lpfnWndProc=MainProc;cls.hInstance=instance;cls.hCursor=LoadCursorW(nullptr,IDC_ARROW);cls.hIcon=app.icon;cls.hIconSm=app.icon;cls.lpszClassName=APPCLASS;RegisterClassExW(&cls);
        cls.lpfnWndProc=PopupProc;cls.lpszClassName=DIALOGCLASS;RegisterClassExW(&cls);cls.lpfnWndProc=TesterProc;cls.lpszClassName=TESTCLASS;RegisterClassExW(&cls);
        RECT work;SystemParametersInfoW(SPI_GETWORKAREA,0,&work,0);DWORD style=WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN|WS_VSCROLL;
        RECT size{0,0,app.skin.px(1056),app.skin.px(DESIGN_H)};AdjustWindowRectEx(&size,style,FALSE,0);
        int ww=std::min(size.right-size.left,work.right-work.left-24),hh=std::min(size.bottom-size.top,work.bottom-work.top-28);
        auto hwnd=CreateWindowExW(0,APPCLASS,L"Bakston Clicker",style,work.left+(work.right-work.left-ww)/2,work.top+(work.bottom-work.top-hh)/2,ww,hh,nullptr,nullptr,instance,&app);
        if(!hwnd) code=1;
        else {
            ShowWindow(hwnd,args.find(L"--tray")!=std::wstring::npos?SW_HIDE:show);UpdateWindow(hwnd);
            MSG message{};while(GetMessageW(&message,nullptr,0,0)>0) {
                HWND dialog=app.popup?app.popup:app.window;
                if(app.tester&&(message.hwnd==app.tester||IsChild(app.tester,message.hwnd))) {TranslateMessage(&message);DispatchMessageW(&message);}
                else if(!IsDialogMessageW(dialog,&message)){TranslateMessage(&message);DispatchMessageW(&message);}
            }code=static_cast<int>(message.wParam);
        }
    }
    if(single){ReleaseMutex(single);CloseHandle(single);}Gdiplus::GdiplusShutdown(graphics);CoUninitialize();return code;
}

#include "selftest.hpp"
