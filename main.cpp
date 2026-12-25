#define NOMINMAX
#include <windows.h>
#include <mmsystem.h>
#include <psapi.h>
#pragma comment(lib,"imm32.lib")
#pragma comment(lib,"winmm.lib")
#include <dwmapi.h>
#include <magnification.h>
#pragma comment(lib,"Magnification.lib")
#include <shlobj.h>
#pragma comment(lib,"dwmapi.lib")
#pragma comment(lib,"ole32.lib")
HFONT uiFont,labelFont;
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
HWND target,scrollRoot;
int probeIndex;
bool settling,rejectedFrame;
ULONGLONG sent;
int w,h;
constexpr int maxTicks=30;
int ticks, ceilingTicks, confidence, backoffs;
int lastScrollRate,steadyScrollSteps;
bool directAlignment;
ULONGLONG changed;

int nextTicks(int distance){
    int rate=max(1,(distance+ticks/2)/ticks);
    if(directAlignment && distance<=h*2/3){
        if(lastScrollRate && abs(rate-lastScrollRate)*100<=lastScrollRate*12)
            steadyScrollSteps=min(2,steadyScrollSteps+1);
        else steadyScrollSteps=0;
        lastScrollRate=rate;
    }else lastScrollRate=steadyScrollSteps=0;
    if(confidence<800) return 1;
    int targetPixels=h*(55+5*steadyScrollSteps)/100;
    return max(1,min(ceilingTicks,int(1LL*targetPixels*ticks/distance)));
}

int reduceStep(){
    int old=ticks;
    ticks=max(1,ticks/2);
    ceilingTicks=ticks;
    lastScrollRate=steadyScrollSteps=0;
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

Frame firstScreen;
vector<int> changes;
int matchedFrames;

void trackColumns(){
    if(result.size()==size_t(w)*h){
        firstScreen=previous;
        changes.assign(w,0);
        matchedFrames=0;
    }
    ++matchedFrames;
    vector<int> counts(w);
    for(int y=h/8;y<h-h/16;y+=2){
        int row=y*w;
        for(int x=0;x<w;++x){
            if(!similar(previous[row+x],candidate[row+x])) ++counts[x];
        }
    }
    for(int x=0;x<w;++x)
        if(counts[x]>=max(3,h/100)) ++changes[x];
}

int sidebarWidth(bool right){
    int span=max(4,w/160);
    int active=0;
    auto moving=[&](int x){return changes[right?w-1-x:x]*3>=matchedFrames;};
    for(int x=0;x<w;++x){
        active+=moving(x);
        if(x>=span) active-=moving(x-span);
        if(x>=span-1 && active*4>=span*3){
            int start=x-span+1;
            while(start<x && !moving(start)) ++start;
            for(int i=max(0,start-span*2);i<start;++i)
                if(changes[right?w-1-i:i]) return i;
            return start;
        }
    }
    return 0;
}

void extendSidebar(bool right){
    int width=sidebarWidth(right);
    if(width<max(32,w/20) || width>w/2) return;
    int left=right?w-width:0;
    int textured=0,run=0,longest=0,split=0,lastGap=0;
    int minGap=max(4,h/120);
    for(int y=h/8;y<h-1;++y){
        const DWORD* row=firstScreen.data()+y*w+left;
        int edges=0;
        int noise=0;
        for(int x=0;x<width;++x){
            if(x && !similar(row[x],row[x-1])) ++edges;
            if(!similar(row[x],row[w+x])) ++noise;
        }
        if(edges>=4) ++textured;
        if(y<h/2 || noise>width/100 || edges>max(3,width/60)){
            run=0;
            continue;
        }
        if(++run>=minGap) lastGap=y-run/2;
        if(run>longest){
            longest=run;
            split=y-run/2;
        }
    }
    if(textured<max(8,h/30) || !lastGap) return;
    if(longest<h/12 || run>=minGap) split=lastGap;
    int height=int(result.size()/w);
    for(int y=0;y<height;++y){
        int source=y<split?y:max(split,y-(height-h));
        copy_n(firstScreen.data()+source*w+left,width,result.data()+y*w+left);
    }
}

void finishSidebars(bool save=true){
    if(save && matchedFrames>=2 && result.size()>size_t(w)*h){
        extendSidebar(false);
        extendSidebar(true);
    }
    Frame().swap(firstScreen);
    vector<int>().swap(changes);
    matchedFrames=0;
}


int seam;
void appendFrame(int d){
    trackColumns();
    result.resize(result.size()-size_t(h-d-seam)*w);
    result.insert(result.end(),candidate.begin()+seam*w,candidate.end());
}

struct Edge { int index, y; };

vector<Edge> alignmentEdges(const Frame& a,const Frame& b,int gap,int stride,int perBand){
    vector<Edge> edges;
    constexpr int bands=6;
    int left=w/32,right=w-w/32-gap;
    for(int y=h/40;y<h-h/40;y+=max(1,h/360)){
        for(int band=0;band<bands;++band){
            int n=0;
            int start=left+(right-left)*band/bands,end=left+(right-left)*(band+1)/bands;
            for(int x=start;x<end && n<perBand;x+=stride){
                int i=y*w+x;
                DWORD l=b[i],r=b[i+gap];
                if(abs(int(GetGValue(l))-GetGValue(r))+
                   abs(int(GetRValue(l))-GetRValue(r))+
                   abs(int(GetBValue(l))-GetBValue(r))<90) continue;
                if(similar(a[i],l) && similar(a[i+gap],r)) continue;
                edges.push_back({i,y});
                ++n;
            }
        }
    }
    return edges;
}

int alignmentScore(const Frame& a,const Frame& b,const vector<Edge>& edges,int count,int gap,int d,int minimum){
    if(count<24) return 0;
    int misses=0,rows=0,last=-1;
    int allowedMisses=count*(1000-minimum)/1000;
    for(int k=0;k<count;++k){
        auto e=edges[k];
        int i=e.index,j=i+d*w;
        if(!similar(a[j],b[i]) || !similar(a[j+gap],b[i+gap])){
            if(++misses>allowedMisses) return 0;
        }else if(last!=e.y){++rows;last=e.y;}
    }
    return rows>=6?(count-misses)*1000/count:0;
}

int preferredAlignment(const Frame& a,const Frame& b,int first,int second){
    int votes[2]{},rows[2]{},last[2]{-1,-1};
    int overlap=h-h/40-max(first,second);
    int stride=max(1,w/320);
    for(int y=h/40;y<overlap;y+=max(1,h/480)){
        for(int x=w/32+y%stride;x<w-w/32;x+=stride){
            int i=y*w+x;
            DWORD pixel=b[i];
            if(similar(a[i],pixel)) continue;
            bool agrees=similar(a[i+first*w],pixel);
            if(agrees==similar(a[i+second*w],pixel)) continue;
            int winner=agrees?0:1;
            ++votes[winner];
            if(last[winner]!=y){++rows[winner];last[winner]=y;}
        }
    }
    int winner=votes[0]>=votes[1]?0:1;
    if(votes[winner]<12 || rows[winner]<3 || votes[winner]<3*votes[1-winner]) return -1;
    return winner==0?first:second;
}

struct Alignment {
    int shift=-1,score=0,runnerUp=0;
    void consider(int d,int value){
        if(value>score){
            runnerUp=score;
            score=value;
            shift=d;
        }else runnerUp=max(runnerUp,value);
    }
};

int displacement(const Frame& a,const Frame& b){
    directAlignment=false;
    if(a==b) return 0;
    bool stationary=matches(a,b.data(),0);
    int gap=max(1,w/180);
    auto edges=alignmentEdges(a,b,gap,gap,3);
    if(edges.size()<24 && stationary) return 0;
    int limit=h-max(24,h/10);
    int normalLimit=h*3/4;
    vector<int> scores(max(0,limit)+1);
    Alignment best;
    int count=int(edges.size());
    for(int d=1;d<=limit;++d){
        while(count && edges[count-1].y+d>=h-h/40) --count;
        if(count<24) break;
        scores[d]=alignmentScore(a,b,edges,count,gap,d,max(260,best.score-90));
        best.consider(d,scores[d]);
    }
    if(best.score>=350 && (best.shift>normalLimit || best.score-best.runnerUp<45)){
        auto detail=alignmentEdges(a,b,gap,max(1,gap/3),10);
        Alignment verified;
        int minimum=max(350,best.score-85);
        for(int d=1;d<=limit;++d){
            if(scores[d]<minimum){
                scores[d]=0;
                continue;
            }
            auto end=lower_bound(detail.begin(),detail.end(),h-h/40-d,[](Edge edge,int y){return edge.y<y;});
            scores[d]=alignmentScore(a,b,detail,int(end-detail.begin()),gap,d,780);
            verified.consider(d,scores[d]);
        }
        if(verified.score<800) return -1;
        if(verified.score-verified.runnerUp<20){
            vector<int> contenders;
            for(int d=1;d<=limit;++d)
                if(verified.score-scores[d]<20) contenders.push_back(d);
            if(contenders.size()>16) return -1;
            int winner=verified.shift;
            for(int d:contenders)
                if(d!=winner && preferredAlignment(a,b,winner,d)==d) winner=d;
            for(int d:contenders)
                if(d!=winner && preferredAlignment(a,b,winner,d)!=winner) return -1;
            verified.shift=winner;
            verified.score=scores[winner];
        }
        best=verified;
        edges.swap(detail);
    }else directAlignment=best.score>=900 && best.score-best.runnerUp>=90;
    confidence=best.score;
    if(best.score<350) return stationary?0:-1;
    int closest=h;
    for(auto e:edges){
        if(e.y+best.shift>=h-h/40) break;
        int i=e.index,j=i+best.shift*w;
        int delta=abs(2*e.y-(h-best.shift));
        if(delta<closest && similar(a[j],b[i]) && similar(a[j+gap],b[i+gap])){
            closest=delta;
            seam=e.y;
        }
    }
    return best.shift;
}
#include <commctrl.h>
#include <string>
#pragma comment(lib,"advapi32.lib")
#pragma comment(lib,"comctl32.lib")
#pragma comment(lib,"uuid.lib")
#pragma comment(linker,"/manifestdependency:\"type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")

bool english,autoCopy,notifySaved,busy,trayReady;
int activePage;
UINT taskbarCreated;
LPCWSTR tr(LPCWSTR zh,LPCWSTR en){return english?en:zh;}
LPCWSTR appName(){return tr(L"卷影",L"JuanYing");}

bool updateTray(){
    tray.cbSize=sizeof(tray);
    tray.hWnd=home;
    tray.uID=1;
    tray.uFlags=NIF_ICON|NIF_MESSAGE|NIF_TIP;
    tray.uCallbackMessage=WM_APP+1;
    tray.hIcon=(HICON)LoadImage(GetModuleHandle(nullptr),MAKEINTRESOURCE(101),IMAGE_ICON,
        GetSystemMetrics(SM_CXSMICON),GetSystemMetrics(SM_CYSMICON),LR_SHARED);
    wcscpy_s(tray.szTip,recording?tr(L"卷影 · 左键保存，右键取消",L"JuanYing - Click to save, right-click to cancel"):appName());
    trayReady=Shell_NotifyIcon(NIM_MODIFY,&tray) || Shell_NotifyIcon(NIM_ADD,&tray);
    if(!trayReady) SetTimer(home,7,2000,nullptr);
    return trayReady;
}

constexpr UINT idleTimer=8, idleDelayMs=5000;
void returnToTray(){
    busy=false;
    updateTray();
    SetTimer(home,idleTimer,idleDelayMs,nullptr);
}

HWND folderEdit,formatBox,shortcutStatus;
constexpr int dateFolderCheck=34, dateFolderBox=35, savePreviewEdit=44;
constexpr int appearanceLabel=204, appearanceBox=205;
constexpr UINT datePreviewTimer=9;
enum class Appearance { system,light,dark };
Appearance appearance;
bool darkAppearance;
void refreshAppearance();
enum class DateGrouping { month,week,day,monthWeek,monthDay,monthWeekDay };
constexpr LPCWSTR dateGroupingLabels[][2]={
    {L"按月",L"Month"}, {L"按周",L"Week"}, {L"按日",L"Day"},
    {L"按月/周",L"Month/Week"}, {L"按月/日",L"Month/Day"}, {L"按月/周/日",L"Month/Week/Day"}
};
bool dateFoldersEnabled;
DateGrouping dateGrouping=DateGrouping::day;
bool singleShot;
constexpr wchar_t prefs[]=L"Software\\JuanYing";
struct Format { LPCWSTR title,ext,filter; DWORD codec; };
const Format formats[]={
    {L"PNG",L"png",L"PNG (*.png)\0*.png\0",0x557cf406},
    {L"JPEG",L"jpg",L"JPEG (*.jpg)\0*.jpg\0",0x557cf401},
    {L"BMP",L"bmp",L"BMP (*.bmp)\0*.bmp\0",0x557cf400},
    {L"TIFF",L"tif",L"TIFF (*.tif)\0*.tif\0",0x557cf405}
};

DWORD setting(LPCWSTR name){
    DWORD value=0,size=sizeof(value);
    RegGetValue(HKEY_CURRENT_USER,prefs,name,RRF_RT_REG_DWORD,nullptr,&value,&size);
    return value;
}

void remember(LPCWSTR name,DWORD value){
    RegSetKeyValue(HKEY_CURRENT_USER,prefs,name,REG_DWORD,&value,sizeof(value));
}

const Format& selectedFormat(){
    DWORD index=formatBox?DWORD(SendMessage(formatBox,CB_GETCURSEL,0,0)):setting(L"Format");
    return formats[index<_countof(formats)?index:0];
}

void readFolder(wchar_t (&path)[MAX_PATH]){
    if(folderEdit) GetWindowText(folderEdit,path,MAX_PATH);
    else {
        DWORD bytes=sizeof(path);
        if(RegGetValue(HKEY_CURRENT_USER,prefs,L"Folder",RRF_RT_REG_SZ,nullptr,path,&bytes)!=ERROR_SUCCESS)
            path[0]=0;
    }
    size_t n=wcslen(path);
    while(n && iswspace(path[n-1])) path[--n]=0;
}

wstring dateSubfolder(const SYSTEMTIME& t,DateGrouping grouping){
    wchar_t month[8],day[8],fullDate[12];
    swprintf_s(month,L"%02u-%02u",t.wYear%100u,unsigned(t.wMonth));
    swprintf_s(day,L"%02u-%02u",unsigned(t.wMonth),unsigned(t.wDay));
    swprintf_s(fullDate,L"%02u-%s",t.wYear%100u,day);
    int weekday=(t.wDayOfWeek+6)%7;
    int firstWeekday=(weekday+7-(t.wDay-1)%7)%7;
    wstring week=std::to_wstring((firstWeekday+t.wDay-1)/7+1);
    switch(grouping){
    case DateGrouping::month: return month;
    case DateGrouping::week: return wstring(month)+L"-"+week;
    case DateGrouping::day: return fullDate;
    case DateGrouping::monthWeek: return wstring(month)+L"\\"+week;
    case DateGrouping::monthDay: return wstring(month)+L"\\"+day;
    case DateGrouping::monthWeekDay: return wstring(month)+L"\\"+week+L"\\"+day;
    }
    return {};
}

wstring autoSaveFolder(LPCWSTR base,const SYSTEMTIME& date,bool create=false){
    wstring folder=base;
    if(folder.empty() || !dateFoldersEnabled) return folder;
    if(folder.back()!=L'\\' && folder.back()!=L'/') folder+=L'\\';
    size_t start=folder.size();
    folder+=dateSubfolder(date,dateGrouping);
    if(!create) return folder;
    if(folder.size()>=MAX_PATH) return {};
    for(size_t end=folder.find(L'\\',start);;end=folder.find(L'\\',end+1)){
        wstring part=folder.substr(0,end);
        if(!CreateDirectory(part.c_str(),nullptr)){
            DWORD attributes=GetFileAttributes(part.c_str());
            if(attributes==INVALID_FILE_ATTRIBUTES || !(attributes&FILE_ATTRIBUTE_DIRECTORY)) return {};
        }
        if(end==wstring::npos) return folder;
    }
}

void showSavePreview(){
    SYSTEMTIME date;
    GetLocalTime(&date);
    wchar_t base[MAX_PATH];
    readFolder(base);
    wstring path=autoSaveFolder(base,date);
    if(path.empty()) path=tr(L"另存为 · ",L"Save As · ");
    else if(path.back()!=L'\\' && path.back()!=L'/') path+=L'\\';
    path+=L"sshot_yymmdd_hhmm.";
    path+=selectedFormat().ext;
    wchar_t current[MAX_PATH+64]{};
    GetDlgItemText(home,savePreviewEdit,current,_countof(current));
    if(path!=current) SetDlgItemText(home,savePreviewEdit,path.c_str());
}

void folderChanged(){
    wchar_t path[MAX_PATH];
    readFolder(path);
    RegSetKeyValue(HKEY_CURRENT_USER,prefs,L"Folder",REG_SZ,path,DWORD((wcslen(path)+1)*sizeof(wchar_t)));
    showSavePreview();
}

void chooseFolder(){
    IFileOpenDialog* picker=nullptr;
    if(FAILED(CoCreateInstance(CLSID_FileOpenDialog,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&picker)))) return;
    picker->SetOptions(FOS_PICKFOLDERS|FOS_FORCEFILESYSTEM|FOS_PATHMUSTEXIST);
    picker->SetTitle(tr(L"选择自动保存文件夹",L"Choose an auto-save folder"));
    IShellItem* item=nullptr;
    if(SUCCEEDED(picker->Show(home)) && SUCCEEDED(picker->GetResult(&item))){
        PWSTR path=nullptr;
        if(SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH,&path))){
            if(wcslen(path)<MAX_PATH) SetWindowText(folderEdit,path);
            else MessageBox(home,tr(L"目录过长，请选择较短的路径。",L"Choose a shorter folder path."),appName(),MB_ICONWARNING);
            CoTaskMemFree(path);
        }
        item->Release();
    }
    picker->Release();
}

constexpr wchar_t keyChars[]=L"ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
struct Shortcut {
    int command, label;
    LPCWSTR key, modifiers, conflictZh, conflictEn;
};
constexpr Shortcut shortcuts[]={
    {10,38,L"Key",L"Modifiers",L"长截图快捷键被占用",L"Scrolling shortcut in use"},
    {17,39,L"SingleKey",L"SingleModifiers",L"普通截图快捷键被占用",L"Screenshot shortcut in use"},
    {18,36,L"WindowKey",L"WindowModifiers",L"窗口截图快捷键被占用",L"Window capture shortcut in use"}
};
constexpr int firstShortcut=4, shortcutCount=_countof(shortcuts);
constexpr int firstShortcutControl=100, controlsPerShortcut=4;
constexpr int endShortcutControls=firstShortcutControl+controlsPerShortcut*shortcutCount;

constexpr int shortcutControl(int row){
    return firstShortcutControl+controlsPerShortcut*row;
}

int shortcutKey(int index){
    if(index>=1 && index<=12) return VK_F1+index-1;
    if(index>=13 && index<12+int(_countof(keyChars))) return keyChars[index-13];
    return 0;
}

void unbindShortcuts(){
    for(int row=0;row<shortcutCount;++row) UnregisterHotKey(home,firstShortcut+row);
}

void bindShortcuts(bool persist=false){
    unbindShortcuts();
    LPCWSTR message=L"";
    for(int row=0;row<shortcutCount;++row){
        const auto& shortcut=shortcuts[row];
        int id=shortcutControl(row);
        HWND box=GetDlgItem(home,id);
        int index=box?int(SendMessage(box,CB_GETCURSEL,0,0)):int(setting(shortcut.key));
        int key=shortcutKey(index);
        DWORD mods=box?((IsDlgButtonChecked(home,id+1)?MOD_CONTROL:0)|
            (IsDlgButtonChecked(home,id+2)?MOD_ALT:0)|(IsDlgButtonChecked(home,id+3)?MOD_SHIFT:0)):
            setting(shortcut.modifiers)&(MOD_CONTROL|MOD_ALT|MOD_SHIFT);
        if(key>0 && key<VK_F1 && !(mods&(MOD_CONTROL|MOD_ALT)))
            message=tr(L"字母或数字请搭配 Ctrl 或 Alt",L"Add Ctrl or Alt to this key");
        else if(key>0 && !RegisterHotKey(home,firstShortcut+row,mods|MOD_NOREPEAT,key))
            message=tr(shortcut.conflictZh,shortcut.conflictEn);
        else if(persist){
            remember(shortcut.key,index);
            remember(shortcut.modifiers,mods);
        }
    }
    if(shortcutStatus) SetWindowText(shortcutStatus,message);
}

constexpr LPCWSTR runKey=L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
wstring startupCommand(){
    wchar_t exe[MAX_PATH];
    DWORD len=GetModuleFileName(nullptr,exe,MAX_PATH);
    if(!len || len>=MAX_PATH) return {};
    return wstring(L"\"")+exe+L"\" --tray";
}

bool startsAtLogin(){
    wchar_t command[MAX_PATH+32]{};
    DWORD size=sizeof(command);
    return RegGetValue(HKEY_CURRENT_USER,runKey,L"JuanYing",RRF_RT_REG_SZ,nullptr,command,&size)==ERROR_SUCCESS &&
           !_wcsicmp(command,startupCommand().c_str());
}

bool setStartup(bool enabled){
    if(enabled==startsAtLogin()) return true;
    if(!enabled) return RegDeleteKeyValue(HKEY_CURRENT_USER,runKey,L"JuanYing")==ERROR_SUCCESS;
    wstring cmd=startupCommand();
    return !cmd.empty() && cmd.size()<260 &&
        RegSetKeyValue(HKEY_CURRENT_USER,runKey,L"JuanYing",REG_SZ,cmd.c_str(),DWORD((cmd.size()+1)*sizeof(wchar_t)))==ERROR_SUCCESS;
}

void translateHome(){
    SetWindowText(home,appName());
    SetDlgItemText(home,31,tr(L"自动保存",L"Save to"));
    SetDlgItemText(home,32,tr(L"图片格式",L"Format"));
    SetDlgItemText(home,dateFolderCheck,tr(L"按日期创建子文件夹",L"Create date subfolders"));
    SendDlgItemMessage(home,dateFolderBox,CB_RESETCONTENT,0,0);
    for(const auto& label:dateGroupingLabels)
        SendDlgItemMessage(home,dateFolderBox,CB_ADDSTRING,0,(LPARAM)label[english]);
    SendDlgItemMessage(home,dateFolderBox,CB_SETCURSEL,int(dateGrouping),0);
    showSavePreview();
    SetDlgItemText(home,40,tr(L"最小化",L"Minimize"));
    SetDlgItemText(home,41,tr(L"最大化",L"Maximize"));
    SetDlgItemText(home,42,tr(L"关闭",L"Close"));
    InvalidateRect(home,nullptr,FALSE);
    SetDlgItemText(home,11,tr(L"浏览…",L"Browse"));
    SetDlgItemText(home,12,tr(L"清空",L"Clear"));
    SetDlgItemText(home,10,tr(L"长截图",L"Scrolling"));
    SetDlgItemText(home,17,tr(L"截图",L"Screenshot"));
    SetDlgItemText(home,50,tr(L"主界面",L"Home"));
    SetDlgItemText(home,51,tr(L"快捷键",L"Shortcut"));
    SetDlgItemText(home,52,tr(L"设置（Setting）",L"Settings"));
    SetDlgItemText(home,38,tr(L"长截图",L"Scrolling"));
    SetDlgItemText(home,39,tr(L"普通截屏",L"Screenshot"));
    SetDlgItemText(home,36,tr(L"窗口截图",L"Window capture"));
    SetDlgItemText(home,200,tr(L"语言（Language）",L"Language"));
    SetDlgItemText(home,appearanceLabel,tr(L"外观",L"Appearance"));
    SendDlgItemMessage(home,appearanceBox,CB_RESETCONTENT,0,0);
    for(LPCWSTR name:{tr(L"跟随系统",L"Follow system"),tr(L"亮色",L"Light"),tr(L"暗色",L"Dark")})
        SendDlgItemMessage(home,appearanceBox,CB_ADDSTRING,0,(LPARAM)name);
    SendDlgItemMessage(home,appearanceBox,CB_SETCURSEL,int(appearance),0);
    SetDlgItemText(home,202,tr(L"开机启动并在托盘运行",L"Start in tray at sign-in"));
    SetDlgItemText(home,203,tr(L"自动复制到剪贴板",L"Copy to clipboard"));
    SetDlgItemText(home,53,tr(L"关于",L"About"));
    HDC dc=GetDC(home);
    auto oldFont=SelectObject(dc,labelFont);
    int x=s(5);
    for(int id=50;id<=53;id++){
        wchar_t title[32];
        int count=GetDlgItemText(home,id,title,32);
        SIZE size{};
        GetTextExtentPoint32(dc,title,count,&size);
        int width=max(s(48),int(size.cx)+s(19));
        SetWindowPos(GetDlgItem(home,id),nullptr,x,s(30),width,s(56)-s(30),SWP_NOZORDER|SWP_NOACTIVATE);
        x+=width;
    }
    SelectObject(dc,oldFont);
    ReleaseDC(home,dc);
    SetDlgItemText(home,208,L"Version v1.1.3");
    SetDlgItemText(home,209,tr(L"卷影 · Windows 原生滚动长截图工具",L"JuanYing · Native scrolling screenshots for Windows"));
    SetDlgItemText(home,206,tr(L"截图完成后显示通知",L"Notify after saving"));
    SendMessage(folderEdit,EM_SETCUEBANNER,TRUE,(LPARAM)tr(L"留空则每次另存为",L"Blank for Save As"));
    for(int row=0;row<shortcutCount;++row){
        HWND keyBox=GetDlgItem(home,shortcutControl(row));
        LRESULT selected=SendMessage(keyBox,CB_GETCURSEL,0,0);
        SendMessage(keyBox,CB_DELETESTRING,0,0);
        SendMessage(keyBox,CB_INSERTSTRING,0,(LPARAM)tr(L"关闭",L"Off"));
        SendMessage(keyBox,CB_SETCURSEL,selected,0);
    }
    bindShortcuts();
    updateTray();
}

void selectPage(int next){
    activePage=next;
    for(int id:{31,32,11,12,13,14,dateFolderCheck,dateFolderBox,savePreviewEdit})
        ShowWindow(GetDlgItem(home,id),activePage==0?SW_SHOWNA:SW_HIDE);
    for(int id:{36,37,38,39}) ShowWindow(GetDlgItem(home,id),activePage==1?SW_SHOWNA:SW_HIDE);
    for(int id=firstShortcutControl;id<endShortcutControls;++id)
        ShowWindow(GetDlgItem(home,id),activePage==1?SW_SHOWNA:SW_HIDE);
    for(int id:{200,201,202,203,appearanceLabel,appearanceBox,206}) ShowWindow(GetDlgItem(home,id),activePage==2?SW_SHOWNA:SW_HIDE);
    for(int id=208;id<=211;id++) ShowWindow(GetDlgItem(home,id),activePage==3?SW_SHOWNA:SW_HIDE);
    RedrawWindow(home,nullptr,nullptr,RDW_INVALIDATE|RDW_ALLCHILDREN);
}

void changeSettings(int id){
    switch(id){
    case 201:
        english=SendDlgItemMessage(home,201,CB_GETCURSEL,0,0)==1;
        remember(L"English",english);
        translateHome();
        break;
    case 202:
        if(!setStartup(IsDlgButtonChecked(home,202)==BST_CHECKED)){
            CheckDlgButton(home,202,startsAtLogin());
            MessageBox(home,tr(L"无法更新开机启动项。",L"Could not update the startup entry."),appName(),MB_ICONWARNING);
        }
        break;
    case 203:
        autoCopy=IsDlgButtonChecked(home,203)==BST_CHECKED;
        remember(L"DisableCopy",!autoCopy);
        break;
    case appearanceBox:{
        LRESULT choice=SendDlgItemMessage(home,appearanceBox,CB_GETCURSEL,0,0);
        if(choice==CB_ERR) break;
        appearance=Appearance(choice);
        remember(L"Appearance",DWORD(choice));
        refreshAppearance();
        break;
    }
    case 206:
        notifySaved=IsDlgButtonChecked(home,206)==BST_CHECKED;
        remember(L"DisableNotifications",!notifySaved);
        break;
    }
}

bool autoSave(Gdiplus::Bitmap& image,const CLSID& codec,LPCWSTR folder,LPCWSTR base,LPCWSTR ext){
    wchar_t last=folder[wcslen(folder)-1];
    LPCWSTR separator=last==L'\\' || last==L'/'?L"":L"\\";
    for(int n=0;n<1000;n++){
        wchar_t path[MAX_PATH],suffix[12]{};
        if(n) swprintf_s(suffix,L"_%03d",n);
        if(_snwprintf_s(path,MAX_PATH,_TRUNCATE,L"%s%s%s%s.%s",folder,separator,base,suffix,ext)<0) return false;
        HANDLE file=CreateFile(path,GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(file==INVALID_HANDLE_VALUE){
            if(GetLastError()==ERROR_FILE_EXISTS) continue;
            return false;
        }
        CloseHandle(file);
        if(image.Save(path,&codec,nullptr)==Gdiplus::Ok) return true;
        DeleteFile(path);
        return false;
    }
    return false;
}

bool copyImage(){
    int height=int(result.size()/w);
    HGLOBAL block=GlobalAlloc(GMEM_MOVEABLE,sizeof(BITMAPINFOHEADER)+result.size()*sizeof(DWORD));
    if(!block) return false;
    auto header=static_cast<BITMAPINFOHEADER*>(GlobalLock(block));
    if(!header){
        GlobalFree(block);
        return false;
    }
    *header={sizeof(BITMAPINFOHEADER),w,height,1,32,BI_RGB};
    auto dst=reinterpret_cast<DWORD*>(header+1);
    for(int y=height-1;y>=0;--y)
        for(int x=0;x<w;++x) *dst++=result[y*w+x]|0xff000000;
    GlobalUnlock(block);
    for(int i=0;i<12;++i){
        if(OpenClipboard(home)){
            bool ok=EmptyClipboard() && SetClipboardData(CF_DIB,block);
            CloseClipboard();
            if(ok) return true;
            break;
        }
        Sleep(25);
    }
    GlobalFree(block);
    return false;
}

void saved(){
    LPCWSTR message=tr(L"截图已保存",L"Image saved");
    if(autoCopy) message=copyImage()?tr(L"已保存并复制到剪贴板",L"Saved and copied"):tr(L"已保存，复制到剪贴板失败",L"Saved. Copy failed.");
    if(!notifySaved || (!trayReady && !updateTray())) return;
    NOTIFYICONDATA notice=tray;
    notice.uFlags=NIF_INFO;
    notice.dwInfoFlags=NIIF_INFO|NIIF_RESPECT_QUIET_TIME|NIIF_NOSOUND;
    wcscpy_s(notice.szInfoTitle,tr(L"卷影 · 截图完成",L"JuanYing - Capture complete"));
    wcscpy_s(notice.szInfo,message);
    Shell_NotifyIcon(NIM_MODIFY,&notice);
}
void saveImage(){
    const auto& fmt=selectedFormat();
    CLSID codec={fmt.codec,0x1a04,0x11d3,{0x9a,0x73,0,0,0xf8,0x1e,0xf3,0x2e}};
    Gdiplus::Bitmap image(w,int(result.size()/w),w*4,PixelFormat32bppRGB,(BYTE*)result.data());
    SYSTEMTIME t;
    GetLocalTime(&t);
    wchar_t folder[MAX_PATH],base[64],path[MAX_PATH];
    readFolder(folder);
    swprintf_s(base,L"sshot_%02u%02u%02u_%02u%02u",t.wYear%100u,unsigned(t.wMonth),unsigned(t.wDay),unsigned(t.wHour),unsigned(t.wMinute));
    if(*folder){
        wstring destination=autoSaveFolder(folder,t,true);
        if(!destination.empty() && autoSave(image,codec,destination.c_str(),base,fmt.ext)){
            saved();
            return;
        }
        MessageBox(home,tr(L"自动保存失败，请另选保存位置。",L"Auto-save failed. Choose another location."),appName(),MB_ICONWARNING);
    }
    swprintf_s(path,L"%s.%s",base,fmt.ext);
    OPENFILENAME dialog{sizeof(dialog)};
    dialog.hwndOwner=home;
    dialog.lpstrFile=path;
    dialog.nMaxFile=MAX_PATH;
    dialog.lpstrFilter=fmt.filter;
    dialog.lpstrDefExt=fmt.ext;
    dialog.Flags=OFN_OVERWRITEPROMPT|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR;
    while(GetSaveFileName(&dialog)){
        auto dot=wcsrchr(path,L'.');
        if(!dot || _wcsicmp(dot+1,fmt.ext)){
            MessageBox(home,tr(L"请使用所选图片格式的扩展名。",L"Use the extension for the selected image format."),appName(),MB_ICONWARNING);
            continue;
        }
        if(image.Save(path,&codec,nullptr)==Gdiplus::Ok){
            saved();
            return;
        }
        MessageBox(home,tr(L"无法保存，请检查文件权限或更换保存位置。",L"Could not save. Check file permissions or choose a different location."),appName(),MB_ICONWARNING);
    }
}

HHOOK mouseGuard;
bool hideCursor, movingPointer, leftPressed;
constexpr UINT saveClick=WM_APP+2;
constexpr UINT guardTimeout=2500;
constexpr ULONG_PTR wheelMarker=0x4A594E47;

enum class MouseAction { pass, block, save };
MouseAction mouseAction(WPARAM message,ULONG_PTR marker){
    if(message==WM_MOUSEWHEEL && marker==wheelMarker) return MouseAction::pass;
    if(message==WM_MOUSEMOVE && movingPointer) return MouseAction::pass;
    if(message==WM_LBUTTONDOWN) leftPressed=true;
    if(message==WM_LBUTTONUP && leftPressed){
        leftPressed=false;
        return MouseAction::save;
    }
    return MouseAction::block;
}

LRESULT CALLBACK guardProc(int code,WPARAM wp,LPARAM lp){
    if(code==HC_ACTION && recording){
        auto action=mouseAction(wp,reinterpret_cast<MSLLHOOKSTRUCT*>(lp)->dwExtraInfo);
        if(action==MouseAction::save) PostMessage(home,saveClick,0,0);
        if(action!=MouseAction::pass) return 1;
    }
    return CallNextHookEx(nullptr,code,wp,lp);
}

void releaseMouse(){
    KillTimer(home,6);
    if(mouseGuard){
        UnhookWindowsHookEx(mouseGuard);
        mouseGuard=nullptr;
    }
    if(hideCursor){
        MagShowSystemCursor(TRUE);
        MagUninitialize();
        hideCursor=false;
    }
    leftPressed=false;
}

void guardMouse(){
    mouseGuard=SetWindowsHookEx(WH_MOUSE_LL,guardProc,GetModuleHandle(nullptr),0);
    if(!mouseGuard) return;
    if(!SetTimer(home,6,guardTimeout,nullptr)){
        releaseMouse();
        return;
    }
    CURSORINFO cursor{sizeof(cursor)};
    if(GetCursorInfo(&cursor) && (cursor.flags&CURSOR_SHOWING) && MagInitialize()){
        hideCursor=MagShowSystemCursor(FALSE)!=FALSE;
        if(!hideCursor) MagUninitialize();
    }
}

void playCaptureSound(){
    HMODULE module=GetModuleHandle(nullptr);
    HRSRC resource=FindResource(module,MAKEINTRESOURCE(102),L"WAVE");
    if(!resource) return;
    const void* sound=LockResource(LoadResource(module,resource));
    if(!sound) return;
    PlaySound(static_cast<LPCWSTR>(sound),nullptr,SND_MEMORY|SND_ASYNC|SND_NODEFAULT);
}

void CALLBACK playCaptureSoundWork(PTP_CALLBACK_INSTANCE,void*){
    playCaptureSound();
}

void finish(bool save,const wchar_t* warning=nullptr){
    recording=false;
    releaseMouse();

    KillTimer(home,1);
    KillTimer(home,5);
    settling=false;
    for(int i=1;i<=3;i++) UnregisterHotKey(home,i);
    if(buffer){
        if(original && original!=HGDI_ERROR) SelectObject(buffer,original);
        DeleteDC(buffer);
        if(bitmap) DeleteObject(bitmap);
        buffer=nullptr;
    }
    SetWindowText(home,appName());
    if(warning) MessageBox(home,warning,appName(),MB_ICONWARNING);
    finishSidebars(save);
    Frame().swap(previous);
    Frame().swap(candidate);
    if(save && !result.empty()){
        if(!TrySubmitThreadpoolCallback(playCaptureSoundWork,nullptr,nullptr)) playCaptureSound();
        saveImage();
    }
    Frame().swap(result);
    returnToTray();
}

bool readScreen(){
    HDC screen=GetDC(nullptr);
    if(!screen) return false;
    BOOL ok=BitBlt(buffer,0,0,w,h,screen,area.left,area.top,SRCCOPY|CAPTUREBLT);
    GdiFlush();
    ReleaseDC(nullptr,screen);
    return ok!=FALSE;
}

bool createCaptureBuffer(){
    BITMAPINFO info{};
    info.bmiHeader={sizeof(BITMAPINFOHEADER),w,-h,1,32,BI_RGB};
    buffer=CreateCompatibleDC(nullptr);
    if(!buffer) return false;
    bitmap=CreateDIBSection(buffer,&info,DIB_RGB_COLORS,(void**)&pixels,nullptr,0);
    original=bitmap?SelectObject(buffer,bitmap):nullptr;
    return original && original!=HGDI_ERROR;
}

RECT virtualScreen(){
    int x=GetSystemMetrics(SM_XVIRTUALSCREEN),y=GetSystemMetrics(SM_YVIRTUALSCREEN);
    return {x,y,x+GetSystemMetrics(SM_CXVIRTUALSCREEN),y+GetSystemMetrics(SM_CYVIRTUALSCREEN)};
}

bool windowBounds(HWND window,RECT& bounds){
    return SUCCEEDED(DwmGetWindowAttribute(window,DWMWA_EXTENDED_FRAME_BOUNDS,&bounds,sizeof(bounds))) ||
        GetWindowRect(window,&bounds);
}

HWND windowOutline;
constexpr wchar_t outlineClass[]=L"JuanWindowOutline";
constexpr UINT outlineDurationMs=450;

LRESULT CALLBACK outlineProc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp){
    switch(msg){
    case WM_NCHITTEST: return HTTRANSPARENT;
    case WM_PAINT:{
        PAINTSTRUCT ps;
        HDC dc=BeginPaint(hwnd,&ps);
        SetDCBrushColor(dc,RGB(0,182,121));
        FillRect(dc,&ps.rcPaint,(HBRUSH)GetStockObject(DC_BRUSH));
        EndPaint(hwnd,&ps);
        return 0;
    }
    case WM_TIMER:
        DestroyWindow(hwnd);
        return 0;
    case WM_NCDESTROY:
        if(windowOutline==hwnd) windowOutline=nullptr;
        break;
    }
    return DefWindowProc(hwnd,msg,wp,lp);
}

void showWindowOutline(const RECT& rect){
    int width=rect.right-rect.left,height=rect.bottom-rect.top;
    HWND hwnd=CreateWindowEx(WS_EX_TOPMOST|WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW|WS_EX_LAYERED|WS_EX_TRANSPARENT,
        outlineClass,L"",WS_POPUP,rect.left,rect.top,width,height,home,nullptr,GetModuleHandle(nullptr),nullptr);
    if(!hwnd) return;
    int stroke=max(2,MulDiv(2,GetDpiForWindow(hwnd),96));
    if(width<=stroke*2 || height<=stroke*2){
        DestroyWindow(hwnd);
        return;
    }
    HRGN frame=CreateRectRgn(0,0,width,height);
    HRGN inside=CreateRectRgn(stroke,stroke,width-stroke,height-stroke);
    bool shaped=frame && inside && CombineRgn(frame,frame,inside,RGN_DIFF)!=ERROR &&
                SetWindowRgn(hwnd,frame,FALSE);
    if(inside) DeleteObject(inside);
    if(!shaped && frame) DeleteObject(frame);
    if(!shaped || !SetLayeredWindowAttributes(hwnd,0,255,LWA_ALPHA) || !SetTimer(hwnd,1,outlineDurationMs,nullptr)){
        DestroyWindow(hwnd);
        return;
    }
    windowOutline=hwnd;
    ShowWindow(hwnd,SW_SHOWNOACTIVATE);
    UpdateWindow(hwnd);
}

void captureForeground(){
    HWND window=GetForegroundWindow();
    RECT bounds{},desktop=virtualScreen();
    if(!window || window==GetShellWindow() || window==GetDesktopWindow() ||
       !IsWindowVisible(window) || IsIconic(window) || !windowBounds(window,bounds) ||
       !IntersectRect(&area,&bounds,&desktop)){
        finish(false,tr(L"没有可截图的前台窗口。",L"No foreground window to capture."));
        return;
    }
    w=area.right-area.left;
    h=area.bottom-area.top;
    if(1LL*w*h>20000000){
        finish(false,tr(L"窗口截图最多支持 2000 万像素。",L"Window captures are limited to 20 million pixels."));
        return;
    }
    if(windowOutline){
        DestroyWindow(windowOutline);
        DwmFlush();
    }
    bool captured=createCaptureBuffer() && readScreen();
    if(captured){
        result.assign(pixels,pixels+size_t(w)*h);
        showWindowOutline(area);
    }
    finish(captured,captured?nullptr:tr(L"无法截取当前窗口。",L"Could not capture the foreground window."));
}

bool nextProbe(POINT& point){
    if(result.size()!=previous.size() || matchedFrames) return false;
    POINT positions[]={{area.left+w/2,area.top+h/2},{area.left+w*2/3,area.top+h*3/5}};
    while(probeIndex<2){
        point=positions[probeIndex++];
        if(abs(point.x-center.x)>w/12 || abs(point.y-center.y)>h/12) return true;
    }
    return false;
}

bool tryAnotherPoint(){
    POINT pos,next;
    if(!GetCursorPos(&pos) || pos.x!=center.x || pos.y!=center.y ||
       WindowFromPoint(pos)!=target || !scrollRoot) return false;
    while(nextProbe(next)){
        HWND win=WindowFromPoint(next);
        if(!win || GetAncestor(win,GA_ROOT)!=scrollRoot) continue;
        movingPointer=true;
        BOOL moved=SetCursorPos(next.x,next.y);
        movingPointer=false;
        if(!moved) return false;
        center=next;
        target=win;
        settling=true;
        KillTimer(home,1);
        if(!SetTimer(home,5,80,nullptr)) finish(true,tr(L"无法重新检测滚动区域。",L"Could not retry scrolling."));
        return true;
    }
    return false;
}

void scrollBy(int amount){
    POINT pos;
    if(!GetCursorPos(&pos) || !PtInRect(&area,pos) ||
       WindowFromPoint(pos)!=target || !target || GetAncestor(target,GA_ROOT)!=scrollRoot ||
       (GetAsyncKeyState(VK_CONTROL)&0x8000) ||
       (GetAsyncKeyState(VK_SHIFT)&0x8000) ||
       (GetAsyncKeyState(VK_MENU)&0x8000)){
        finish(true,tr(L"鼠标离开滚动区域、窗口变化或按下了组合键，已停止滚动。",L"Capture stopped because the target changed, the pointer moved outside the region, or a modifier key was pressed."));
        return;
    }
    INPUT input{};
    input.type=INPUT_MOUSE;
    input.mi.dwFlags=MOUSEEVENTF_WHEEL;
    input.mi.dwExtraInfo=wheelMarker;
    input.mi.mouseData=DWORD(-WHEEL_DELTA*amount);
    if(SendInput(1,&input,sizeof(input))!=1){
        finish(true,tr(L"无法发送滚轮输入，请检查目标窗口权限。",L"Could not send wheel input. Check the target window permissions."));
        return;
    }
    sent=GetTickCount64();
    changed=sent;
    rejectedFrame=false;
    if(!SetTimer(home,1,16,nullptr)) finish(true);
}

bool waitingForMotion(ULONGLONG elapsed){
    return elapsed<(backoffs?380u:matchedFrames?160u:220u);
}

void sample(bool last){
    if(!readScreen()){
        finish(true,tr(L"读取屏幕失败，只能保存已捕获的部分。",L"Could not read the screen. Only the captured portion can be saved."));
        return;
    }
    ULONGLONG now=GetTickCount64(), elapsed=now-sent;
    bool stillRejected=rejectedFrame && equal(candidate.begin(),candidate.end(),pixels);
    if(!stillRejected){
        rejectedFrame=false;
        if(!matches(candidate,pixels,0)) changed=now;
        copy_n(pixels,w*h,candidate.begin());
    }
    if(!last && now-changed<44){
        if(elapsed>=4000) finish(true,tr(L"页面持续变化，已停止滚动。将保存已拼接的部分。",L"The screen kept changing. Only the stitched portion will be saved."));
        return;
    }
    int d=stillRejected?-1:displacement(previous,candidate);
    if(d<0){
        rejectedFrame=true;
        if(!last && ticks>1 && backoffs<2 && elapsed>=380){
            scrollBy(reduceStep());
            return;
        }
        if(last || elapsed>=1500)
            finish(true,tr(L"无法可靠拼接当前画面，已停止滚动。将保存此前已拼接的部分。",L"Could not align the current frame. Only the stitched portion will be saved."));
        return;
    }
    if(!last && !d){
        if(waitingForMotion(elapsed)) return;
        if(backoffs){
            backoffs=0;
            scrollBy(ticks);
            return;
        }
        if(!tryAnotherPoint()) finish(true);
        return;
    }
    backoffs=0;
    if(d){
        if(result.size()/w+d>60000 || result.size()+w*d>64000000){
            finish(true,tr(L"已达到图片尺寸上限，请保存已有内容。",L"Image size limit reached. Saving the captured portion."));
            return;
        }
        appendFrame(d);
        if(mouseGuard && !SetTimer(home,6,guardTimeout,nullptr)){
            finish(true);
            return;
        }
        ticks=nextTicks(d);
        previous=candidate;
    }
    wchar_t title[80];
    swprintf_s(title,tr(L"卷影 %u px",L"JuanYing %u px"),unsigned(result.size()/w));
    SetWindowText(home,title);
    if(last) finish(true);
    else scrollBy(ticks);
}

void start(){
    target=WindowFromPoint(center);
    if(!target || !scrollRoot || GetAncestor(target,GA_ROOT)!=scrollRoot){
        finish(false,tr(L"选中的滚动窗口已变化，请重新框选。",L"The selected scrolling window changed. Select the region again."));
        return;
    }
    probeIndex=0;
    bool f8=RegisterHotKey(home,1,MOD_NOREPEAT,VK_F8)!=FALSE;
    bool esc=RegisterHotKey(home,2,MOD_NOREPEAT,VK_ESCAPE)!=FALSE;
    bool enter=RegisterHotKey(home,3,MOD_NOREPEAT,VK_RETURN)!=FALSE;
    if(!trayReady && ((!f8 && !enter) || !esc)){
        finish(false,tr(L"无法创建托盘图标且快捷键不足，请退出其他卷影实例后重试。",L"Tray and shortcuts unavailable. Close other instances and retry."));
        return;
    }
    if(!createCaptureBuffer()){
        finish(false,tr(L"无法捕获屏幕。",L"Screen capture failed."));
        return;
    }
    recording=true;
    updateTray();
    if(esc) guardMouse();
    movingPointer=true;
    BOOL moved=SetCursorPos(center.x,center.y);
    movingPointer=false;
    if(!moved){
        finish(false,tr(L"无法定位滚动区域。",L"Could not position the pointer in the scrolling region."));
        return;
    }
    if(!readScreen()){
        finish(false,tr(L"无法捕获屏幕。",L"Screen capture failed."));
        return;
    }
    previous.assign(pixels,pixels+w*h);
    candidate=result=previous;
    SetWindowText(home,tr(L"卷影 · 录制中",L"JuanYing - Capturing"));
    ticks=1;
    backoffs=0;
    ceilingTicks=maxTicks;
    lastScrollRate=steadyScrollSteps=0;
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
    if(windowBounds(win,r)) windows.push_back({win,r});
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
    screenRect=virtualScreen();
    int x=screenRect.left,y=screenRect.top;
    int width=screenRect.right-x,height=screenRect.bottom-y;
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
    vector<WindowBounds>().swap(windows);
    DeleteDC(previewDC);
    DeleteObject(previewBmp);
    DeleteDC(desktopCopy);
    DeleteDC(shade);
    DeleteObject(desktopBmp);
    DeleteObject(shadeBmp);
    vector<RECT>().swap(choices);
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
        returnToTray();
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
            if(singleShot){
                RECT clipped{};
                bool valid=IntersectRect(&clipped,&area,&screenRect) && EqualRect(&clipped,&area) &&
                    (long long)w*h<=20000000;
                if(valid){
                    int stride=screenRect.right-screenRect.left;
                    result.resize(size_t(w)*h);
                    for(int y=0;y<h;y++)
                        copy_n(snapshot+(area.top-screenRect.top+y)*stride+(area.left-screenRect.left),w,result.data()+y*w);
                }
                DestroyWindow(hwnd);
                finish(valid,valid?nullptr:tr(L"请选择屏幕内不超过 2000 万像素的区域。",L"Select an on-screen area up to 20 million pixels."));
                return 0;
            }
            DestroyWindow(hwnd);
            if(w<64 || h<100 || (long long)w*h>20000000)
                finish(false,tr(L"选区至少为 64 × 100，最多 2000 万像素。",L"Select at least 64 by 100 pixels and no more than 20 million pixels."));
            else {
                HWND selected=WindowFromPoint(center);
                scrollRoot=selected?GetAncestor(selected,GA_ROOT):nullptr;
                if(!SetTimer(home,2,250,nullptr)) start();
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
        swprintf_s(tip,L"  %d × %d   %s  ",width,height,manual?tr(L"松开开始",L"Release to start"):tr(L"单击选中   滚轮切换   拖动框选   右键取消",L"Click to select   Wheel to resize   Drag to select   Right-click to cancel"));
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

struct Palette {
    COLORREF surface,panel,field,outline,border,text,muted,accent;
    COLORREF tab,tabHover,tabPressed,tabText,buttonHover,buttonPressed,titleHover;
};
constexpr Palette lightPalette{
    RGB(250,251,253),RGB(255,255,255),RGB(255,255,255),RGB(211,220,230),
    RGB(179,192,207),RGB(36,48,62),RGB(96,96,96),RGB(40,112,179),
    RGB(228,241,254),RGB(210,232,253),RGB(193,220,246),RGB(30,74,118),
    RGB(232,244,255),RGB(205,228,248),RGB(227,233,240)
};
constexpr Palette darkPalette{
    RGB(28,30,34),RGB(35,38,43),RGB(43,47,53),RGB(60,65,73),
    RGB(92,100,112),RGB(235,238,242),RGB(173,182,194),RGB(133,190,248),
    RGB(44,66,91),RGB(51,77,105),RGB(61,90,122),RGB(209,231,255),
    RGB(47,60,75),RGB(55,72,91),RGB(54,59,67)
};
const Palette& palette(){return darkAppearance?darkPalette:lightPalette;}

bool useDarkAppearance(Appearance preference,bool systemDark){
    return preference==Appearance::dark || (preference==Appearance::system && systemDark);
}

void updateLinkColors(){
    LITEM link{};
    link.mask=LIF_ITEMINDEX|LIF_STATE;
    link.stateMask=LIS_DEFAULTCOLORS;
    link.state=darkAppearance?LIS_DEFAULTCOLORS:0;
    for(int id:{210,211}) SendDlgItemMessage(home,id,LM_SETITEM,0,(LPARAM)&link);
}

void refreshAppearance(){
    DWORD light=1,size=sizeof(light);
    if(appearance==Appearance::system)
        RegGetValue(HKEY_CURRENT_USER,L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
            L"AppsUseLightTheme",RRF_RT_REG_DWORD,nullptr,&light,&size);
    bool dark=useDarkAppearance(appearance,light==0);
    if(dark==darkAppearance) return;
    darkAppearance=dark;
    updateLinkColors();
    RedrawWindow(home,nullptr,nullptr,RDW_INVALIDATE|RDW_ALLCHILDREN|RDW_ERASE);
}
HFONT boldFont,symbolFont;
constexpr int homeHeight=234, formatY=144, savePreviewY=173, captureButtonY=202;
RECT box(int x,int y,int width,int height){
    return {s(x),s(y),s(x+width),s(y+height)};
}

void paintBox(HDC dc,RECT r,COLORREF color,COLORREF border=CLR_INVALID){
    HBRUSH brush=(HBRUSH)GetStockObject(DC_BRUSH);
    SetDCBrushColor(dc,color);
    FillRect(dc,&r,brush);
    if(border!=CLR_INVALID){
        SetDCBrushColor(dc,border);
        FrameRect(dc,&r,brush);
    }
}

void writeLabel(HDC dc,RECT r,LPCWSTR text,HFONT font,COLORREF color,UINT align=DT_LEFT){
    SelectObject(dc,font);
    SetTextColor(dc,color);
    SetBkMode(dc,TRANSPARENT);
    DrawText(dc,text,-1,&r,DT_SINGLELINE|DT_VCENTER|align);
}

void drawComboText(HWND combo,HDC dc,RECT r,int index,COLORREF color){
    if(index==CB_ERR) return;
    wchar_t text[64]{};
    SendMessage(combo,CB_GETLBTEXT,index,(LPARAM)text);
    r.left+=s(5);
    writeLabel(dc,r,text,(HFONT)SendMessage(combo,WM_GETFONT,0,0),color,DT_NOPREFIX|DT_END_ELLIPSIS);
}

void drawComboItem(const DRAWITEMSTRUCT& item){
    const auto& colors=palette();
    bool selected=(item.itemState&ODS_SELECTED)!=0;
    bool disabled=!IsWindowEnabled(item.hwndItem);
    COLORREF background=selected?(darkAppearance?colors.tabPressed:GetSysColor(COLOR_HIGHLIGHT)):
        darkAppearance?colors.field:GetSysColor(COLOR_WINDOW);
    COLORREF text=disabled?colors.muted:selected && !darkAppearance?GetSysColor(COLOR_HIGHLIGHTTEXT):colors.text;
    int state=SaveDC(item.hDC);
    paintBox(item.hDC,item.rcItem,background);
    drawComboText(item.hwndItem,item.hDC,item.rcItem,int(item.itemID),text);
    if((item.itemState&ODS_FOCUS) && !(item.itemState&ODS_NOFOCUSRECT)) DrawFocusRect(item.hDC,&item.rcItem);
    RestoreDC(item.hDC,state);
}

void drawDarkCombo(HWND hwnd,HDC dc){
    const auto& colors=palette();
    RECT field;
    GetClientRect(hwnd,&field);
    bool enabled=IsWindowEnabled(hwnd);
    bool focus=GetFocus()==hwnd;
    paintBox(dc,field,enabled?colors.field:colors.panel,focus?colors.accent:colors.border);
    int x=field.right-s(11),y=(field.top+field.bottom)/2;
    RECT text=field;
    text.right-=s(20);
    drawComboText(hwnd,dc,text,int(SendMessage(hwnd,CB_GETCURSEL,0,0)),enabled?colors.text:colors.muted);
    POINT arrow[]={{x-s(3),y-s(1)},{x,y+s(2)},{x+s(3),y-s(1)}};
    SetDCPenColor(dc,enabled?colors.text:colors.muted);
    SelectObject(dc,GetStockObject(DC_PEN));
    Polyline(dc,arrow,_countof(arrow));
}

LRESULT CALLBACK comboProc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR,DWORD_PTR){
    if(darkAppearance){
        if(msg==WM_ERASEBKGND) return TRUE;
        if(msg==WM_PAINT){
            PAINTSTRUCT ps;
            HDC dc=BeginPaint(hwnd,&ps);
            drawDarkCombo(hwnd,dc);
            EndPaint(hwnd,&ps);
            return 0;
        }
        if(msg==WM_PRINTCLIENT){
            HDC dc=(HDC)wp;
            int state=SaveDC(dc);
            drawDarkCombo(hwnd,dc);
            RestoreDC(dc,state);
            return 0;
        }
        if(msg==WM_CTLCOLORLISTBOX){
            HDC dc=(HDC)wp;
            SetBkColor(dc,palette().field);
            SetDCBrushColor(dc,palette().field);
            return (LRESULT)GetStockObject(DC_BRUSH);
        }
    }
    LRESULT handled=DefSubclassProc(hwnd,msg,wp,lp);
    if(darkAppearance && (msg==CB_SETCURSEL || msg==WM_SETFOCUS || msg==WM_KILLFOCUS || msg==WM_ENABLE))
        InvalidateRect(hwnd,nullptr,FALSE);
    return handled;
}

void drawDarkCheckbox(const NMCUSTOMDRAW& item){
    const auto& colors=palette();
    int state=SaveDC(item.hdc);
    bool checked=SendMessage(item.hdr.hwndFrom,BM_GETCHECK,0,0)==BST_CHECKED;
    bool pressed=(item.uItemState&CDIS_SELECTED)!=0;
    bool hot=(item.uItemState&CDIS_HOT)!=0;
    int x=item.rc.left+1,y=(item.rc.top+item.rc.bottom-s(12))/2;
    RECT square{x,y,x+s(12),y+s(12)};
    paintBox(item.hdc,item.rc,colors.panel);
    paintBox(item.hdc,square,checked?(pressed?colors.tabText:colors.accent):hot?colors.buttonHover:colors.field,
        checked||hot?colors.accent:colors.border);
    if(checked){
        POINT mark[]={{x+s(3),y+s(6)},{x+s(5),y+s(8)},{x+s(9),y+s(4)}};
        SetDCPenColor(item.hdc,colors.surface);
        SelectObject(item.hdc,GetStockObject(DC_PEN));
        Polyline(item.hdc,mark,_countof(mark));
    }
    RECT label=item.rc;
    label.left=x+s(16);
    wchar_t text[64]{};
    GetWindowText(item.hdr.hwndFrom,text,_countof(text));
    writeLabel(item.hdc,label,text,(HFONT)SendMessage(item.hdr.hwndFrom,WM_GETFONT,0,0),colors.text);
    if((item.uItemState&CDIS_FOCUS) && !(SendMessage(item.hdr.hwndFrom,WM_QUERYUISTATE,0,0)&UISF_HIDEFOCUS)){
        SIZE extent{};
        GetTextExtentPoint32(item.hdc,text,int(wcslen(text)),&extent);
        label.right=min(label.right,label.left+extent.cx+s(2));
        InflateRect(&label,0,-s(3));
        DrawFocusRect(item.hdc,&label);
    }
    RestoreDC(item.hdc,state);
}

void drawHome(HWND hwnd){
    const auto& colors=palette();
    PAINTSTRUCT ps;
    HDC dc=BeginPaint(hwnd,&ps);
    int state=SaveDC(dc);
    paintBox(dc,box(0,0,385,homeHeight),colors.surface,colors.outline);
    writeLabel(dc,box(16,0,240,30),appName(),boldFont,colors.text);
    paintBox(dc,box(5,56,375,140),colors.panel,colors.outline);
    if(activePage==0){
        paintBox(dc,box(79,73,151,26),colors.field,colors.border);
        paintBox(dc,box(16,137,359,1),colors.outline);
        writeLabel(dc,box(16,savePreviewY,18,18),L"\xE946",symbolFont,colors.muted,DT_CENTER);
    }else if(activePage==1){
        paintBox(dc,box(276,64,1,82),colors.outline);
    }else if(activePage==2){
        paintBox(dc,box(164,72,1,99),colors.outline);
    }
    RestoreDC(dc,state);
    EndPaint(hwnd,&ps);
}

HWND hovered;
LRESULT CALLBACK buttonProc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR,DWORD_PTR){
    if(msg==WM_MOUSEMOVE && hovered!=hwnd){
        TRACKMOUSEEVENT track{sizeof(track),TME_LEAVE,hwnd,0};
        if(TrackMouseEvent(&track)){
            HWND old=hovered;
            hovered=hwnd;
            if(old) InvalidateRect(old,nullptr,FALSE);
            InvalidateRect(hwnd,nullptr,FALSE);
        }
    }else if(hovered==hwnd && (msg==WM_MOUSELEAVE || msg==WM_NCDESTROY || (msg==WM_SHOWWINDOW && !wp))){
        hovered=nullptr;
        if(msg==WM_MOUSELEAVE) InvalidateRect(hwnd,nullptr,FALSE);
    }
    return DefSubclassProc(hwnd,msg,wp,lp);
}

void drawButton(const DRAWITEMSTRUCT& item){
    const auto& colors=palette();
    HDC dc=item.hDC;
    int state=SaveDC(dc);
    RECT r=item.rcItem;
    int id=item.CtlID;
    bool pressed=item.itemState&ODS_SELECTED;
    bool hot=hovered==item.hwndItem;
    wchar_t text[64];
    GetWindowText(item.hwndItem,text,64);
    UINT flags=DT_CENTER|((item.itemState&ODS_NOACCEL)?DT_HIDEPREFIX:0);
    if(id>=50 && id<=53){
        bool active=id==50+activePage;
        paintBox(dc,r,pressed?colors.tabPressed:hot?colors.tabHover:active?colors.tab:colors.surface);
        writeLabel(dc,r,text,labelFont,active?colors.tabText:colors.text,flags);
    }else if(id>=40 && id<=42){
        bool closeHot=id==42 && (pressed || hot);
        paintBox(dc,r,closeHot?(pressed?RGB(182,30,42):RGB(218,41,53)):pressed?colors.outline:hot?colors.titleHover:colors.surface);
        writeLabel(dc,r,id==40?L"\xE921":id==41?L"\xE922":L"\xE8BB",symbolFont,
            id==41?colors.border:closeHot?RGB(255,255,255):colors.text,DT_CENTER);
    }else{
        paintBox(dc,r,pressed?colors.buttonPressed:hot?colors.buttonHover:colors.panel,hot?colors.accent:colors.border);
        if(id==11 || id==12){
            Gdiplus::Graphics g(dc);
            g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
            g.ScaleTransform(uiDpi/120.f,uiDpi/120.f);
            Gdiplus::Pen pen(Gdiplus::Color(GetRValue(colors.accent),GetGValue(colors.accent),GetBValue(colors.accent)),1.35f);
            pen.SetLineJoin(Gdiplus::LineJoinRound);
            if(id==11){
                Gdiplus::Point points[]={{9,22},{9,10},{14,10},{16,12},{24,12},{24,22}};
                g.DrawPolygon(&pen,points,6);
            }else{
                Gdiplus::Point points[]={{10,20},{14,15},{19,18},{17,24},{13,23}};
                g.DrawPolygon(&pen,points,5);
                g.DrawLine(&pen,17,16,22,9);
                g.DrawLine(&pen,19,17,24,10);
                g.DrawLine(&pen,22,9,24,10);
                g.DrawLine(&pen,13,21,15,19);
                g.DrawLine(&pen,15,23,17,20);
            }
            r.left=s(22);
        }
        writeLabel(dc,r,text,labelFont,colors.text,flags);
    }
    if((item.itemState&ODS_FOCUS) && !(item.itemState&ODS_NOFOCUSRECT)){
        RECT focus=item.rcItem;
        InflateRect(&focus,-s(3),-s(3));
        DrawFocusRect(dc,&focus);
    }
    RestoreDC(dc,state);
}


void closeHome(HWND hwnd){
    constexpr int minimize=100,exitApp=101;
    int closeAction=int(setting(L"CloseAction"));
    BOOL rememberChoice=FALSE;
    if((closeAction!=minimize && closeAction!=exitApp) || (GetKeyState(VK_SHIFT)&0x8000)){
        TASKDIALOG_BUTTON buttons[]={
            {minimize,tr(L"最小化到托盘",L"Minimize to tray")},
            {exitApp,tr(L"退出程序",L"Exit")}
        };
        TASKDIALOGCONFIG dialog{};
        dialog.cbSize=sizeof(dialog);
        dialog.hwndParent=hwnd;
        dialog.dwFlags=TDF_ALLOW_DIALOG_CANCELLATION|TDF_VERIFICATION_FLAG_CHECKED|TDF_POSITION_RELATIVE_TO_WINDOW;
        dialog.pszWindowTitle=appName();
        dialog.pszMainInstruction=tr(L"关闭窗口时，是否保留后台运行？",L"Keep JuanYing running in the background?");
        dialog.pszContent=tr(L"最小化后仍可使用全局快捷键。按住 Shift 点击关闭可重新选择。",L"Global shortcuts stay active in the tray. Shift-click Close to change this choice.");
        dialog.pszVerificationText=tr(L"记住我的选择",L"Remember my choice");
        dialog.cButtons=_countof(buttons);
        dialog.pButtons=buttons;
        dialog.nDefaultButton=minimize;
        if(FAILED(TaskDialogIndirect(&dialog,&closeAction,nullptr,&rememberChoice))){
            MessageBox(hwnd,tr(L"无法打开关闭选项，请从托盘菜单退出。",L"Could not show close options. Use Exit in the tray menu."),appName(),MB_ICONWARNING);
            return;
        }
        if(closeAction!=minimize && closeAction!=exitApp) return;
        remember(L"CloseAction",rememberChoice?closeAction:0);
    }
    if(closeAction==exitApp) DestroyWindow(hwnd);
    else if(trayReady || updateTray()) ShowWindow(hwnd,SW_HIDE);
    else ShowWindow(hwnd,SW_MINIMIZE);
}

void createControls();

void releaseControlFonts(){
    for(HFONT* font:{&labelFont,&boldFont,&symbolFont}){
        if(*font) DeleteObject(*font);
        *font=nullptr;
    }
}

void releaseIdleResources(){
    if(busy || IsWindowVisible(home) || !IsWindowEnabled(home)) return;
    while(HWND child=GetWindow(home,GW_CHILD)){
        if(!DestroyWindow(child)) return;
    }
    folderEdit=formatBox=shortcutStatus=nullptr;
    releaseControlFonts();
    // Only trim a large residual working set once after returning to the tray.
    PROCESS_MEMORY_COUNTERS_EX2 memory{};
    memory.cb=sizeof(memory);
    HANDLE self=GetCurrentProcess();
    if(GetProcessMemoryInfo(self,reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&memory),sizeof(memory)) &&
       memory.PrivateWorkingSetSize>8*1024*1024)
        SetProcessWorkingSetSize(self,SIZE_T(-1),SIZE_T(-1));
}

LRESULT CALLBACK proc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp){
    if(msg==taskbarCreated && taskbarCreated){
        updateTray();
        return 0;
    }
    switch(msg){
    case WM_SETTINGCHANGE:
    case WM_THEMECHANGED:
        if(appearance==Appearance::system) refreshAppearance();
        break;
    case WM_SHOWWINDOW:
        if(wp){
            KillTimer(hwnd,idleTimer);
            refreshAppearance();
            if(!folderEdit) createControls();
            showSavePreview();
            SetTimer(hwnd,datePreviewTimer,1000,nullptr);
        }else{
            KillTimer(hwnd,datePreviewTimer);
            if(!busy) SetTimer(hwnd,idleTimer,idleDelayMs,nullptr);
        }
        break;
    case WM_PAINT: drawHome(hwnd);return 0;
    case WM_CLOSE:
        if(!busy && IsWindowEnabled(hwnd)) closeHome(hwnd);
        return 0;
    case WM_ERASEBKGND:return 1;
    case WM_NCHITTEST:{
        POINT p{short(LOWORD(lp)),short(HIWORD(lp))};
        ScreenToClient(hwnd,&p);
        if(p.y<s(30) && p.x<s(276)) return HTCAPTION;
        return HTCLIENT;
    }
    case WM_NOTIFY:{
        auto header=reinterpret_cast<NMHDR*>(lp);
        if(darkAppearance && header->code==NM_CUSTOMDRAW &&
           (GetWindowLong(header->hwndFrom,GWL_STYLE)&BS_TYPEMASK)==BS_AUTOCHECKBOX){
            const auto& item=*(NMCUSTOMDRAW*)lp;
            if(item.dwDrawStage==CDDS_PREPAINT){
                drawDarkCheckbox(item);
                return CDRF_SKIPDEFAULT;
            }
        }
        if((header->idFrom==210 || header->idFrom==211) &&
           (header->code==NM_CLICK || header->code==NM_RETURN)){
            LPCWSTR url=header->idFrom==210?L"https://github.com/BearCubConstellation":L"https://github.com/BearCubConstellation/JuanYing";
            if(INT_PTR(ShellExecute(hwnd,L"open",url,nullptr,nullptr,SW_SHOWNORMAL))<=32)
                MessageBox(hwnd,tr(L"无法打开链接，请检查默认浏览器设置。",L"Could not open the link. Check your default browser."),appName(),MB_ICONWARNING);
            return 0;
        }
        break;
    }
    case WM_MEASUREITEM:{
        auto& item=*(MEASUREITEMSTRUCT*)lp;
        if(item.CtlType!=ODT_COMBOBOX) break;
        item.itemHeight=s(21);
        return TRUE;
    }
    case WM_DRAWITEM:{
        const auto& item=*(DRAWITEMSTRUCT*)lp;
        if(item.CtlType==ODT_COMBOBOX) drawComboItem(item);
        else if(item.CtlType==ODT_BUTTON) drawButton(item);
        else break;
        return TRUE;
    }
    case WM_CTLCOLORLISTBOX:
    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORSTATIC:{
        if(msg==WM_CTLCOLORLISTBOX && !darkAppearance) break;
        const auto& colors=palette();
        int id=GetDlgCtrlID((HWND)lp);
        COLORREF text=(id==208 || id==savePreviewEdit)?colors.muted:colors.text;
        if(darkAppearance && (id==210 || id==211)) text=colors.accent;
        COLORREF background=msg==WM_CTLCOLORSTATIC?colors.panel:colors.field;
        SetTextColor((HDC)wp,text);
        SetBkColor((HDC)wp,background);
        SetDCBrushColor((HDC)wp,background);
        return (LRESULT)GetStockObject(DC_BRUSH);
    }

    case WM_SYSCOMMAND:
        if((wp&0xfff0)==SC_MINIMIZE && trayReady){
            ShowWindow(hwnd,SW_HIDE);
            return 0;
        }
        break;
    case WM_COMMAND:
        if(LOWORD(wp)==40) return SendMessage(hwnd,WM_SYSCOMMAND,SC_MINIMIZE,0);
        if(LOWORD(wp)==42) return SendMessage(hwnd,WM_CLOSE,0,0);
        if(LOWORD(wp)>=50 && LOWORD(wp)<=53 && !busy && IsWindowEnabled(hwnd)){
            activePage=LOWORD(wp)-50;
            if(!IsWindowVisible(hwnd)){
                ShowWindow(hwnd,SW_RESTORE);
                SetForegroundWindow(hwnd);
            }
            selectPage(activePage);
            SetFocus(GetDlgItem(hwnd,LOWORD(wp)));
            return 0;
        }
        if(((LOWORD(wp)==201 || LOWORD(wp)==appearanceBox) && HIWORD(wp)==CBN_SELCHANGE) ||
           ((LOWORD(wp)==202 || LOWORD(wp)==203 || LOWORD(wp)==206) && HIWORD(wp)==BN_CLICKED))
            changeSettings(LOWORD(wp));
        if(LOWORD(wp)==11) chooseFolder();
        if(LOWORD(wp)==12) SetWindowText(folderEdit,L"");
        if(LOWORD(wp)==13 && HIWORD(wp)==EN_CHANGE) folderChanged();
        if(LOWORD(wp)==14 && HIWORD(wp)==CBN_SELCHANGE){
            remember(L"Format",DWORD(SendMessage(formatBox,CB_GETCURSEL,0,0)));
            showSavePreview();
        }
        if(LOWORD(wp)==dateFolderCheck && HIWORD(wp)==BN_CLICKED){
            dateFoldersEnabled=IsDlgButtonChecked(home,dateFolderCheck)==BST_CHECKED;
            remember(L"DateFolders",dateFoldersEnabled);
            EnableWindow(GetDlgItem(home,dateFolderBox),dateFoldersEnabled);
            showSavePreview();
        }
        if(LOWORD(wp)==dateFolderBox && HIWORD(wp)==CBN_SELCHANGE){
            int selection=int(SendDlgItemMessage(home,dateFolderBox,CB_GETCURSEL,0,0));
            if(selection>=0){
                dateGrouping=DateGrouping(selection);
                remember(L"DateGrouping",selection+1);
                showSavePreview();
            }
        }
        if(LOWORD(wp)>=firstShortcutControl && LOWORD(wp)<endShortcutControls &&
           HIWORD(wp)==((LOWORD(wp)-firstShortcutControl)%controlsPerShortcut==0?CBN_SELCHANGE:BN_CLICKED))
            bindShortcuts(true);
        if(LOWORD(wp)==18 && !busy && IsWindowEnabled(hwnd)){
            busy=true;
            captureForeground();
            return 0;
        }
        if((LOWORD(wp)==10 || LOWORD(wp)==17) && !busy && IsWindowEnabled(hwnd)){
            singleShot=LOWORD(wp)==17;
            busy=true;
            if(windowOutline) DestroyWindow(windowOutline);
            ShowWindow(hwnd,SW_HIDE);
            if(!SetTimer(hwnd,4,120,nullptr)) SendMessage(hwnd,WM_TIMER,4,0);
        }
        return 0;
    case WM_TIMER:
        if(wp==datePreviewTimer){
            if(activePage==0) showSavePreview();
        }
        else if(wp==idleTimer){
            KillTimer(hwnd,idleTimer);
            releaseIdleResources();
        }
        else if(wp==7){
            if(updateTray()) KillTimer(hwnd,7);
        }
        else if(wp==4){
            KillTimer(hwnd,4);
            DwmFlush();
            if(!preparePreview()){
                releasePreview();
                finish(false,tr(L"无法创建选区预览。",L"Could not create the selection preview."));
                return 0;
            }
            overlay=CreateWindowEx(WS_EX_TOPMOST,L"JuanSelect",L"",WS_POPUP,
                GetSystemMetrics(SM_XVIRTUALSCREEN),GetSystemMetrics(SM_YVIRTUALSCREEN),
                GetSystemMetrics(SM_CXVIRTUALSCREEN),GetSystemMetrics(SM_CYVIRTUALSCREEN),
                nullptr,nullptr,GetModuleHandle(nullptr),nullptr);
            if(!overlay){
                releasePreview();
                finish(false,tr(L"无法打开选区窗口。",L"Could not open the selection window."));
                return 0;
            }
            ImmAssociateContext(overlay,nullptr);
            POINT cursor;
            GetCursorPos(&cursor);
            suggest(overlay,cursor);
            ShowWindow(overlay,SW_SHOW);
            SetForegroundWindow(overlay);
        }
        else if(wp==6 && recording && mouseGuard) finish(true,tr(L"滚动长时间没有进展，已恢复鼠标并停止截图。",L"No scrolling progress. Mouse control restored and capture stopped."));
        else if(wp==2){KillTimer(hwnd,2);start();}
        else if(wp==5 && recording && settling){
            KillTimer(hwnd,5);
            settling=false;
            if(!readScreen()){
                finish(true,tr(L"重新读取首屏失败。",L"Could not refresh the first frame."));
                return 0;
            }
            previous.assign(pixels,pixels+w*h);
            candidate=result=previous;
            scrollBy(1);
        }
        else if(wp==1 && recording && !settling) sample(false);
        return 0;
    case saveClick:
        if(recording && mouseGuard) finish(true);
        return 0;
    case WM_APP+3:
        if(!busy && IsWindowEnabled(hwnd)){
            ShowWindow(hwnd,SW_RESTORE);
            SetForegroundWindow(hwnd);
        }
        return 0;
    case WM_APP+1:
        if(recording && lp==WM_LBUTTONUP) finish(true);
        else if(recording && lp==WM_RBUTTONUP) finish(false);
        else if(!busy && IsWindowEnabled(hwnd)){
            if(lp==WM_LBUTTONUP){
                ShowWindow(hwnd,SW_RESTORE);
                SetForegroundWindow(hwnd);
            }else if(lp==WM_RBUTTONUP){
                HMENU menu=CreatePopupMenu();
                AppendMenu(menu,MF_STRING,10,tr(L"长截图",L"Scrolling capture"));
                AppendMenu(menu,MF_STRING,17,tr(L"截图",L"Screenshot"));
                AppendMenu(menu,MF_STRING,52,tr(L"设置",L"Settings"));
                AppendMenu(menu,MF_SEPARATOR,0,nullptr);
                AppendMenu(menu,MF_STRING,16,tr(L"退出",L"Exit"));
                POINT p;
                GetCursorPos(&p);
                SetForegroundWindow(hwnd);
                int id=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_RIGHTBUTTON,p.x,p.y,0,hwnd,nullptr);
                DestroyMenu(menu);
                PostMessage(hwnd,WM_NULL,0,0);
                if(id==16) DestroyWindow(hwnd);
                else if(id) PostMessage(hwnd,WM_COMMAND,id,0);
            }
        }
        return 0;
    case WM_HOTKEY:
        if(!recording && wp>=firstShortcut && wp<firstShortcut+shortcutCount){
            PostMessage(hwnd,WM_COMMAND,shortcuts[wp-firstShortcut].command,0);
            return 0;
        }
        if(recording && (wp<=3 || (HIWORD(lp)==VK_F8 && !LOWORD(lp)))){
            if(wp==2) finish(false);
            else if(settling) finish(true);
            else {
                releaseMouse();
                sample(true);
            }
        }
        return 0;
    case WM_ENDSESSION:
        if(wp) releaseMouse();
        return 0;
    case WM_DESTROY: Shell_NotifyIcon(NIM_DELETE,&tray); releaseMouse(); unbindShortcuts(); PostQuitMessage(0);return 0;
    }
    return DefWindowProc(hwnd,msg,wp,lp);
}

int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,LPWSTR args,int){
    if(wcscmp(args,L"--test")==0){
        if(useDarkAppearance(Appearance::system,false) || !useDarkAppearance(Appearance::system,true) ||
           useDarkAppearance(Appearance::light,true) || !useDarkAppearance(Appearance::dark,false)) return 29;
        SYSTEMTIME date{2026,12,3,23};
        const LPCWSTR expectedFolders[]={L"26-12",L"26-12-4",L"26-12-23",L"26-12\\4",L"26-12\\12-23",L"26-12\\4\\12-23"};
        for(int i=0;i<int(_countof(expectedFolders));++i)
            if(dateSubfolder(date,DateGrouping(i))!=expectedFolders[i]) return 25;
        date={2026,12,0,6};
        if(dateSubfolder(date,DateGrouping::week)!=L"26-12-1") return 26;
        date={2026,12,1,7};
        if(dateSubfolder(date,DateGrouping::week)!=L"26-12-2") return 27;
        date={2027,5,1,31};
        if(dateSubfolder(date,DateGrouping::week)!=L"27-05-6") return 28;
        if(shortcutKey(0) || shortcutKey(1)!=VK_F1 || shortcutKey(12)!=VK_F12 ||
           shortcutKey(13)!='A' || shortcutKey(38)!='Z' || shortcutKey(39)!='0' ||
           shortcutKey(48)!='9' || shortcutKey(49)) return 24;
        if(!waitingForMotion(219) || waitingForMotion(220)) return 21;
        matchedFrames=1;
        if(!waitingForMotion(159) || waitingForMotion(160)) return 22;
        backoffs=1;
        if(!waitingForMotion(379) || waitingForMotion(380)) return 23;
        matchedFrames=backoffs=0;
        if(mouseAction(WM_MOUSEWHEEL,wheelMarker)!=MouseAction::pass ||
           mouseAction(WM_MOUSEWHEEL,0)!=MouseAction::block ||
           mouseAction(WM_MOUSEMOVE,0)!=MouseAction::block ||
           mouseAction(WM_RBUTTONDOWN,0)!=MouseAction::block ||
           mouseAction(WM_LBUTTONUP,0)!=MouseAction::block ||
           mouseAction(WM_LBUTTONDOWN,0)!=MouseAction::block ||
           mouseAction(WM_LBUTTONUP,0)!=MouseAction::save ||
           mouseAction(WM_LBUTTONUP,0)!=MouseAction::block) return 19;
        movingPointer=true;
        if(mouseAction(WM_MOUSEMOVE,0)!=MouseAction::pass) return 20;
        movingPointer=false;
        w=1700; h=1580;
        area={-1700,10,0,1590};
        center={-1550,640};
        POINT next;
        if(!nextProbe(next) || next.x!=-850 || next.y!=800) return 15;
        center=next;
        if(!nextProbe(next) || !PtInRect(&area,next) || next.x<=center.x || nextProbe(next)) return 16;
        probeIndex=0;
        if(!nextProbe(next) || probeIndex!=2) return 17;
        probeIndex=0;
        matchedFrames=1;
        if(nextProbe(next)) return 18;
        matchedFrames=0;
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
        for(int unit:{80,180}){
            ceilingTicks=maxTicks;
            ticks=1;
            backoffs=0;
            lastScrollRate=steadyScrollSteps=0;
            int recoveries=0;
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
                    ++recoveries;
                }
                if(d!=step || d<=0) return 2;
                y+=d;
                appendFrame(d);
                previous=candidate;
                ticks=nextTicks(d);
            }
            finishSidebars();
            if(result!=page) return 3;
            if(unit==80 ? recoveries!=0 : recoveries==0) return 4;
        }
        ceilingTicks=maxTicks;
        lastScrollRate=steadyScrollSteps=0;
        directAlignment=false;
        confidence=700;
        if(nextTicks(80)!=1) return 5;
        h=1600;
        confidence=950;
        ticks=1;
        if(nextTicks(60)!=14 || nextTicks(10)!=30) return 6;
        ticks=17;
        ticks=17;
        if(reduceStep()!=-9 || ticks!=8 || nextTicks(480)!=8) return 7;
        if(reduceStep()!=-4 || ticks!=4 || nextTicks(600)!=4) return 8;
        h=1000;
        ticks=1;
        ceilingTicks=maxTicks;
        confidence=1000;
        directAlignment=true;
        if(nextTicks(50)!=11) return 34;
        ticks=11;
        if(nextTicks(550)!=12) return 35;
        ticks=12;
        if(nextTicks(600)!=13) return 36;
        ticks=13;
        if(nextTicks(559)!=12 || steadyScrollSteps) return 37;
        directAlignment=false;
        if(nextTicks(650)!=11 || lastScrollRate) return 38;
        w=320; h=400;
        Frame data(w*h*2);
        unsigned seed=1;
        for(auto& v:data) v=(seed=seed*1664525+1013904223);
        for(int side:{0,1,2}){
            auto frame=[&](int y){
                Frame f(data.begin()+w*y,data.begin()+w*(y+h));
                for(int row=0;row<h;++row){
                    DWORD color=(row<245 && row%30<10) || row>380 ? 0xdddddd:0x202020;
                    for(int x=0;x<72;++x){
                        DWORD pixel=x%8<4?color:0x202020;
                        if(side!=1) f[row*w+x]=pixel;
                        if(side!=0) f[row*w+w-1-x]=pixel;
                    }
                }
                return f;
            };
            previous=result=frame(0);
            for(int y:{100,200,300}){
                candidate=frame(y);
                for(int row=0;row<h;++row){
                    if(side!=1) candidate[row*w]^=0xffffff;
                    if(side!=0) candidate[row*w+w-1]^=0xffffff;
                }
                int d=displacement(previous,candidate);
                if(d!=100) return 13;
                appendFrame(d);
                previous=candidate;
            }
            finishSidebars();
            Frame first=frame(0);
            for(int y=0;y<700;++y) for(int x=0;x<w;++x){
                bool fixed=(side!=1 && x<72) || (side!=0 && x>=w-72);
                int row=y<300?y:max(300,y-300);
                if(result[y*w+x]!=(fixed?first[row*w+x]:data[y*w+x])) return 14;
            }
        }
        Frame a(data.begin(),data.begin()+w*h);
        for(int d:{0,1,73,300,350,365}){
            Frame b(data.begin()+w*d,data.begin()+w*(d+h));
            if(displacement(a,b)!=(d>360?-1:d)) return 1;
        }
        auto withBars=[&](int offset){
            Frame screen(data.begin()+offset*w,data.begin()+(offset+h)*w);
            fill_n(screen.begin(),36*w,0xdddddd);
            fill_n(screen.end()-40*w,40*w,0x202020);
            return screen;
        };
        previous=result=withBars(0);
        for(int offset:{175,350}){
            candidate=withBars(offset);
            int d=displacement(previous,candidate);
            if(d!=175) return 32;
            appendFrame(d);
            previous=candidate;
        }
        finishSidebars();
        Frame stitched(data.begin(),data.begin()+(h+350)*w);
        fill_n(stitched.begin(),36*w,0xdddddd);
        fill_n(stitched.end()-40*w,40*w,0x202020);
        if(result!=stitched) return 33;

        w=720; h=440;
        Frame list(w*850,0x101318);
        for(int row=0;row<17;++row){
            for(int y=row*50+12;y<row*50+27;++y){
                for(int x=20;x<300;++x)
                    if(x%13<6 && (y-row*50)%7<4) list[y*w+x]=0x5aa2ff;
                for(int x=470;x<690;++x){
                    unsigned value=unsigned((x/5+11*y+43*row)*2654435761u);
                    if(value>>30) list[y*w+x]=0xd0d6df;
                }
            }
        }
        Frame listStart(list.begin(),list.begin()+w*h);
        for(int d:{67,125,353}){
            Frame scrolled(list.begin()+d*w,list.begin()+(d+h)*w);
            if(displacement(listStart,scrolled)!=d) return 30;
        }
        for(int y=0;y<850;++y) fill_n(list.begin()+y*w+470,220,0x101318);
        listStart.assign(list.begin(),list.begin()+w*h);
        Frame repeated(list.begin()+67*w,list.begin()+(67+h)*w);
        if(displacement(listStart,repeated)!=-1) return 31;
        return 0;
    }
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    bool background=wcscmp(args,L"--tray")==0;
    HWND existing=FindWindow(L"JuanHome",nullptr);
    if(existing){
        if(!background){
            PostMessage(existing,WM_APP+3,0,0);
            SetForegroundWindow(existing);
        }
        return 0;
    }
    english=setting(L"English")!=0;
    DWORD savedAppearance=setting(L"Appearance");
    if(savedAppearance<=DWORD(Appearance::dark)) appearance=Appearance(savedAppearance);
    dateFoldersEnabled=setting(L"DateFolders")!=0;
    DWORD grouping=setting(L"DateGrouping");
    if(grouping && grouping<=_countof(dateGroupingLabels)) dateGrouping=DateGrouping(grouping-1);
    autoCopy=!setting(L"DisableCopy");
    notifySaved=!setting(L"DisableNotifications");
    taskbarCreated=RegisterWindowMessage(L"TaskbarCreated");
    Gdiplus::GdiplusStartupInput input;
    ULONG_PTR token;
    Gdiplus::GdiplusStartup(&token,&input,nullptr);
    WNDCLASS wc{};
    wc.hInstance=instance;
    wc.lpfnWndProc=outlineProc;
    wc.lpszClassName=outlineClass;
    RegisterClass(&wc);
    wc.lpfnWndProc=selectProc;
    wc.lpszClassName=L"JuanSelect";
    wc.hCursor=LoadCursor(nullptr,IDC_CROSS);
    wc.hbrBackground=nullptr;
    RegisterClass(&wc);
    wc.lpfnWndProc=proc;
    wc.lpszClassName=L"JuanHome";
    wc.hIcon=LoadIcon(instance,MAKEINTRESOURCE(101));
    wc.hCursor=LoadCursor(nullptr,IDC_ARROW);
    OleInitialize(nullptr);
    INITCOMMONCONTROLSEX controls{sizeof(controls),ICC_STANDARD_CLASSES|ICC_LINK_CLASS};
    InitCommonControlsEx(&controls);
    wc.hbrBackground=(HBRUSH)(COLOR_BTNFACE+1);
    RegisterClass(&wc);
    uiDpi=GetDpiForSystem();
    DWORD style=WS_POPUP|WS_SYSMENU|WS_MINIMIZEBOX|WS_CLIPCHILDREN;
    RECT work{};
    SystemParametersInfo(SPI_GETWORKAREA,0,&work,0);
    home=CreateWindow(wc.lpszClassName,appName(),style,
        work.left+(work.right-work.left-s(385))/2,work.top+(work.bottom-work.top-s(homeHeight))/2,
        s(385),s(homeHeight),nullptr,nullptr,instance,nullptr);
    refreshAppearance();
    BOOL disableTransitions=TRUE;
    DwmSetWindowAttribute(home,DWMWA_TRANSITIONS_FORCEDISABLED,&disableTransitions,sizeof(disableTransitions));
    NONCLIENTMETRICS metrics{sizeof(metrics)};
    if(SystemParametersInfoForDpi(SPI_GETNONCLIENTMETRICS,sizeof(metrics),&metrics,0,uiDpi))
        uiFont=CreateFontIndirect(&metrics.lfMessageFont);
    ImmAssociateContext(home,nullptr);
    if(background){
        bindShortcuts();
        updateTray();
    }else{
        createControls();
        ShowWindow(home,SW_SHOW);
        SetFocus(GetDlgItem(home,10));
    }
    MSG msg;
    while(GetMessage(&msg,nullptr,0,0)>0){
        if(msg.message==WM_KEYDOWN && msg.wParam==VK_RETURN &&
           (GetWindowLong(msg.hwnd,GWL_STYLE)&BS_TYPEMASK)==BS_OWNERDRAW && GetParent(msg.hwnd)==home){
            SendMessage(msg.hwnd,BM_CLICK,0,0);
            continue;
        }
        if(IsWindowVisible(home) && IsDialogMessage(home,&msg)) continue;
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }
    releaseMouse();
    releaseControlFonts();
    OleUninitialize();
    DeleteObject(uiFont);
    Gdiplus::GdiplusShutdown(token);
    return 0;
}

void createControls(){
    HINSTANCE instance=GetModuleHandle(nullptr);
    auto makeFont=[](int height,int weight,LPCWSTR face){
        return CreateFont(-s(height),0,0,0,weight,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,face);
    };
    labelFont=makeFont(12,FW_NORMAL,L"Microsoft YaHei UI");
    boldFont=makeFont(12,FW_SEMIBOLD,L"Microsoft YaHei UI");
    symbolFont=makeFont(13,FW_NORMAL,L"Segoe MDL2 Assets");
    auto control=[&](LPCWSTR type,LPCWSTR text,DWORD flags,int x,int y,int width,int height,int id,HFONT font=nullptr){
        RECT r=box(x,y,width,height);
        HWND item=CreateWindow(type,text,WS_VISIBLE|WS_CHILD|flags,r.left,r.top,r.right-r.left,r.bottom-r.top,
            home,(HMENU)INT_PTR(id),instance,nullptr);
        if(id!=13) ImmAssociateContext(item,nullptr);
        SendMessage(item,WM_SETFONT,(WPARAM)(font?font:labelFont),TRUE);
        if((flags&BS_TYPEMASK)==BS_OWNERDRAW && !lstrcmp(type,L"BUTTON"))
            SetWindowSubclass(item,buttonProc,1,0);
        if(!lstrcmp(type,L"COMBOBOX")) SetWindowSubclass(item,comboProc,1,0);
        return item;
    };
    control(L"BUTTON",L"",BS_OWNERDRAW,276,1,36,29,40);
    control(L"BUTTON",L"",BS_OWNERDRAW|WS_DISABLED,312,1,36,29,41);
    control(L"BUTTON",L"",BS_OWNERDRAW,348,1,36,29,42);
    for(int i=0;i<4;i++) control(L"BUTTON",L"",WS_TABSTOP|BS_OWNERDRAW,0,30,0,26,50+i,labelFont);
    control(L"STATIC",L"",SS_CENTERIMAGE,16,73,62,26,31);
    wchar_t folder[MAX_PATH]{};
    readFolder(folder);
    folderEdit=control(L"EDIT",folder,WS_TABSTOP|ES_AUTOHSCROLL,82,77,145,20,13);
    SendMessage(folderEdit,EM_SETLIMITTEXT,MAX_PATH-1,0);
    control(L"BUTTON",L"",WS_TABSTOP|BS_OWNERDRAW,233,73,70,26,11);
    control(L"BUTTON",L"",WS_TABSTOP|BS_OWNERDRAW,305,73,70,26,12);
    DWORD combo=WS_TABSTOP|CBS_DROPDOWNLIST|CBS_OWNERDRAWFIXED|CBS_HASSTRINGS|WS_VSCROLL;
    control(L"BUTTON",L"",BS_AUTOCHECKBOX|WS_TABSTOP,79,105,164,26,dateFolderCheck);
    HWND dateBox=control(L"COMBOBOX",L"",combo,246,105,129,190,dateFolderBox);
    SendMessage(dateBox,CB_SETITEMHEIGHT,WPARAM(-1),s(22));
    CheckDlgButton(home,dateFolderCheck,dateFoldersEnabled);
    EnableWindow(dateBox,dateFoldersEnabled);
    control(L"STATIC",L"",SS_CENTERIMAGE,16,formatY,62,26,32);
    formatBox=control(L"COMBOBOX",L"",combo,79,formatY,98,160,14);
    SendMessage(formatBox,CB_SETITEMHEIGHT,WPARAM(-1),s(22));
    for(auto& fmt:formats) SendMessage(formatBox,CB_ADDSTRING,0,(LPARAM)fmt.title);
    DWORD format=setting(L"Format");
    SendMessage(formatBox,CB_SETCURSEL,format<4?format:0,0);
    control(L"EDIT",L"",WS_TABSTOP|ES_READONLY|ES_AUTOHSCROLL,39,savePreviewY+1,336,18,savePreviewEdit);

    control(L"STATIC",L"",SS_CENTERIMAGE,16,79,142,22,200,uiFont);
    HWND language=control(L"COMBOBOX",L"",combo,16,107,135,105,201,uiFont);
    SendMessage(language,CB_SETITEMHEIGHT,WPARAM(-1),s(21));
    SendMessage(language,CB_ADDSTRING,0,(LPARAM)L"简体中文");
    SendMessage(language,CB_ADDSTRING,0,(LPARAM)L"English");
    SendMessage(language,CB_SETCURSEL,english,0);
    control(L"STATIC",L"",SS_CENTERIMAGE,16,134,142,22,appearanceLabel,uiFont);
    HWND appearanceControl=control(L"COMBOBOX",L"",combo,16,158,135,100,appearanceBox,uiFont);
    SendMessage(appearanceControl,CB_SETITEMHEIGHT,WPARAM(-1),s(21));
    control(L"BUTTON",L"",BS_AUTOCHECKBOX|WS_TABSTOP,178,70,196,24,202,uiFont);
    control(L"BUTTON",L"",BS_AUTOCHECKBOX|WS_TABSTOP,178,98,196,24,203,uiFont);
    control(L"BUTTON",L"",BS_AUTOCHECKBOX|WS_TABSTOP,178,126,196,24,206,uiFont);
    CheckDlgButton(home,202,startsAtLogin());
    CheckDlgButton(home,203,autoCopy);
    CheckDlgButton(home,206,notifySaved);

    control(L"STATIC",L"",SS_RIGHT|SS_CENTERIMAGE,240,99,129,21,208);
    control(L"STATIC",L"",SS_CENTERIMAGE,16,70,354,24,209,boldFont);
    control(WC_LINK,L"<a id=\"github\">BearCubConstellation</a>  ·  MIT License",WS_TABSTOP,16,101,220,23,210);
    control(WC_LINK,L"<a id=\"github\">https://github.com/BearCubConstellation/JuanYing</a>",WS_TABSTOP,16,129,354,23,211);
    if(darkAppearance) updateLinkColors();

    for(int row=0;row<shortcutCount;++row){
        const auto& shortcut=shortcuts[row];
        int y=63+row*29,id=shortcutControl(row);
        control(L"STATIC",L"",SS_CENTERIMAGE,15,y,96,26,shortcut.label);
        control(L"BUTTON",L"Ctrl",BS_AUTOCHECKBOX|WS_TABSTOP,112,y,49,26,id+1);
        control(L"BUTTON",L"Alt",BS_AUTOCHECKBOX|WS_TABSTOP,165,y,44,26,id+2);
        control(L"BUTTON",L"Shift",BS_AUTOCHECKBOX|WS_TABSTOP,217,y,55,26,id+3);
        HWND keyBox=control(L"COMBOBOX",L"",combo,282,y,88,230,id);
        SendMessage(keyBox,CB_SETITEMHEIGHT,WPARAM(-1),s(22));
        SendMessage(keyBox,CB_ADDSTRING,0,(LPARAM)L"关闭");
        for(int n=1;shortcutKey(n);n++){
            wchar_t name[16];
            if(n<=12) swprintf_s(name,L"F%d",n);
            else swprintf_s(name,L"%c",shortcutKey(n));
            SendMessage(keyBox,CB_ADDSTRING,0,(LPARAM)name);
        }
        DWORD mods=setting(shortcut.modifiers),key=setting(shortcut.key);
        CheckDlgButton(home,id+1,(mods&MOD_CONTROL)!=0);
        CheckDlgButton(home,id+2,(mods&MOD_ALT)!=0);
        CheckDlgButton(home,id+3,(mods&MOD_SHIFT)!=0);
        SendMessage(keyBox,CB_SETCURSEL,shortcutKey(int(key))?key:0,0);
    }
    shortcutStatus=control(L"STATIC",L"",SS_RIGHT|SS_CENTERIMAGE,15,148,355,19,37,uiFont);
    control(L"BUTTON",L"",BS_OWNERDRAW|WS_TABSTOP,233,captureButtonY,70,26,10);
    control(L"BUTTON",L"",BS_OWNERDRAW|WS_TABSTOP,305,captureButtonY,70,26,17);
    translateHome();
    selectPage(activePage);
}
