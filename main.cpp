#define NOMINMAX
#include <windows.h>
#include <dwmapi.h>
#include <shlobj.h>
#pragma comment(lib,"dwmapi.lib")
#pragma comment(lib,"ole32.lib")
HFONT uiFont;
int uiDpi;
int s(int n){return MulDiv(n,uiDpi,96);}
constexpr COLORREF bg=RGB(21,27,32), ink=RGB(240,246,247);
#include <shellapi.h>
#include <gdiplus.h>
#include <vector>
#include <algorithm>
#include <cstdio>
using namespace std;
using Frame = vector<DWORD>;
NOTIFYICONDATA tray{};
HWND home, overlay;
RECT area;
POINT anchor;
bool dragging, recording;
POINT center;
HWND target;
ULONGLONG sent;
int w,h;
constexpr int maxTicks=30;
int retries, ticks, ceilingTicks, confidence, backoffs;
ULONGLONG changed;

int nextTicks(int distance){
    if(confidence<800) return 1;
    int targetPixels=h*65/100;
    return max(1,min(ceilingTicks,int(1LL*targetPixels*ticks/distance)));
}

int reduceStep(){
    int old=ticks;
    ticks=max(1,ticks/2);
    ceilingTicks=ticks;
    ++backoffs;
    return ticks-old;
}
HDC buffer;
HBITMAP bitmap;
HGDIOBJ original;
DWORD* pixels;
Frame result, previous, candidate;

bool similar(DWORD a,DWORD b){
    return abs(int(GetRValue(a))-GetRValue(b))<=6 &&
           abs(int(GetGValue(a))-GetGValue(b))<=6 &&
           abs(int(GetBValue(a))-GetBValue(b))<=6;
}

bool matches(const Frame& a,const DWORD* b,int shift){
    int errors=0, count=0;
    for(int y=0;y<h-shift;y+=max(1,(h-shift)/48))
        for(int x=w/32;x<w-w/32;x+=max(1,w/52)){
            ++count;
            if(!similar(a[(y+shift)*w+x],b[y*w+x])) ++errors;
        }
    return errors*100<=count;
}

int seam;
void appendFrame(int d){
    result.resize(result.size()-size_t(h-d-seam)*w);
    result.insert(result.end(),candidate.begin()+seam*w,candidate.end());
}

int displacement(const Frame& a,const Frame& b){
    if(matches(a,b.data(),0)) return 0;
    struct Edge { int index, y; };
    vector<Edge> edges;
    int gap=max(1,w/180);
    for(int y=h/40;y<h-h/40;y+=max(1,h/360)){
        int n=0;
        for(int x=w/32;x+gap<w-w/16 && n<12;x+=gap){
            int i=y*w+x;
            DWORD l=b[i], r=b[i+gap];
            if(abs(int(GetGValue(l))-GetGValue(r))+
               abs(int(GetRValue(l))-GetRValue(r))+
               abs(int(GetBValue(l))-GetBValue(r))<90) continue;
            if(similar(a[i],l) && similar(a[i+gap],r)) continue;
            edges.push_back({i,y});
            ++n;
        }
    }
    int best=-1, high=0, second=0;
    for(int d=1;d<=h*3/4;++d){
        int hits=0,total=0,rows=0,last=-1;
        for(auto e:edges){
            if(e.y+d>=h-h/40) break;
            int i=e.index,j=i+d*w;
            ++total;
            if(!similar(a[j],b[i]) || !similar(a[j+gap],b[i+gap])) continue;
            ++hits;
            if(last!=e.y){++rows;last=e.y;}
        }
        if(total<24 || rows<6) continue;
        int score=hits*1000/total;
        if(score>high){
            second=high;
            high=score;
            best=d;
        }else second=max(second,score);
    }
    confidence=high;
    if(high<350 || high-second<45) return -1;
    int closest=h;
    for(auto e:edges){
        if(e.y+best>=h-h/40) break;
        int i=e.index,j=i+best*w;
        int delta=abs(2*e.y-(h-best));
        if(delta<closest && similar(a[j],b[i]) && similar(a[j+gap],b[i+gap])){
            closest=delta;
            seam=e.y;
        }
    }
    return best;
}
void finish(bool save,const wchar_t* warning=nullptr){
    recording=false;
    Shell_NotifyIcon(NIM_DELETE,&tray);
    KillTimer(home,1);
    for(int i=1;i<=3;i++) UnregisterHotKey(home,i);
    if(buffer){
        SelectObject(buffer,original);
        DeleteObject(bitmap);
        DeleteDC(buffer);
        buffer=nullptr;
    }
    ShowWindow(home,SW_RESTORE);
    SetForegroundWindow(home);
    SetWindowText(home,L"卷影");
    if(warning) MessageBox(home,warning,L"卷影",MB_ICONWARNING);
    if(save && !result.empty()){
        SYSTEMTIME t;
        GetLocalTime(&t);
        wchar_t path[MAX_PATH];
        swprintf_s(path,L"卷影_%04d%02d%02d_%02d%02d%02d.png",t.wYear,t.wMonth,t.wDay,t.wHour,t.wMinute,t.wSecond);
        OPENFILENAME dialog{sizeof(dialog)};
        dialog.hwndOwner=home;
        dialog.lpstrFile=path;
        dialog.nMaxFile=MAX_PATH;
        dialog.lpstrFilter=L"PNG 图片\0*.png\0";
        dialog.lpstrDefExt=L"png";
        dialog.Flags=OFN_OVERWRITEPROMPT|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR;
        if(GetSaveFileName(&dialog)){
            CLSID png={0x557cf406,0x1a04,0x11d3,{0x9a,0x73,0,0,0xf8,0x1e,0xf3,0x2e}};
            Gdiplus::Bitmap image(w,int(result.size()/w),w*4,PixelFormat32bppRGB,(BYTE*)result.data());
            if(image.Save(path,&png,nullptr)!=Gdiplus::Ok)
                MessageBox(home,L"保存失败，请检查路径、权限和图片尺寸。",L"卷影",MB_ICONERROR);
        }
    }
    Frame().swap(result);
    Frame().swap(previous);
    Frame().swap(candidate);
}

bool readScreen(){
    HDC screen=GetDC(nullptr);
    BOOL ok=BitBlt(buffer,0,0,w,h,screen,area.left,area.top,SRCCOPY|CAPTUREBLT);
    GdiFlush();
    ReleaseDC(nullptr,screen);
    return ok!=FALSE;
}

void scrollBy(int amount){
    POINT pos;
    if(!GetCursorPos(&pos) || !PtInRect(&area,pos) ||
       WindowFromPoint(pos)!=target || !target ||
       (GetAsyncKeyState(VK_CONTROL)&0x8000) ||
       (GetAsyncKeyState(VK_SHIFT)&0x8000) ||
       (GetAsyncKeyState(VK_MENU)&0x8000)){
        finish(true,L"鼠标离开滚动区域、窗口变化或按下了组合键，已停止滚动。");
        return;
    }
    INPUT input{};
    input.type=INPUT_MOUSE;
    input.mi.dwFlags=MOUSEEVENTF_WHEEL;
    input.mi.mouseData=DWORD(-WHEEL_DELTA*amount);
    if(SendInput(1,&input,sizeof(input))!=1){
        finish(true,L"无法发送滚轮输入，请检查目标窗口权限。");
        return;
    }
    sent=GetTickCount64();
    changed=sent;
    SetTimer(home,1,16,nullptr);
}

void sample(bool last){
    if(!readScreen()){
        finish(true,L"读取屏幕失败，只能保存已捕获的部分。");
        return;
    }
    ULONGLONG now=GetTickCount64(), elapsed=now-sent;
    if(!matches(candidate,pixels,0)) changed=now;
    copy_n(pixels,w*h,candidate.begin());
    if(!last && now-changed<44){
        if(elapsed>=4000) finish(true,L"页面持续变化，已停止滚动。将保存已拼接的部分。");
        return;
    }
    int d=displacement(previous,candidate);
    if(d<0){
        if(!last && ticks>1 && backoffs<2 && elapsed>=380){
            scrollBy(reduceStep());
            return;
        }
        if(last || elapsed>=1500)
            finish(true,L"无法可靠拼接当前画面，已停止滚动。将保存此前已拼接的部分。");
        return;
    }
    if(!last && !d){
        if(elapsed<380){
            SetTimer(home,1,64,nullptr);
            return;
        }
        if(backoffs){
            backoffs=0;
            scrollBy(ticks);
            return;
        }
        ticks=1;
        if(++retries<2) scrollBy(ticks);
        else finish(true,result.size()==previous.size() ? L"未检测到滚动，请确认选区中心可以滚动。当前只有首屏。" : nullptr);
        return;
    }
    retries=0;
    backoffs=0;
    if(d){
        if(result.size()/w+d>60000 || result.size()+w*d>64000000){
            finish(true,L"已达到图片尺寸上限，请保存已有内容。");
            return;
        }
        appendFrame(d);
        ticks=nextTicks(d);
        previous=candidate;
    }
    wchar_t title[80];
    swprintf_s(title,L"卷影 %u px",unsigned(result.size()/w));
    SetWindowText(home,title);
    if(last) finish(true);
    else scrollBy(ticks);
}

void start(){
    target=WindowFromPoint(center);
    bool f8=RegisterHotKey(home,1,MOD_NOREPEAT,VK_F8)!=FALSE;
    bool esc=RegisterHotKey(home,2,MOD_NOREPEAT,VK_ESCAPE)!=FALSE;
    bool enter=RegisterHotKey(home,3,MOD_NOREPEAT,VK_RETURN)!=FALSE;
    tray.cbSize=sizeof(tray);
    tray.hWnd=home;
    tray.uID=1;
    tray.uFlags=NIF_ICON|NIF_MESSAGE|NIF_TIP;
    tray.uCallbackMessage=WM_APP+1;
    tray.hIcon=LoadIcon(nullptr,IDI_APPLICATION);
    wcscpy_s(tray.szTip,L"卷影 · 左键保存，右键取消");
    if(!Shell_NotifyIcon(NIM_ADD,&tray) && ((!f8 && !enter) || !esc)){
        finish(false,L"无法创建托盘图标且快捷键不足，请退出其他卷影实例后重试。");
        return;
    }
    BITMAPINFO info{};
    info.bmiHeader={sizeof(BITMAPINFOHEADER),w,-h,1,32,BI_RGB};
    buffer=CreateCompatibleDC(nullptr);
    bitmap=CreateDIBSection(buffer,&info,DIB_RGB_COLORS,(void**)&pixels,nullptr,0);
    original=SelectObject(buffer,bitmap);
    if(!original || !readScreen()){
        finish(false,L"无法捕获屏幕。");
        return;
    }
    previous.assign(pixels,pixels+w*h);
    candidate=result=previous;
    retries=0;
    recording=true;
    SetWindowText(home,L"卷影 · 录制中");
    ticks=1;
    backoffs=0;
    ceilingTicks=maxTicks;
    scrollBy(ticks);
}

#pragma comment(lib,"msimg32.lib")
HDC desktopCopy,shade,previewDC;
HBITMAP previewBmp;
struct WindowBounds { HWND win; RECT bounds; };
vector<WindowBounds> windows;
bool pendingMove;
RECT oldTip;
HBITMAP desktopBmp,shadeBmp;
RECT screenRect;
DWORD* snapshot;
vector<RECT> choices;
int choice;
bool manual;
POINT hover;

void addChoice(RECT r,POINT p){
    IntersectRect(&r,&r,&screenRect);
    if(!PtInRect(&r,p) || r.right-r.left<64 || r.bottom-r.top<100) return;
    for(auto a:choices)
        if(EqualRect(&a,&r)) return;
    choices.push_back(r);
}

BOOL CALLBACK cacheWindow(HWND win,LPARAM){
    if( !IsWindowVisible(win) || IsIconic(win)) return TRUE;
    DWORD hidden=0;
    DwmGetWindowAttribute(win,DWMWA_CLOAKED,&hidden,sizeof(hidden));
    if(hidden || (GetWindowLong(win,GWL_EXSTYLE)&WS_EX_TRANSPARENT)) return TRUE;
    RECT r;
    if(FAILED(DwmGetWindowAttribute(win,DWMWA_EXTENDED_FRAME_BOUNDS,&r,sizeof(r)))) GetWindowRect(win,&r);
    windows.push_back({win,r});
    return TRUE;
}

void findWindowAt(POINT p){
    HWND win=nullptr;
    for(auto& entry:windows){
        if(!PtInRect(&entry.bounds,p)) continue;
        addChoice(entry.bounds,p);
        win=entry.win;
        break;
    }
    if(!win) return;
    for(int depth=0;depth<16;++depth){
        RECT client;
        if(!GetClientRect(win,&client)) break;
        MapWindowPoints(win,nullptr,(POINT*)&client,2);
        addChoice(client,p);
        POINT local=p;
        ScreenToClient(win,&local);
        HWND child=ChildWindowFromPointEx(win,local,CWP_SKIPINVISIBLE|CWP_SKIPTRANSPARENT);
        if(!child || child==win) break;
        win=child;
    }
}

RECT contentBounds(const DWORD* data,int stride,RECT r){
    int height=r.bottom-r.top, width=r.right-r.left;
    int top=r.top;
    for(int y=r.top+max(12,height/40);y<r.top+height/3;y++){
        int votes=0;
        for(int i=0;i<96;i++){
            int x=r.left+width*(2*i+1)/192;
            const DWORD* pixel=data+y*stride+x;
            if(!similar(*pixel,pixel[-stride]) && !similar(*pixel,pixel[-6*stride]) &&
               similar(*pixel,pixel[4*stride]) && similar(*pixel,pixel[12*stride])) ++votes;
            if(votes+95-i<80) break;
        }
        if(votes>=80) top=y;
    }
    r.top=top;
    return r;
}

RECT detectPanel(const DWORD* data,int stride,RECT r,POINT p){
    auto edge=[&](bool vertical,int dir){
        int start=vertical?p.x:p.y;
        int end=vertical?(dir<0?r.left:r.right):(dir<0?r.top:r.bottom);
        int lo=vertical?r.top:r.left,hi=vertical?r.bottom:r.right;
        int step=vertical?1:stride;
        for(int k=start+(dir>0);k!=end;k+=dir){
            int hits=0;
            for(int n=0;n<48;++n){
                int t=lo+(hi-lo)*(2*n+1)/96;
                int i=vertical?t*stride+k:k*stride+t;
                if(!similar(data[i],data[i-step])) ++hits;
                if(hits+47-n<32) break;
            }
            if(hits>=32) return k;
        }
        return end;
    };
    int left=edge(true,-1),right=edge(true,1);
    if(right-left>=120){r.left=left;r.right=right;}
    int top=edge(false,-1),bottom=edge(false,1);
    if(bottom-top>=140){r.top=top;r.bottom=bottom;}
    return r;
}

void highlight(HWND hwnd,RECT next){
    if(EqualRect(&area,&next)) return;
    RECT dirty;
    UnionRect(&dirty,&area,&next);
    OffsetRect(&dirty,-screenRect.left,-screenRect.top);
    InflateRect(&dirty,s(4),s(30));
    dirty.left=min(dirty.left,next.left-screenRect.left-s(420));
    dirty.right=max(dirty.right,next.left-screenRect.left+s(420));
    UnionRect(&dirty,&dirty,&oldTip);

    area=next;
    InvalidateRect(hwnd,&dirty,FALSE);
}

void suggest(HWND hwnd,POINT p){
    hover=p;
    choices.clear();
    findWindowAt(p);
    RECT preferred{};
    if(!choices.empty()){
        RECT root=choices.front();
        preferred=choices.back();
        bool nativeContent=false;
        for(auto r:choices){
            if(r.top-root.top>=(root.bottom-root.top)/40 &&
               (r.right-r.left)*10>=(root.right-root.left)*9 &&
               (r.bottom-r.top)*2>=root.bottom-root.top){
                preferred=r;
                nativeContent=true;
            }
        }
        int stride=screenRect.right-screenRect.left;
        if(!nativeContent){
            RECT local=root;
            OffsetRect(&local,-screenRect.left,-screenRect.top);
            RECT content=contentBounds(snapshot,stride,local);
            OffsetRect(&content,screenRect.left,screenRect.top);
            if(content.top>root.top && PtInRect(&content,p)){
                preferred=content;
                addChoice(content,p);
            }
        }
        RECT panel=preferred;
        OffsetRect(&panel,-screenRect.left,-screenRect.top);
        panel=detectPanel(snapshot,stride,panel,{p.x-screenRect.left,p.y-screenRect.top});
        OffsetRect(&panel,screenRect.left,screenRect.top);
        addChoice(panel,p);
    }
    MONITORINFO mi{sizeof(mi)};
    if(GetMonitorInfo(MonitorFromPoint(p,MONITOR_DEFAULTTONEAREST),&mi)) addChoice(mi.rcMonitor,p);
    if(choices.empty()) addChoice(screenRect,p);
    if(choices.empty()) return;
    stable_sort(choices.begin(),choices.end(),[](RECT a,RECT b){
        return (a.right-a.left)*(a.bottom-a.top)<(b.right-b.left)*(b.bottom-b.top);
    });
    choice=0;
    for(int i=0;i<int(choices.size());++i)
        if(EqualRect(&choices[i],&preferred)) choice=i;
    highlight(hwnd,choices[choice]);
}

bool preparePreview(){
    int width=GetSystemMetrics(SM_CXVIRTUALSCREEN),height=GetSystemMetrics(SM_CYVIRTUALSCREEN);
    int x=GetSystemMetrics(SM_XVIRTUALSCREEN),y=GetSystemMetrics(SM_YVIRTUALSCREEN);
    screenRect={x,y,x+width,y+height};
    HDC dc=GetDC(nullptr);
    area=oldTip=RECT{};
    pendingMove=false;
    EnumWindows(cacheWindow,0);
    previewDC=CreateCompatibleDC(dc);
    previewBmp=CreateCompatibleBitmap(dc,width,height);
    desktopCopy=CreateCompatibleDC(dc);
    shade=CreateCompatibleDC(dc);
    BITMAPINFO info{};
    info.bmiHeader={sizeof(BITMAPINFOHEADER),width,-height,1,32,BI_RGB};
    desktopBmp=CreateDIBSection(dc,&info,DIB_RGB_COLORS,(void**)&snapshot,nullptr,0);
    shadeBmp=CreateCompatibleBitmap(dc,width,height);
    bool ok=SelectObject(previewDC,previewBmp) && SelectObject(desktopCopy,desktopBmp) && SelectObject(shade,shadeBmp) &&
        BitBlt(desktopCopy,0,0,width,height,dc,x,y,SRCCOPY|CAPTUREBLT) &&
        PatBlt(shade,0,0,width,height,BLACKNESS) &&
        AlphaBlend(shade,0,0,width,height,desktopCopy,0,0,width,height,{AC_SRC_OVER,0,148,0});
    GdiFlush();
    ReleaseDC(nullptr,dc);
    return ok;
}

void releasePreview(){
    windows.clear();
    DeleteDC(previewDC);
    DeleteObject(previewBmp);
    DeleteDC(desktopCopy);
    DeleteDC(shade);
    DeleteObject(desktopBmp);
    DeleteObject(shadeBmp);
    choices.clear();
    dragging=manual=false;
}

LRESULT CALLBACK selectProc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp){
    POINT p;
    GetCursorPos(&p);
    switch(msg){
    case WM_KEYDOWN:
        if(wp!=VK_ESCAPE) break;
        return SendMessage(hwnd,WM_CLOSE,0,0);
    case WM_RBUTTONDOWN:
    case WM_CLOSE:
        DestroyWindow(hwnd);
        ShowWindow(home,SW_SHOW);
        return 0;
    case WM_DESTROY:
        releasePreview();
        return 0;
    case WM_ERASEBKGND: return 1;
    case WM_TIMER:
        KillTimer(hwnd,3);
        pendingMove=false;
        if(!dragging) suggest(hwnd,p);
        return 0;
    case WM_MOUSEWHEEL:
        if(!dragging && !choices.empty()){
            if(pendingMove){
                KillTimer(hwnd,3);
                pendingMove=false;
                suggest(hwnd,p);
            }
            choice=max(0,min(choice+(GET_WHEEL_DELTA_WPARAM(wp)>0?1:-1),int(choices.size())-1));
            highlight(hwnd,choices[choice]);
        }
        return 0;
    case WM_LBUTTONDOWN:
        if(pendingMove || !PtInRect(&area,p)) suggest(hwnd,p);
        KillTimer(hwnd,3);
        pendingMove=false;
        dragging=true;
        manual=false;
        anchor=p;
        SetCapture(hwnd);
        return 0;
    case WM_MOUSEMOVE:
    case WM_LBUTTONUP:
        if(!dragging){
            if(msg==WM_MOUSEMOVE && !pendingMove && (abs(p.x-hover.x)>3 || abs(p.y-hover.y)>3))
                pendingMove=SetTimer(hwnd,3,16,nullptr)!=0;
            return 0;
        }
        if(abs(p.x-anchor.x)>s(3) || abs(p.y-anchor.y)>s(3)) manual=true;
        if(manual){
            highlight(hwnd,{min(anchor.x,p.x),min(anchor.y,p.y),max(anchor.x,p.x),max(anchor.y,p.y)});
        }
        if(msg==WM_LBUTTONUP){
            dragging=false;
            ReleaseCapture();
            w=area.right-area.left;
            h=area.bottom-area.top;
            center=manual?POINT{area.left+w/2,area.top+h/2}:anchor;
            DestroyWindow(hwnd);
            if(w<64 || h<100 || (long long)w*h>20000000)
                finish(false,L"选区至少为 64 × 100，最多 2000 万像素。");
            else {
                SetCursorPos(center.x,center.y);
                SetTimer(home,2,250,nullptr);
            }
        }
        return 0;
    case WM_PAINT:{
        PAINTSTRUCT ps;
        HDC display=BeginPaint(hwnd,&ps);
        HDC dc=previewDC;
        RECT dirty=ps.rcPaint;
        int state=SaveDC(dc);
        IntersectClipRect(dc,dirty.left,dirty.top,dirty.right,dirty.bottom);
        RECT r=area;
        OffsetRect(&r,-screenRect.left,-screenRect.top);
        int width=r.right-r.left,height=r.bottom-r.top;
        BitBlt(dc,0,0,screenRect.right-screenRect.left,screenRect.bottom-screenRect.top,shade,0,0,SRCCOPY);
        BitBlt(dc,r.left,r.top,width,height,desktopCopy,r.left,r.top,SRCCOPY);
        SetDCBrushColor(dc,RGB(0,182,121));
        for(int n=0;n<s(2);++n){
            FrameRect(dc,&r,(HBRUSH)GetStockObject(DC_BRUSH));
            InflateRect(&r,-1,-1);
        }
        SelectObject(dc,uiFont);
        SetTextColor(dc,ink);
        SetBkColor(dc,bg);
        wchar_t tip[128];
        swprintf_s(tip,L"  %d × %d   %s  ",width,height,manual?L"松开开始":L"单击选中   滚轮切换   拖动框选   右键取消");
        SIZE size;
        int len=lstrlen(tip);
        GetTextExtentPoint32(dc,tip,len,&size);
        MONITORINFO mi{sizeof(mi)};
        GetMonitorInfo(MonitorFromPoint(p,MONITOR_DEFAULTTONEAREST),&mi);
        int x=max(mi.rcMonitor.left-screenRect.left,min(r.left,mi.rcMonitor.right-screenRect.left-size.cx));
        int y=max(mi.rcMonitor.top-screenRect.top+s(4),r.top-size.cy-s(6));
        oldTip={x,y,x+size.cx,y+size.cy};
        TextOut(dc,x,y,tip,len);
        RestoreDC(dc,state);
        BitBlt(display,dirty.left,dirty.top,dirty.right-dirty.left,dirty.bottom-dirty.top,dc,dirty.left,dirty.top,SRCCOPY);
        EndPaint(hwnd,&ps);
        return 0;
    }
    }
    return DefWindowProc(hwnd,msg,wp,lp);
}

LRESULT CALLBACK proc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp){
    switch(msg){
    case WM_COMMAND:
        if(LOWORD(wp)==10 && !recording && IsWindowVisible(hwnd)){
            ShowWindow(hwnd,SW_HIDE);
            if(!SetTimer(hwnd,4,120,nullptr)) SendMessage(hwnd,WM_TIMER,4,0);
        }
        return 0;
    case WM_TIMER:
        if(wp==4){
            KillTimer(hwnd,4);
            DwmFlush();
            if(!preparePreview()){
                releasePreview();
                finish(false,L"无法创建选区预览。");
                return 0;
            }
            overlay=CreateWindowEx(WS_EX_TOPMOST,L"JuanSelect",L"",WS_POPUP,
                GetSystemMetrics(SM_XVIRTUALSCREEN),GetSystemMetrics(SM_YVIRTUALSCREEN),
                GetSystemMetrics(SM_CXVIRTUALSCREEN),GetSystemMetrics(SM_CYVIRTUALSCREEN),
                nullptr,nullptr,GetModuleHandle(nullptr),nullptr);
            if(!overlay){
                releasePreview();
                finish(false,L"无法打开选区窗口。");
                return 0;
            }
            POINT cursor;
            GetCursorPos(&cursor);
            suggest(overlay,cursor);
            ShowWindow(overlay,SW_SHOW);
            SetForegroundWindow(overlay);
        }
        else if(wp==2){KillTimer(hwnd,2);start();}
        else if(recording) sample(false);
        return 0;
    case WM_APP+1:
        if(recording && lp==WM_LBUTTONUP) finish(true);
        else if(recording && lp==WM_RBUTTONUP) finish(false);
        return 0;
    case WM_HOTKEY:
        if(recording){
            if(wp==2) finish(false);
            else sample(true);
        }
        return 0;
    case WM_DESTROY: PostQuitMessage(0);return 0;
    }
    return DefWindowProc(hwnd,msg,wp,lp);
}

int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,LPWSTR args,int){
    if(wcscmp(args,L"--test")==0){
        Frame layout(800*600,0xffffff);
        RECT full{0,0,800,600};
        RECT plain=detectPanel(layout.data(),800,full,{799,599});
        if(!EqualRect(&plain,&full)) return 9;
        for(int y=0;y<600;y++){
            layout[y*800+200]=0;
            if(y==70 || y==520) fill_n(layout.begin()+y*800+201,599,0);
        }
        Frame layered=layout;
        fill_n(layered.begin(),800*60,0x111111);
        fill_n(layered.begin()+800*60,800*45,0x555555);
        RECT viewport=contentBounds(layered.data(),800,full);
        if(viewport.top!=105 || viewport.left!=0 || viewport.right!=800 || viewport.bottom!=600) return 12;
        RECT body=detectPanel(layout.data(),800,full,{450,250});
        RECT expected{201,71,800,520};
        if(!EqualRect(&body,&expected)) return 10;
        RECT sidebar=detectPanel(layout.data(),800,full,{0,0});
        if(sidebar.right!=200 || sidebar.bottom!=600) return 11;
        w=160; h=1000;
        Frame page(w*7037);
        unsigned state=1;
        for(auto& v:page) v=(state=state*1664525+1013904223);
        for(int unit:{80,110}){
            ceilingTicks=maxTicks;
            ticks=1;
            backoffs=0;
            int count=0;
            previous.assign(page.begin(),page.begin()+w*h);
            result=previous;
            for(int y=0;y<6037;){
                int step=min(ticks*(y?unit:80),6037-y);
                candidate.assign(page.begin()+(y+step)*w,page.begin()+(y+step+h)*w);
                int d=displacement(previous,candidate);
                if(d<0 && ticks>1 && backoffs<2){
                    step+=reduceStep()*unit;
                    candidate.assign(page.begin()+(y+step)*w,page.begin()+(y+step+h)*w);
                    d=displacement(previous,candidate);
                }
                if(d!=step || d<=0) return 2;
                y+=d;
                appendFrame(d);
                previous=candidate;
                ticks=nextTicks(d);
                ++count;
            }
            if(result!=page) return 3;
            if(unit==80 ? count!=11 : backoffs!=1) return 4;
        }
        ceilingTicks=maxTicks;
        confidence=700;
        if(nextTicks(80)!=1) return 5;
        h=1600;
        confidence=950;
        ticks=1;
        if(nextTicks(60)!=17 || nextTicks(10)!=30) return 6;
        ticks=17;
        if(reduceStep()!=-9 || ticks!=8 || nextTicks(480)!=8) return 7;
        if(reduceStep()!=-4 || ticks!=4 || nextTicks(600)!=4) return 8;
        w=320; h=400;
        Frame data(w*h*2);
        unsigned seed=1;
        for(auto& v:data) v=(seed=seed*1664525+1013904223);
        Frame a(data.begin(),data.begin()+w*h);
        for(int d:{0,1,73,300,350}){
            Frame b(data.begin()+w*d,data.begin()+w*(d+h));
            if(displacement(a,b)!=(d>300?-1:d)) return 1;
        }
        return 0;
    }
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    Gdiplus::GdiplusStartupInput input;
    ULONG_PTR token;
    Gdiplus::GdiplusStartup(&token,&input,nullptr);
    WNDCLASS wc{};
    wc.hInstance=instance;
    wc.lpfnWndProc=selectProc;
    wc.lpszClassName=L"JuanSelect";
    wc.hCursor=LoadCursor(nullptr,IDC_CROSS);
    wc.hbrBackground=nullptr;
    RegisterClass(&wc);
    wc.lpfnWndProc=proc;
    wc.lpszClassName=L"JuanHome";
    wc.hCursor=LoadCursor(nullptr,IDC_ARROW);
    OleInitialize(nullptr);
    wc.hbrBackground=(HBRUSH)(COLOR_BTNFACE+1);
    RegisterClass(&wc);
    uiDpi=GetDpiForSystem();
    DWORD style=WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX;
    RECT size{0,0,s(292),s(120)};
    AdjustWindowRectExForDpi(&size,style,FALSE,0,uiDpi);
    home=CreateWindow(wc.lpszClassName,L"卷影",style,CW_USEDEFAULT,CW_USEDEFAULT,
        size.right-size.left,size.bottom-size.top,nullptr,nullptr,instance,nullptr);
    BOOL disableTransitions=TRUE;
    DwmSetWindowAttribute(home,DWMWA_TRANSITIONS_FORCEDISABLED,&disableTransitions,sizeof(disableTransitions));
    NONCLIENTMETRICS metrics{sizeof(metrics)};
    if(SystemParametersInfoForDpi(SPI_GETNONCLIENTMETRICS,sizeof(metrics),&metrics,0,uiDpi))
        uiFont=CreateFontIndirect(&metrics.lfMessageFont);
    auto control=[&](LPCWSTR type,LPCWSTR text,DWORD flags,int x,int y,int width,int height,int id=0){
        HWND item=CreateWindow(type,text,WS_VISIBLE|WS_CHILD|flags,s(x),s(y),s(width),s(height),
            home,(HMENU)INT_PTR(id),instance,nullptr);
        SendMessage(item,WM_SETFONT,(WPARAM)uiFont,TRUE);
        return item;
    };
    control(L"BUTTON",L"操作说明",BS_GROUPBOX,10,7,272,68);
    control(L"STATIC",L"单击选区或拖动框选，松开后自动滚动。",SS_LEFT,22,26,248,19);
    control(L"STATIC",L"按 F8 提前保存，按 Esc 取消。",SS_LEFT,22,48,248,19);
    HWND startButton=control(L"BUTTON",L"开始长截图(&S)",BS_DEFPUSHBUTTON|WS_TABSTOP,174,84,108,26,10);
    ShowWindow(home,SW_SHOW);
    SetFocus(startButton);
    MSG msg;
    while(GetMessage(&msg,nullptr,0,0)>0){
        if(msg.hwnd==startButton && msg.message==WM_KEYDOWN && msg.wParam==VK_RETURN){
            SendMessage(startButton,BM_CLICK,0,0);
            continue;
        }
        if(IsWindowVisible(home) && IsDialogMessage(home,&msg)) continue;
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }
    OleUninitialize();
    DeleteObject(uiFont);
    Gdiplus::GdiplusShutdown(token);
    return 0;
}
