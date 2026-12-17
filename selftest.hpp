#pragma once
// Integration tests use a real Win32 receiver and the same production Engine.
namespace pulse_test {
struct Receiver {
    std::array<unsigned,256> downs{},ups{};
    unsigned left=0,right=0,leftUp=0,rightUp=0;
};
inline LRESULT CALLBACK receiver(HWND hwnd,UINT msg,WPARAM w,LPARAM l) {
    auto p=reinterpret_cast<Receiver*>(GetWindowLongPtrW(hwnd,GWLP_USERDATA));
    if(msg==WM_NCCREATE) {p=reinterpret_cast<Receiver*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams);SetWindowLongPtrW(hwnd,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(p));}
    if(p) {
        if((msg==WM_KEYDOWN||msg==WM_SYSKEYDOWN)&&w<256){++p->downs[w];return 0;}
        if((msg==WM_KEYUP||msg==WM_SYSKEYUP)&&w<256){++p->ups[w];return 0;}
        if(msg==WM_LBUTTONDOWN){++p->left;return 0;}if(msg==WM_LBUTTONUP){++p->leftUp;return 0;}
        if(msg==WM_RBUTTONDOWN){++p->right;return 0;}if(msg==WM_RBUTTONUP){++p->rightUp;return 0;}
    }
    return DefWindowProcW(hwnd,msg,w,l);
}
inline void pump(unsigned ms) {
    auto end=GetTickCount64()+ms;
    do {MSG m;while(PeekMessageW(&m,nullptr,0,0,PM_REMOVE)){TranslateMessage(&m);DispatchMessageW(&m);}Sleep(1);}while(GetTickCount64()<end);
}
}
int runSelfTest(const std::wstring& reportPath) {
    using namespace pulse_test;
    std::ostringstream report;int failures=0;
    auto check=[&](bool ok,const char* name){report<<(ok?"PASS ":"FAIL ")<<name<<'\n';if(!ok)++failures;};
    Receiver counts;
    WNDCLASSW c{};c.lpfnWndProc=receiver;c.hInstance=GetModuleHandleW(nullptr);c.lpszClassName=L"BakstonClicker.SelfTest";c.hCursor=LoadCursorW(nullptr,IDC_ARROW);RegisterClassW(&c);
    auto target=CreateWindowExW(0,c.lpszClassName,L"Bakston Clicker input integration test",WS_OVERLAPPEDWINDOW|WS_VISIBLE,100,100,600,420,nullptr,nullptr,c.hInstance,&counts);
    SetForegroundWindow(target);SetFocus(target);POINT point{230,120};ClientToScreen(target,&point);SetCursorPos(point.x,point.y);pump(200);
    Engine engine;bool initialized=engine.start(nullptr);check(initialized,"engine/hook initialization");
    if(initialized) {
        Settings settings;settings.pauseInEditor=false;Profile p;p.id="test";p.name="Test";p.output={'A',0,false};p.trigger={VK_F6,0,false};p.consume=true;p.cps=20;
        auto setup=[&](){engine.stopAll();pump(30);counts=Receiver{};settings.profiles={p};engine.configure(settings);SetForegroundWindow(target);SetFocus(target);};
        setup();engine.testPhysical(VK_F6,true);engine.testPhysical(VK_F6,false);pump(1200);engine.stopAll();pump(100);
        check(counts.downs['A']>=20&&counts.downs['A']<=27,"20 CPS keyboard transport (1.2 seconds)");
        check(counts.downs['A']==counts.ups['A'],"every keyboard press has a release");
        unsigned stopped=counts.downs['A'];pump(250);check(counts.downs['A']==stopped,"Stop all stops output");
        p.clickLimit=7;setup();engine.toggleManual(p.id);pump(700);check(counts.downs['A']==7,"exact seven-action limit");
        p.intervalMode=true;p.intervalMs=250;p.clickLimit=4;setup();engine.toggleManual(p.id);
        pump(130);check(counts.downs['A']==1,"250 ms interval suppresses a second early action");
        pump(750);check(counts.downs['A']==4&&counts.ups['A']==4,"250 ms interval and exact action limit");p.intervalMode=false;
        p.clickLimit=0;p.delay=.3;setup();engine.toggleManual(p.id);pump(180);check(counts.downs['A']==0,"initial delay suppresses early output");pump(240);check(counts.downs['A']>=2,"delayed profile starts");
        p.delay=0;p.hold=true;setup();engine.testPhysical(VK_F6,true);pump(300);engine.testPhysical(VK_F6,false);pump(70);unsigned held=counts.downs['A'];pump(200);check(held>=4&&counts.downs['A']==held,"hold mode stops on physical release");
        p.clickLimit=3;setup();engine.testPhysical(VK_F6,true);pump(600);check(counts.downs['A']==3,"hold does not restart at its click limit");engine.testPhysical(VK_F6,false);pump(50);engine.testPhysical(VK_F6,true);pump(250);check(counts.downs['A']==6,"hold re-arms only after release and press");engine.testPhysical(VK_F6,false);
        p.hold=false;p.clickLimit=0;p.duty=80;p.cps=5;setup();engine.toggleManual(p.id);pump(40);engine.stopAll();pump(200);check(counts.downs['A']>0&&counts.downs['A']==counts.ups['A'],"stopping a long press releases the key");
        p.duty=0;p.cps=20;p.apps="definitely-not-the-receiver.exe";setup();engine.toggleManual(p.id);pump(300);check(counts.downs['A']==0,"foreground application filter pauses unmatched app");
        p.apps.clear();p.output={VK_LBUTTON,0,false};p.fixed=true;p.x=point.x;p.y=point.y;p.clickLimit=5;setup();engine.toggleManual(p.id);pump(500);check(counts.left==5&&counts.leftUp==5,"fixed-position left mouse transport");
        p.output={VK_RBUTTON,0,false};setup();engine.toggleManual(p.id);pump(500);check(counts.right==5&&counts.rightUp==5,"right mouse transport");
        p.output={'A',0,false};p.fixed=false;p.clickLimit=0;setup();Profile second=p;second.id="second";second.output={'S',0,false};second.trigger={VK_F7,0,false};second.cps=10;settings.profiles={p,second};engine.configure(settings);engine.toggleManual(p.id);engine.toggleManual(second.id);pump(600);engine.stopAll();pump(100);check(counts.downs['A']>=9&&counts.downs['S']>=5,"two profiles run simultaneously");
        setup();second.trigger={'A',0,false};settings.profiles={p,second};engine.configure(settings);engine.toggleManual(p.id);pump(400);check(counts.downs['A']>=5&&counts.downs['S']==0,"injected output never activates another profile");
        engine.testPhysical(VK_F12,true);engine.testPhysical(VK_F12,false);pump(100);unsigned before=counts.downs['A'];pump(200);check(counts.downs['A']==before,"F12 emergency stop");
        p.unlimited=true;p.clickLimit=100;p.duty=0;setup();engine.toggleManual(p.id);pump(250);check(counts.downs['A']==100&&counts.ups['A']==100,"unlimited batching respects exact limit");
        p.unlimited=false;p.clickLimit=0;p.duration=.25;setup();engine.toggleManual(p.id);pump(600);check(counts.downs['A']>=3&&counts.downs['A']<=6,"duration limit stops profile");
        engine.shutdown();
    }
    DestroyWindow(target);report<<"\nFailures: "<<failures<<'\n';try{writeFile(reportPath,report.str());}catch(...){return 2;}return failures?1:0;
}
