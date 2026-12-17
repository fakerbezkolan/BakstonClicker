#pragma once
#ifndef UNICODE
#define UNICODE
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <atomic>
#include <array>
#include <mutex>
#include <random>
#include <thread>
#include "platform.hpp"
#include "core.hpp"

namespace pulse {
constexpr UINT WM_CAPTURED = WM_APP+21;
constexpr UINT WM_ENGINE_NOTIFY = WM_APP+22;
constexpr UINT WM_SYNC_HOOKS = WM_APP+23;
constexpr ULONG_PTR InputTag = 0x50554c5345434c4bULL;
struct Snapshot {
    std::string id;
    bool active=false, paused=false, held=false;
    std::uint64_t total=0, session=0, errors=0;
    double actualCps=0;
};
class Engine {
    struct Run {
        Profile p;
        Activation activation;
        INPUT downInput{}, upInput{};
        std::vector<std::string> appsList;
        unsigned seen=0;
        bool previousActive=false, pressed=false, manual=false, paused=false;
        std::int64_t next=0, release=0, begin=0, statsAt=0;
        std::uint64_t total=0, session=0, errors=0, statsTotal=0;
        double actualCps=0;
    };
    struct Physical {
        std::atomic<bool> down{false}, block{false}, watched{false};
        std::atomic<unsigned> rises{0};
        bool consumed=false; // Only touched by the hooks thread.
    };
    std::array<Physical,256> keys;
    std::mutex mutex;
    std::vector<Run> runs;
    HANDLE wake=nullptr,timer=nullptr,hookReady=nullptr;
    bool highResolutionTimer=false;
    std::thread worker,hooks;
    std::atomic<bool> quit{false}, editorPause{true}, inputEnabled{true};
    std::atomic<bool> wantMouseHook{false}, hasMouseTrigger{false}, fgHookActive{false}, notifyQueued{false};
    std::atomic<unsigned> stopVersion{0};
    std::atomic<int> activeCount{0};
    std::atomic<std::uint64_t> stateSeq{1};
    std::atomic<DWORD> hookThreadId{0};
    std::atomic<HWND> mainWindow{nullptr}, captureWindow{nullptr}, testWindow{nullptr};
    std::atomic<ULONGLONG> captureAfter{0};
    bool hookSuccess=false;
    std::int64_t frequency=1;
    std::mt19937_64 random{std::random_device{}()};
    inline static Engine* instance=nullptr;

    std::int64_t now() const {LARGE_INTEGER q;QueryPerformanceCounter(&q);return q.QuadPart;}
    bool inEditor(HWND f) const {
        if(!editorPause.load(std::memory_order_relaxed)) return false;
        if(!f||f==testWindow.load(std::memory_order_relaxed)) return false;
        auto m=mainWindow.load(std::memory_order_relaxed);
        return m && (f==m || GetAncestor(f,GA_ROOTOWNER)==m);
    }
    void notifyUi() {
        HWND m=mainWindow.load(std::memory_order_acquire);
        if(m && !notifyQueued.exchange(true,std::memory_order_acq_rel)) {
            PostMessageW(m,WM_ENGINE_NOTIFY,0,0);
        }
    }
    void syncMouseHook(bool forceOn=false) {
        bool need=forceOn || captureWindow.load(std::memory_order_acquire)!=nullptr || hasMouseTrigger.load(std::memory_order_acquire);
        bool prev=wantMouseHook.exchange(need,std::memory_order_acq_rel);
        if(prev!=need) {
            DWORD tid=hookThreadId.load(std::memory_order_acquire);
            if(tid) PostThreadMessageW(tid,WM_SYNC_HOOKS,0,0);
        }
    }
    bool physical(int vk,int scan,bool extended,bool down) {
        if(vk<=0||vk>=256) return false;
        auto& k=keys[vk];
        bool old=k.down.exchange(down,std::memory_order_relaxed);
        if(down&&!old) k.rises.fetch_add(1,std::memory_order_relaxed);
        auto cap=captureWindow.load(std::memory_order_acquire);
        if(cap) {
            SetEvent(wake);
            if(vk==VK_LBUTTON||vk==VK_RBUTTON||vk==VK_MBUTTON||vk==VK_XBUTTON1||vk==VK_XBUTTON2) {
                POINT pt;GetCursorPos(&pt);POINT client=pt;ScreenToClient(cap,&client);
                auto at=WindowFromPoint(pt);
                if(client.y<0 || (at&&GetPropW(at,L"PulseCancel"))) {k.consumed=false;return false;}
            }
            if(down&&!old&&GetTickCount64()>=captureAfter.load(std::memory_order_acquire)) {
                captureAfter.store(~ULONGLONG(0),std::memory_order_release);
                PostMessageW(cap,WM_CAPTURED,static_cast<WPARAM>(vk),static_cast<LPARAM>((scan&0xffff)|(extended?0x10000:0)));
            }
            k.consumed=down;
            return true;
        }
        if(vk==VK_F12) {
            if(down&&!old) {
                stopVersion.fetch_add(1,std::memory_order_release);
                SetEvent(wake);
            }
            return true;
        }
        // Only wake the worker on real state edges of watched trigger keys.
        if(down!=old && k.watched.load(std::memory_order_relaxed)) {
            SetEvent(wake);
        }
        if(down) {
            if(!old) k.consumed=inputEnabled.load(std::memory_order_relaxed)&&k.block.load(std::memory_order_relaxed)&&!inEditor(GetForegroundWindow());
            return k.consumed;
        }
        bool consume=k.consumed;k.consumed=false;return consume;
    }
    static LRESULT CALLBACK keyboardHook(int n,WPARAM w,LPARAM l) {
        if(n==HC_ACTION && instance) {
            auto* k=reinterpret_cast<KBDLLHOOKSTRUCT*>(l);
            if(!(k->flags&LLKHF_INJECTED)) {
                bool d=w==WM_KEYDOWN||w==WM_SYSKEYDOWN;
                bool u=w==WM_KEYUP||w==WM_SYSKEYUP;
                if((d||u)&&instance->physical(static_cast<int>(k->vkCode),static_cast<int>(k->scanCode),(k->flags&LLKHF_EXTENDED)!=0,d)) return 1;
            }
        }
        return CallNextHookEx(nullptr,n,w,l);
    }
    static LRESULT CALLBACK mouseHook(int n,WPARAM w,LPARAM l) {
        // Skip high-frequency pointer motion (1000-8000 Hz) immediately.
        if(w==WM_MOUSEMOVE) return CallNextHookEx(nullptr,n,w,l);
        if(n==HC_ACTION && instance) {
            auto* m=reinterpret_cast<MSLLHOOKSTRUCT*>(l);
            if(!(m->flags&LLMHF_INJECTED)) {
                int vk=0;bool down=false;
                switch(w) {
                    case WM_LBUTTONDOWN:vk=VK_LBUTTON;down=true;break;case WM_LBUTTONUP:vk=VK_LBUTTON;break;
                    case WM_RBUTTONDOWN:vk=VK_RBUTTON;down=true;break;case WM_RBUTTONUP:vk=VK_RBUTTON;break;
                    case WM_MBUTTONDOWN:vk=VK_MBUTTON;down=true;break;case WM_MBUTTONUP:vk=VK_MBUTTON;break;
                    case WM_XBUTTONDOWN:vk=HIWORD(m->mouseData)==XBUTTON1?VK_XBUTTON1:VK_XBUTTON2;down=true;break;
                    case WM_XBUTTONUP:vk=HIWORD(m->mouseData)==XBUTTON1?VK_XBUTTON1:VK_XBUTTON2;break;
                }
                if(vk && instance->physical(vk,0,false,down)) return 1;
            }
        }
        return CallNextHookEx(nullptr,n,w,l);
    }
    static void CALLBACK foregroundEvent(HWINEVENTHOOK,DWORD,HWND,LONG,LONG,DWORD,DWORD) {
        if(instance && instance->activeCount.load(std::memory_order_relaxed)>0) {
            SetEvent(instance->wake);
        }
    }
    void hookLoop() {
        hookThreadId.store(GetCurrentThreadId(),std::memory_order_release);
        MSG msg;PeekMessageW(&msg,nullptr,0,0,PM_NOREMOVE);
        auto k=SetWindowsHookExW(WH_KEYBOARD_LL,keyboardHook,GetModuleHandleW(nullptr),0);
        HHOOK m=nullptr;
        auto syncMouse=[&]() {
            bool need=wantMouseHook.load(std::memory_order_acquire);
            if(need && !m) {
                m=SetWindowsHookExW(WH_MOUSE_LL,mouseHook,GetModuleHandleW(nullptr),0);
            } else if(!need && m) {
                UnhookWindowsHookEx(m);m=nullptr;
                for(int vk:{VK_LBUTTON,VK_RBUTTON,VK_MBUTTON,VK_XBUTTON1,VK_XBUTTON2}) keys[vk].consumed=false;
            }
        };
        syncMouse();
        auto fg=SetWinEventHook(EVENT_SYSTEM_FOREGROUND,EVENT_SYSTEM_FOREGROUND,nullptr,foregroundEvent,0,0,WINEVENT_OUTOFCONTEXT);
        fgHookActive.store(fg!=nullptr,std::memory_order_release);
        hookSuccess=(k!=nullptr);
        SetEvent(hookReady);
        while(GetMessageW(&msg,nullptr,0,0)>0) {
            if(msg.message==WM_SYNC_HOOKS) {syncMouse();continue;}
            TranslateMessage(&msg);DispatchMessageW(&msg);
        }
        if(fg) UnhookWinEvent(fg);
        if(m) UnhookWindowsHookEx(m);
        if(k) UnhookWindowsHookEx(k);
    }
    static INPUT input(const Key& k,bool up) {
        INPUT i{};
        if(k.mouse()) {
            i.type=INPUT_MOUSE;i.mi.dwExtraInfo=InputTag;
            switch(k.vk) {
                case VK_LBUTTON:i.mi.dwFlags=up?MOUSEEVENTF_LEFTUP:MOUSEEVENTF_LEFTDOWN;break;
                case VK_RBUTTON:i.mi.dwFlags=up?MOUSEEVENTF_RIGHTUP:MOUSEEVENTF_RIGHTDOWN;break;
                case VK_MBUTTON:i.mi.dwFlags=up?MOUSEEVENTF_MIDDLEUP:MOUSEEVENTF_MIDDLEDOWN;break;
                case VK_XBUTTON1:case VK_XBUTTON2:
                    i.mi.dwFlags=up?MOUSEEVENTF_XUP:MOUSEEVENTF_XDOWN;i.mi.mouseData=k.vk==VK_XBUTTON1?XBUTTON1:XBUTTON2;break;
            }
        } else {
            i.type=INPUT_KEYBOARD;i.ki.dwExtraInfo=InputTag;
            unsigned scan=static_cast<unsigned>(k.scan);bool ext=k.extended;
            if(!scan) {auto m=MapVirtualKeyW(static_cast<UINT>(k.vk),MAPVK_VK_TO_VSC_EX);scan=m&0xff;ext=(m&0xff00)!=0;}
            if(scan) {i.ki.wScan=static_cast<WORD>(scan);i.ki.dwFlags=KEYEVENTF_SCANCODE|(ext?KEYEVENTF_EXTENDEDKEY:0);}
            else i.ki.wVk=static_cast<WORD>(k.vk);
            if(up) i.ki.dwFlags|=KEYEVENTF_KEYUP;
        }
        return i;
    }
    static bool sendRaw(const INPUT& i) {
        INPUT copy=i;return SendInput(1,&copy,sizeof(INPUT))==1;
    }
    static INPUT moveInput(const Profile& p,int x,int y,int w,int h) {
        INPUT i{};i.type=INPUT_MOUSE;i.mi.dwFlags=MOUSEEVENTF_MOVE|MOUSEEVENTF_ABSOLUTE|MOUSEEVENTF_VIRTUALDESK;
        i.mi.dx=static_cast<LONG>((static_cast<std::int64_t>(std::clamp(p.x-x,0,w-1))*65535)/std::max(1,w-1));
        i.mi.dy=static_cast<LONG>((static_cast<std::int64_t>(std::clamp(p.y-y,0,h-1))*65535)/std::max(1,h-1));
        i.mi.dwExtraInfo=InputTag;return i;
    }
    void release(Run& r) {
        if(r.pressed) {sendRaw(r.upInput);r.pressed=false;}
    }
    void stopRun(Run& r) {
        release(r);r.activation.down=keys[r.p.trigger.vk].down.load(std::memory_order_relaxed);r.activation.stop(r.p.hold);
        r.seen=keys[r.p.trigger.vk].rises.load(std::memory_order_relaxed);r.manual=false;r.previousActive=false;r.actualCps=0;r.paused=false;
    }
    void updateWatched() {
        for(auto& k:keys) {
            k.block.store(false,std::memory_order_relaxed);
            k.watched.store(false,std::memory_order_relaxed);
        }
        bool mouseNeeded=false;
        for(auto& r:runs) {
            if(!r.p.enabled) continue;
            keys[r.p.trigger.vk].watched.store(true,std::memory_order_relaxed);
            if(r.p.consume) keys[r.p.trigger.vk].block.store(true,std::memory_order_relaxed);
            if(r.p.trigger.mouse()) mouseNeeded=true;
        }
        hasMouseTrigger.store(mouseNeeded,std::memory_order_release);
        syncMouseHook();
    }
    static std::string foregroundExe(HWND window) {
        if(!window) return {};
        DWORD pid=0;GetWindowThreadProcessId(window,&pid);
        if(!pid) return {};
        auto h=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);if(!h) return {};
        wchar_t stackPath[1024];DWORD size=1024;
        std::wstring storage;
        const wchar_t* ptr=stackPath;
        bool ok=QueryFullProcessImageNameW(h,0,stackPath,&size)!=FALSE;
        if(!ok && GetLastError()==ERROR_INSUFFICIENT_BUFFER) {
            storage.resize(32768);size=32768;
            ok=QueryFullProcessImageNameW(h,0,storage.data(),&size)!=FALSE;
            ptr=storage.data();
        }
        CloseHandle(h);if(!ok) return {};
        std::wstring name(ptr,size);auto slash=name.find_last_of(L"\\/");if(slash!=std::wstring::npos) name=name.substr(slash+1);
        int bytes=WideCharToMultiByte(CP_UTF8,0,name.c_str(),static_cast<int>(name.size()),nullptr,0,nullptr,nullptr);
        if(bytes<=0) return {};
        std::string out(static_cast<std::size_t>(bytes),0);
        WideCharToMultiByte(CP_UTF8,0,name.c_str(),static_cast<int>(name.size()),out.data(),bytes,nullptr,nullptr);
        return out;
    }
    void loop() {
        unsigned stopSeen=stopVersion.load(std::memory_order_acquire);
        HWND previousWindow=nullptr, lastTestWindow=nullptr;
        std::string lowerExe;bool exeValid=false, cachedInEditor=false, lastEditorPause=true;
        int screenX=0,screenY=0,screenW=1,screenH=1;std::int64_t metricsAt=0;
        auto refreshMetrics=[&](std::int64_t t) {
            if(t>=metricsAt) {
                screenX=GetSystemMetrics(SM_XVIRTUALSCREEN);screenY=GetSystemMetrics(SM_YVIRTUALSCREEN);
                screenW=std::max(1,GetSystemMetrics(SM_CXVIRTUALSCREEN));screenH=std::max(1,GetSystemMetrics(SM_CYVIRTUALSCREEN));
                metricsAt=t+frequency*2;
            }
        };
        bool resolution=false;
        using TimePeriod = MMRESULT(WINAPI*)(UINT);
        HMODULE multimedia=LoadLibraryW(L"winmm.dll");
        auto beginPeriod=multimedia?functionAddress<TimePeriod>(multimedia,"timeBeginPeriod"):nullptr;
        auto endPeriod=multimedia?functionAddress<TimePeriod>(multimedia,"timeEndPeriod"):nullptr;
        while(!quit.load(std::memory_order_acquire)) {
            bool runnable=false, hasDeadline=false, stateChanged=false, statsChanged=false;
            int liveActive=0;
            std::int64_t deadline=0;
            auto minDeadline=[&](std::int64_t d) {
                if(!hasDeadline || d<deadline) {deadline=d;hasDeadline=true;}
            };
            {
                std::lock_guard<std::mutex> guard(mutex);
                auto t=now();
                unsigned curStop=stopVersion.load(std::memory_order_acquire);
                if(stopSeen!=curStop) {
                    for(auto& r:runs) {
                        if(r.previousActive||r.manual||r.activation.active) stateChanged=true;
                        stopRun(r);
                    }
                    stopSeen=curStop;
                }
                bool anyRequested=false;
                for(auto& r:runs) {
                    const auto rises=keys[r.p.trigger.vk].rises.load(std::memory_order_relaxed);
                    const auto down=keys[r.p.trigger.vk].down.load(std::memory_order_relaxed);
                    if(r.p.enabled) {
                        if(r.p.hold) {
                            if(down!=r.activation.down) {r.activation.edge(down,true);r.manual=false;}
                        } else if(rises!=r.seen) {
                            if((rises-r.seen)&1) {r.activation.active=!r.activation.active;r.manual=false;}
                            r.activation.down=down;
                        }
                    } else {r.activation.active=false;r.manual=false;}
                    r.seen=rises;
                    bool active=r.activation.active||r.manual;
                    if(!active) {
                        if(r.previousActive||r.paused||r.pressed) stateChanged=true;
                        release(r);r.previousActive=false;r.actualCps=0;r.paused=false;
                    } else {
                        anyRequested=true;
                    }
                }
                if(anyRequested) {
                    HWND foreground=GetForegroundWindow();
                    HWND curTest=testWindow.load(std::memory_order_relaxed);
                    bool curEdPause=editorPause.load(std::memory_order_relaxed);
                    if(foreground!=previousWindow || curTest!=lastTestWindow || curEdPause!=lastEditorPause) {
                        if(foreground!=previousWindow) exeValid=false;
                        previousWindow=foreground;lastTestWindow=curTest;lastEditorPause=curEdPause;
                        cachedInEditor=inEditor(foreground);
                    }
                    bool pause=captureWindow.load(std::memory_order_relaxed)!=nullptr||cachedInEditor||!inputEnabled.load(std::memory_order_relaxed);
                    for(auto& r:runs) {
                        bool active=r.activation.active||r.manual;
                        if(!active) continue;
                        if(!r.previousActive) {
                            r.begin=t;r.next=t+static_cast<std::int64_t>(r.p.delay*frequency);r.session=0;
                            r.statsAt=t;r.statsTotal=r.total;r.actualCps=0;r.previousActive=true;stateChanged=true;
                        }
                        if(r.p.duration>0) {
                            std::int64_t endAt=r.begin+static_cast<std::int64_t>(r.p.duration*frequency);
                            if(t>=endAt) {stopRun(r);stateChanged=true;continue;}
                            minDeadline(endAt);
                        }
                        if(r.p.clickLimit&&r.session>=r.p.clickLimit) {
                            if(!r.pressed) {stopRun(r);stateChanged=true;continue;}
                        }
                        bool appOk=true;
                        if(!pause && !r.appsList.empty()) {
                            if(!exeValid) {lowerExe=lower(foregroundExe(foreground));exeValid=true;}
                            appOk=appAllowedParsed(r.appsList,lowerExe);
                        }
                        bool blocked=pause||!appOk;
                        if(blocked!=r.paused) {r.paused=blocked;stateChanged=true;}
                        if(blocked) {
                            release(r);r.next=std::max(r.next,t);
                            if(r.actualCps!=0) {r.actualCps=0;statsChanged=true;}
                            ++liveActive;
                            continue;
                        }
                        runnable=true;
                        if(r.pressed) {
                            if(t>=r.release) {
                                release(r);
                                if(r.p.clickLimit&&r.session>=r.p.clickLimit) {stopRun(r);stateChanged=true;continue;}
                            } else {
                                minDeadline(r.release);
                            }
                        }
                        if(!r.pressed&&t>=r.next&&(!r.p.clickLimit||r.session<r.p.clickLimit)) {
                            bool occupied=false;
                            for(auto& other:runs) if(&other!=&r&&other.pressed&&other.p.output==r.p.output) {occupied=true;minDeadline(other.release);break;}
                            if(occupied) {++liveActive;continue;}
                            double randVal=(r.p.random&&!r.p.unlimited)?std::generate_canonical<double,53>(random):0.5;
                            auto period=intervalSeconds(r.p,randVal);
                            bool ok=true;
                            if(r.p.duty<=0) {
                                if(r.p.fixed&&r.p.output.mouse()&&!r.p.unlimited) {
                                    refreshMetrics(t);
                                    INPUT ins[3]={moveInput(r.p,screenX,screenY,screenW,screenH),r.downInput,r.upInput};
                                    UINT sent=SendInput(3,ins,sizeof(INPUT));
                                    ok=(sent==3);
                                    if(sent==3) {++r.total;++r.session;}
                                    else if(sent==2) {sendRaw(r.upInput);++r.total;++r.session;++r.errors;stateChanged=true;}
                                    else {++r.errors;stateChanged=true;}
                                } else {
                                    if(r.p.fixed&&r.p.output.mouse()) {
                                        refreshMetrics(t);
                                        ok=sendRaw(moveInput(r.p,screenX,screenY,screenW,screenH));
                                    }
                                    unsigned batch=r.p.unlimited?32:1;
                                    if(r.p.clickLimit) batch=static_cast<unsigned>(std::min<std::uint64_t>(batch,r.p.clickLimit-r.session));
                                    UINT sent=0;
                                    if(ok) {
                                        if(batch==1) {
                                            INPUT pair[2]={r.downInput,r.upInput};
                                            sent=SendInput(2,pair,sizeof(INPUT));
                                        } else {
                                            INPUT ins[64];
                                            for(unsigned n=0;n<batch;++n) {ins[n*2]=r.downInput;ins[n*2+1]=r.upInput;}
                                            sent=SendInput(batch*2,ins,sizeof(INPUT));
                                        }
                                    }
                                    r.total+=sent/2;r.session+=sent/2;ok=(sent==batch*2);
                                    if(sent&1) sendRaw(r.upInput);
                                    if(!ok) {++r.errors;stateChanged=true;}
                                }
                            } else {
                                if(r.p.fixed&&r.p.output.mouse()) {
                                    refreshMetrics(t);
                                    ok=sendRaw(moveInput(r.p,screenX,screenY,screenW,screenH));
                                }
                                ok=ok&&sendRaw(r.downInput);
                                if(ok) {
                                    r.pressed=true;
                                    r.release=t+std::max<std::int64_t>(1,static_cast<std::int64_t>(period*r.p.duty/100*frequency));
                                    ++r.total;++r.session;
                                } else {
                                    ++r.errors;stateChanged=true;
                                }
                            }
                            if(!ok) {stopRun(r);stateChanged=true;continue;}
                            if(!r.pressed&&r.p.clickLimit&&r.session>=r.p.clickLimit) {stopRun(r);stateChanged=true;continue;}
                            // No catch-up bursts after delays/focus switches.
                            r.next=r.p.unlimited&&r.p.duty<=0?t:std::max(r.next+static_cast<std::int64_t>(period*frequency),t+static_cast<std::int64_t>(period*frequency));
                        }
                        minDeadline(r.pressed?r.release:r.next);
                        if(t-r.statsAt>=frequency/2) {
                            double nextCps=static_cast<double>(r.total-r.statsTotal)*frequency/static_cast<double>(t-r.statsAt);
                            if(std::llround(nextCps*10.0)!=std::llround(r.actualCps*10.0)) statsChanged=true;
                            r.actualCps=nextCps;
                            r.statsAt=t;r.statsTotal=r.total;
                        }
                        ++liveActive;
                    }
                }
                activeCount.store(liveActive,std::memory_order_release);
                if(stateChanged||statsChanged) stateSeq.fetch_add(1,std::memory_order_release);
                if(stateChanged) notifyUi();
            }
            if(runnable&&!highResolutionTimer&&!resolution&&beginPeriod) {beginPeriod(1);resolution=true;}
            if((!runnable||highResolutionTimer)&&resolution&&endPeriod) {endPeriod(1);resolution=false;}
            if(liveActive==0) {
                WaitForSingleObject(wake,INFINITE);
                continue;
            }
            if(!runnable && !fgHookActive.load(std::memory_order_relaxed)) {
                minDeadline(now()+frequency/4);
            }
            if(!hasDeadline) {
                WaitForSingleObject(wake,INFINITE);
                continue;
            }
            std::int64_t ticks=deadline-now();
            LARGE_INTEGER due;
            if(ticks<=0) {
                due.QuadPart=-1;
            } else {
                std::int64_t secs=ticks/frequency;
                std::int64_t rem=ticks%frequency;
                std::int64_t due100ns=secs*10000000LL+(rem*10000000LL)/frequency;
                due.QuadPart=-std::max<std::int64_t>(1,due100ns);
            }
            SetWaitableTimer(timer,&due,0,nullptr,nullptr,FALSE);
            HANDLE handles[]={wake,timer};
            WaitForMultipleObjects(2,handles,FALSE,INFINITE);
        }
        {std::lock_guard<std::mutex> guard(mutex);for(auto& r:runs) release(r);}
        if(resolution&&endPeriod) endPeriod(1);if(multimedia) FreeLibrary(multimedia);
    }
public:
    Engine() {LARGE_INTEGER f;QueryPerformanceFrequency(&f);frequency=f.QuadPart;}
    ~Engine(){shutdown();}
    bool start(HWND main) {
        mainWindow.store(main,std::memory_order_release);instance=this;
        wake=CreateEventW(nullptr,FALSE,FALSE,nullptr);hookReady=CreateEventW(nullptr,TRUE,FALSE,nullptr);
        timer=CreateWaitableTimerExW(nullptr,nullptr,0x2,TIMER_ALL_ACCESS);
        highResolutionTimer=timer!=nullptr;
        if(!timer) timer=CreateWaitableTimerW(nullptr,FALSE,nullptr);
        if(!wake||!timer||!hookReady) {shutdown();return false;}
        hooks=std::thread(&Engine::hookLoop,this);WaitForSingleObject(hookReady,3000);
        if(!hookSuccess) {shutdown();return false;}
        worker=std::thread(&Engine::loop,this);return true;
    }
    void shutdown() {
        quit.store(true,std::memory_order_release);if(wake) SetEvent(wake);
        if(worker.joinable()) worker.join();
        if(hooks.joinable()) {PostThreadMessageW(hookThreadId.load(std::memory_order_acquire),WM_QUIT,0,0);hooks.join();}
        if(timer) {CloseHandle(timer);timer=nullptr;}if(wake) {CloseHandle(wake);wake=nullptr;}if(hookReady) {CloseHandle(hookReady);hookReady=nullptr;}
        if(instance==this) instance=nullptr;
    }
    void configure(const Settings& s) {
        std::lock_guard<std::mutex> guard(mutex);
        for(auto& r:runs) stopRun(r);
        std::vector<Run> next;
        next.reserve(s.profiles.size());
        for(auto p:s.profiles) {
            normalize(p);Run r;r.p=p;
            r.downInput=input(p.output,false);
            r.upInput=input(p.output,true);
            r.appsList=parseAppFilter(p.apps);
            for(auto& old:runs) if(old.p.id==p.id) {r.total=old.total;r.errors=old.errors;break;}
            r.seen=keys[p.trigger.vk].rises.load(std::memory_order_relaxed);
            r.activation.down=keys[p.trigger.vk].down.load(std::memory_order_relaxed);
            next.push_back(std::move(r));
        }
        runs=std::move(next);
        editorPause.store(s.pauseInEditor,std::memory_order_relaxed);
        activeCount.store(0,std::memory_order_release);
        updateWatched();
        stateSeq.fetch_add(1,std::memory_order_release);
        if(wake) SetEvent(wake);
        notifyUi();
    }
    std::vector<Snapshot> snapshots() {
        std::lock_guard<std::mutex> guard(mutex);std::vector<Snapshot> out;
        out.reserve(runs.size());
        for(auto& r:runs) out.push_back({r.p.id,r.activation.active||r.manual,r.paused,r.pressed,r.total,r.session,r.errors,r.actualCps});
        return out;
    }
    std::uint64_t sequence() const {return stateSeq.load(std::memory_order_acquire);}
    bool anyActive() const {return activeCount.load(std::memory_order_acquire)>0;}
    void clearNotify() {notifyQueued.store(false,std::memory_order_release);}
    void stopAll() {stopVersion.fetch_add(1,std::memory_order_release);if(wake) SetEvent(wake);}
    void toggleManual(const std::string& id) {
        std::lock_guard<std::mutex> guard(mutex);
        for(auto& r:runs) if(r.p.id==id&&r.p.enabled) {
            if(r.manual||r.activation.active) stopRun(r);
            else {r.manual=true;r.previousActive=false;}
        }
        stateSeq.fetch_add(1,std::memory_order_release);
        if(wake) SetEvent(wake);
    }
    void capture(HWND target) {
        stopAll();
        captureAfter.store(GetTickCount64()+220,std::memory_order_release);
        captureWindow.store(target,std::memory_order_release);
        syncMouseHook(true);
        if(wake) SetEvent(wake);
    }
    void endCapture() {
        captureWindow.store(nullptr,std::memory_order_release);
        syncMouseHook();
        if(wake) SetEvent(wake);
    }
    void setTestWindow(HWND w) {testWindow.store(w,std::memory_order_release);if(wake) SetEvent(wake);}
    void enable(bool value) {inputEnabled.store(value,std::memory_order_release);if(!value) stopAll();if(wake) SetEvent(wake);}
    void resetStats() {
        std::lock_guard<std::mutex> guard(mutex);
        for(auto& r:runs) {r.total=0;r.session=0;r.errors=0;r.statsTotal=0;r.statsAt=now();r.actualCps=0;}
        stateSeq.fetch_add(1,std::memory_order_release);
        notifyUi();
    }
    // Deterministic test seam, only called by --self-test (not exposed in the GUI).
    void testPhysical(int vk,bool down){physical(vk,0,false,down);}
};
} // namespace pulse
