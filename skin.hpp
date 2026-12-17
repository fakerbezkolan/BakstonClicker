#pragma once
#include <windows.h>
#include <commctrl.h>
#include <objidl.h>
#include <gdiplus.h>
#include <map>
#include "platform.hpp"

namespace pulse {
inline constexpr COLORREF BG=RGB(12,18,31),SIDE=RGB(15,23,39),CARD=RGB(21,31,49),FIELD=RGB(28,41,62);
inline constexpr COLORREF BORDER=RGB(40,55,78),TEXT=RGB(237,243,251),MUTED=RGB(144,161,186);
inline constexpr COLORREF ACCENT=RGB(97,232,207),VIOLET=RGB(163,166,255),DANGER=RGB(255,129,152);
inline Gdiplus::Color color(COLORREF c){return Gdiplus::Color(255,GetRValue(c),GetGValue(c),GetBValue(c));}
struct Skin {
    float scale=1;
    HFONT tinyFont=nullptr,body=nullptr,bold=nullptr,title=nullptr,big=nullptr;
    HBRUSH fieldBrush=CreateSolidBrush(FIELD),bgBrush=CreateSolidBrush(BG),cardBrush=CreateSolidBrush(CARD),sideBrush=CreateSolidBrush(SIDE);
    int px(float v) const{return static_cast<int>(std::lround(v*scale));}
    RECT rect(float x,float y,float w,float h) const{return {px(x),px(y),px(x+w),px(y+h)};}
    void fonts(float s) {
        scale=s;for(auto f:{tinyFont,body,bold,title,big}) if(f) DeleteObject(f);
        auto font=[&](int size,int weight){return CreateFontW(-px(static_cast<float>(size)),0,0,0,weight,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");};
        tinyFont=font(12,FW_NORMAL);body=font(14,FW_NORMAL);bold=font(14,FW_SEMIBOLD);title=font(25,FW_SEMIBOLD);big=font(38,FW_SEMIBOLD);
    }
    ~Skin(){for(auto f:{tinyFont,body,bold,title,big}) if(f) DeleteObject(f);DeleteObject(fieldBrush);DeleteObject(bgBrush);DeleteObject(cardBrush);DeleteObject(sideBrush);}
    void text(HDC dc,const std::wstring& t,float x,float y,float w,float h,COLORREF c=TEXT,HFONT f=nullptr,UINT flags=DT_LEFT|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS) const {
        RECT r=rect(x,y,w,h);auto old=SelectObject(dc,f?f:body);SetBkMode(dc,TRANSPARENT);SetTextColor(dc,c);DrawTextW(dc,t.c_str(),static_cast<int>(t.size()),&r,flags);SelectObject(dc,old);
    }
    void round(Gdiplus::Graphics& g,float x,float y,float w,float h,float radius,COLORREF fill,COLORREF stroke=BORDER,bool outline=true,bool filled=true) const {
        float xx=x*scale+.5f,yy=y*scale+.5f,ww=w*scale-1,hh=h*scale-1,rr=std::min(radius*scale*2,std::min(ww,hh));
        Gdiplus::GraphicsPath p;p.AddArc(xx,yy,rr,rr,180,90);p.AddArc(xx+ww-rr,yy,rr,rr,270,90);p.AddArc(xx+ww-rr,yy+hh-rr,rr,rr,0,90);p.AddArc(xx,yy+hh-rr,rr,rr,90,90);p.CloseFigure();
        if(filled){Gdiplus::SolidBrush b(color(fill));g.FillPath(&b,&p);}
        if(outline){Gdiplus::Pen pen(color(stroke),scale);g.DrawPath(&pen,&p);}
    }
    void round(HDC dc,float x,float y,float w,float h,float radius,COLORREF fill,COLORREF stroke=BORDER,bool outline=true,bool filled=true) const {
        Gdiplus::Graphics g(dc);g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        round(g,x,y,w,h,radius,fill,stroke,outline,filled);
    }
    void fill(HDC dc,float x,float y,float w,float h,COLORREF c) const {
        auto r=rect(x,y,w,h);
        if(c==BG){FillRect(dc,&r,bgBrush);return;}
        if(c==SIDE){FillRect(dc,&r,sideBrush);return;}
        if(c==CARD){FillRect(dc,&r,cardBrush);return;}
        if(c==FIELD){FillRect(dc,&r,fieldBrush);return;}
        auto b=CreateSolidBrush(c);FillRect(dc,&r,b);DeleteObject(b);
    }
    void line(Gdiplus::Graphics& g,float x1,float y1,float x2,float y2,COLORREF c,float width=1) const {
        Gdiplus::Pen p(color(c),width*scale);g.DrawLine(&p,x1*scale,y1*scale,x2*scale,y2*scale);
    }
    void line(HDC dc,float x1,float y1,float x2,float y2,COLORREF c,float width=1) const {
        Gdiplus::Graphics g(dc);g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);line(g,x1,y1,x2,y2,c,width);
    }
    void dot(Gdiplus::Graphics& g,float x,float y,float radius,COLORREF c) const {
        Gdiplus::SolidBrush b(color(c));g.FillEllipse(&b,(x-radius)*scale,(y-radius)*scale,radius*2*scale,radius*2*scale);
    }
    void dot(HDC dc,float x,float y,float radius,COLORREF c) const {
        Gdiplus::Graphics g(dc);g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);dot(g,x,y,radius,c);
    }
    // Pure GDI dot for high-frequency status updates (zero GDI+ overhead).
    void fastDot(HDC dc,float x,float y,float radius,COLORREF c) const {
        auto oldPen=SelectObject(dc,GetStockObject(DC_PEN));
        auto oldBrush=SelectObject(dc,GetStockObject(DC_BRUSH));
        SetDCPenColor(dc,c);SetDCBrushColor(dc,c);
        Ellipse(dc,px(x-radius),px(y-radius),px(x+radius)+1,px(y+radius)+1);
        SelectObject(dc,oldBrush);SelectObject(dc,oldPen);
    }
    void button(const DRAWITEMSTRUCT& d,bool selected=false,bool primary=false,bool danger=false,bool check=false,COLORREF surround=BG) const {
        int cx=d.rcItem.right-d.rcItem.left,cy=d.rcItem.bottom-d.rcItem.top;
        if(cx<=0||cy<=0)return;
        float w=cx/scale,h=cy/scale;
        HDC dc=CreateCompatibleDC(d.hDC);
        HBITMAP bitmap=dc?CreateCompatibleBitmap(d.hDC,cx,cy):nullptr;
        if(!bitmap){if(dc)DeleteDC(dc);return;}
        HGDIOBJ previous=SelectObject(dc,bitmap);
        RECT surface{0,0,cx,cy};
        HBRUSH surroundBrush=surround==BG?bgBrush:(surround==SIDE?sideBrush:(surround==CARD?cardBrush:(surround==FIELD?fieldBrush:nullptr)));
        if(surroundBrush) FillRect(dc,&surface,surroundBrush);
        else {auto brush=CreateSolidBrush(surround);FillRect(dc,&surface,brush);DeleteObject(brush);}
        bool hot=GetPropW(d.hwndItem,L"PulseHover")!=nullptr;
        bool disabled=(d.itemState&ODS_DISABLED)!=0,pressed=(d.itemState&ODS_SELECTED)!=0;
        COLORREF background=primary?ACCENT:(selected?RGB(30,67,68):(hot?RGB(35,49,72):FIELD));
        if(pressed) background=primary?RGB(63,201,178):RGB(42,64,85);
        COLORREF ink=disabled?MUTED:(primary?BG:(danger?DANGER:TEXT));
        float start=10;
        {
            Gdiplus::Graphics g(dc);g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
            round(g,0,0,w,h,8,background,selected?ACCENT:(danger?RGB(87,47,67):BORDER));
            if(check) {
                round(g,12,(h-16)/2,16,16,4,selected?ACCENT:CARD,selected?ACCENT:MUTED);
                if(selected) {line(g,16,h/2,19,h/2+3,BG,1.8f);line(g,19,h/2+3,25,h/2-4,BG,1.8f);}
                start=38;
            }
            if((d.itemState&ODS_FOCUS)&&!(d.itemState&ODS_NOFOCUSRECT))
                round(g,3,3,w-6,h-6,5,background,primary?BG:ACCENT,true,false);
        }
        text(dc,windowText(d.hwndItem),start,0,w-start-10,h,ink,bold,check?(DT_LEFT|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS):(DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS));
        BitBlt(d.hDC,d.rcItem.left,d.rcItem.top,cx,cy,dc,0,0,SRCCOPY);
        SelectObject(dc,previous);DeleteObject(bitmap);DeleteDC(dc);
    }
    static LRESULT CALLBACK hover(HWND h,UINT m,WPARAM w,LPARAM l,UINT_PTR,DWORD_PTR) {
        if(m==WM_ERASEBKGND)return 1;
        if(m==WM_MOUSEMOVE&&!GetPropW(h,L"PulseHover")) {SetPropW(h,L"PulseHover",reinterpret_cast<HANDLE>(1));TRACKMOUSEEVENT t{sizeof(t),TME_LEAVE,h,0};TrackMouseEvent(&t);InvalidateRect(h,nullptr,FALSE);}
        if(m==WM_MOUSELEAVE) {RemovePropW(h,L"PulseHover");InvalidateRect(h,nullptr,FALSE);}
        if(m==WM_NCDESTROY) RemoveWindowSubclass(h,hover,1);
        return DefSubclassProc(h,m,w,l);
    }
    HWND makeButton(HWND parent,int id,const wchar_t* label) const {
        auto h=CreateWindowExW(0,L"BUTTON",label,WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_OWNERDRAW,0,0,0,0,parent,reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),GetModuleHandleW(nullptr),nullptr);
        SendMessageW(h,WM_SETFONT,reinterpret_cast<WPARAM>(body),FALSE);SetWindowSubclass(h,hover,1,0);return h;
    }
    HWND makeEdit(HWND parent,int id,int limit=120) const {
        auto h=CreateWindowExW(0,L"EDIT",L"",WS_CHILD|WS_VISIBLE|WS_TABSTOP|ES_AUTOHSCROLL,0,0,0,0,parent,reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),GetModuleHandleW(nullptr),nullptr);
        SendMessageW(h,WM_SETFONT,reinterpret_cast<WPARAM>(body),FALSE);SendMessageW(h,EM_SETLIMITTEXT,limit,0);SendMessageW(h,EM_SETMARGINS,EC_LEFTMARGIN|EC_RIGHTMARGIN,MAKELPARAM(px(4),px(4)));return h;
    }
};
inline void darkTitle(HWND h) {
    auto dll=LoadLibraryW(L"dwmapi.dll");if(dll) {
        using Fn=HRESULT(WINAPI*)(HWND,DWORD,LPCVOID,DWORD);auto f=functionAddress<Fn>(dll,"DwmSetWindowAttribute");BOOL on=TRUE;
        if(f) {if(FAILED(f(h,20,&on,sizeof(on)))) f(h,19,&on,sizeof(on));}
        FreeLibrary(dll);
    }
}
} // namespace pulse
