// Velkyns Mouse 2.0.0 - instalador próprio (visual dark, feito do zero)
// Instala por usuario em %LOCALAPPDATA%\VelkynsMouse, sem admin.
// Se executado como "Desinstalar.exe" (ou /uninstall), desinstala com a mesma cara.
#define WINVER 0x0A00
#define _WIN32_WINNT 0x0A00
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <windowsx.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <gdiplus.h>

#include <dwmapi.h>
// titulo escuro do Windows (sem barra branca quebrando o visual)
static void DarkTitle(HWND h){
    BOOL on=TRUE;
    if(FAILED(DwmSetWindowAttribute(h,20,&on,sizeof(on))))
        DwmSetWindowAttribute(h,19,&on,sizeof(on));
}
#include <string>
#include <vector>
#include <algorithm>
#include <cmath>
using namespace Gdiplus;
static const wchar_t* VERSION = L"2.0.0";
static HINSTANCE g_inst=nullptr; static HWND g_hwnd=nullptr;
static int g_page=0;          // 0 boas-vindas/opcoes, 1 instalando, 2 concluido, 3 desinstalar
static double g_progress=0;   // 0..1 animado
static int g_step=0;
static bool g_optDesktop=true, g_optAutostart=false, g_optOpen=true;
static bool g_uninstall=false, g_failed=false;
static int g_hover=-1;
static const int W=680, H=470;
static Color Accent(int a=255){ return Color(a,184,167,255); }   // lavanda #B8A7FF
static Color CBg(int a=255){ return Color(a,16,17,22); }
static Color CSurf(int a=255){ return Color(a,27,29,39); }
static Color CElev(int a=255){ return Color(a,36,38,51); }
static Color CLine(int a=255){ return Color(a,50,53,68); }
static Color CText(int a=255){ return Color(a,243,242,248); }
static Color CSub(int a=255){ return Color(a,173,176,196); }

static std::wstring Known(int csidl){ wchar_t p[MAX_PATH]; SHGetFolderPathW(nullptr,csidl,nullptr,0,p); return p; }
static std::wstring InstallDir(){ return Known(CSIDL_LOCAL_APPDATA)+L"\\VelkynsMouse"; }
static bool WriteResource(int id,const std::wstring& dest){
    HRSRC r=FindResourceW(nullptr,MAKEINTRESOURCEW(id),RT_RCDATA); if(!r) return false;
    HGLOBAL h=LoadResource(nullptr,r); DWORD sz=SizeofResource(nullptr,r);
    void* data=LockResource(h); if(!data) return false;
    HANDLE f=CreateFileW(dest.c_str(),GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(f==INVALID_HANDLE_VALUE) return false;
    DWORD written=0; WriteFile(f,data,sz,&written,nullptr); CloseHandle(f);
    return written==sz;
}
static void Shortcut(const std::wstring& lnk,const std::wstring& target){
    IShellLinkW* sl=nullptr;
    if(SUCCEEDED(CoCreateInstance(CLSID_ShellLink,nullptr,CLSCTX_INPROC_SERVER,IID_IShellLinkW,(void**)&sl))){
        sl->SetPath(target.c_str());
        sl->SetWorkingDirectory(target.substr(0,target.find_last_of(L"\\/")).c_str());
        sl->SetDescription(L"Velkyns Mouse");
        IPersistFile* pf=nullptr;
        if(SUCCEEDED(sl->QueryInterface(IID_IPersistFile,(void**)&pf))){ pf->Save(lnk.c_str(),TRUE); pf->Release(); }
        sl->Release();
    }
}
static void RegStr(const wchar_t* sub,const wchar_t* name,const std::wstring& v){
    HKEY k; if(RegCreateKeyExW(HKEY_CURRENT_USER,sub,0,nullptr,0,KEY_SET_VALUE,nullptr,&k,nullptr)==ERROR_SUCCESS){
        RegSetValueExW(k,name,0,REG_SZ,(BYTE*)v.c_str(),(DWORD)((v.size()+1)*2)); RegCloseKey(k); }
}
static void CloseApp(){
    HWND app=FindWindowW(L"VelkynsMouse",nullptr);
    if(app){ PostMessageW(app,WM_DESTROY,0,0); Sleep(700); }
}
// passos reais da instalacao, executados um a um com a barra animada
static bool InstallStep(int step){
    std::wstring dir=InstallDir();
    wchar_t self[MAX_PATH]; GetModuleFileNameW(nullptr,self,MAX_PATH);
    switch(step){
    case 0: CreateDirectoryW(dir.c_str(),nullptr); CloseApp(); return true;
    case 1: return WriteResource(101,dir+L"\\VelkynsMouse.exe");
    case 2: WriteResource(102,dir+L"\\README.md");
            CopyFileW(self,(dir+L"\\Desinstalar.exe").c_str(),FALSE); return true;
    case 3: { std::wstring start=Known(CSIDL_PROGRAMS)+L"\\Velkyns Mouse";
              CreateDirectoryW(start.c_str(),nullptr);
              Shortcut(start+L"\\Velkyns Mouse.lnk",dir+L"\\VelkynsMouse.exe");
              Shortcut(start+L"\\Desinstalar.lnk",dir+L"\\Desinstalar.exe");
              if(g_optDesktop) Shortcut(Known(CSIDL_DESKTOPDIRECTORY)+L"\\Velkyns Mouse.lnk",dir+L"\\VelkynsMouse.exe");
              return true; }
    case 4: { const wchar_t* un=L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\VelkynsMouse";
              RegStr(un,L"DisplayName",L"Velkyns Mouse");
              RegStr(un,L"DisplayVersion",VERSION);
              RegStr(un,L"UninstallString",L"\""+dir+L"\\Desinstalar.exe\"");
              RegStr(un,L"DisplayIcon",dir+L"\\VelkynsMouse.exe");
              RegStr(un,L"Publisher",L"Velkyns");
              if(g_optAutostart){
                  HKEY k; if(RegOpenKeyExW(HKEY_CURRENT_USER,L"Software\\Microsoft\\Windows\\CurrentVersion\\Run",0,KEY_SET_VALUE,&k)==ERROR_SUCCESS){
                      std::wstring v=L"\""+dir+L"\\VelkynsMouse.exe\"";
                      RegSetValueExW(k,L"VelkynsMouse",0,REG_SZ,(BYTE*)v.c_str(),(DWORD)((v.size()+1)*2));
                      RegCloseKey(k); }
              }
              return true; }
    }
    return true;
}
static void DoUninstall(){
    std::wstring dir=InstallDir();
    wchar_t self[MAX_PATH]; GetModuleFileNameW(nullptr,self,MAX_PATH);
    CloseApp();
    DeleteFileW((Known(CSIDL_DESKTOPDIRECTORY)+L"\\Velkyns Mouse.lnk").c_str());
    std::wstring start=Known(CSIDL_PROGRAMS)+L"\\Velkyns Mouse";
    DeleteFileW((start+L"\\Velkyns Mouse.lnk").c_str());
    DeleteFileW((start+L"\\Desinstalar.lnk").c_str());
    RemoveDirectoryW(start.c_str());
    HKEY k; if(RegOpenKeyExW(HKEY_CURRENT_USER,L"Software\\Microsoft\\Windows\\CurrentVersion\\Run",0,KEY_SET_VALUE,&k)==ERROR_SUCCESS){
        RegDeleteValueW(k,L"VelkynsMouse"); RegCloseKey(k); }
    RegDeleteKeyW(HKEY_CURRENT_USER,L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\VelkynsMouse");
    DeleteFileW((dir+L"\\VelkynsMouse.exe").c_str());
    DeleteFileW((dir+L"\\README.md").c_str());
    std::wstring bat=L"cmd /c ping 127.0.0.1 -n 2 >nul & del \""+std::wstring(self)+L"\" & rmdir \""+dir+L"\"";
    STARTUPINFOW si={sizeof(si)}; PROCESS_INFORMATION pi={};
    CreateProcessW(nullptr,(LPWSTR)bat.c_str(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,nullptr,&si,&pi);
}

// ---------------- desenho ----------------
static GraphicsPath* RoundRect(float x,float y,float w,float h,float r){
    auto* p=new GraphicsPath(); r=std::min(r,std::min(w,h)/2);
    p->AddArc(x,y,r*2,r*2,180,90); p->AddArc(x+w-r*2,y,r*2,r*2,270,90);
    p->AddArc(x+w-r*2,y+h-r*2,r*2,r*2,0,90); p->AddArc(x,y+h-r*2,r*2,r*2,90,90); p->CloseFigure(); return p;
}
static void Text(Graphics& g,const std::wstring& t,float size,FontStyle style,Color col,RectF r,
                 StringAlignment align=StringAlignmentNear){
    FontFamily ff(L"Segoe UI"); Font font(&ff,size,style,UnitPixel);
    SolidBrush br(col); StringFormat sf;
    sf.SetAlignment(align); sf.SetLineAlignment(StringAlignmentCenter);
    g.DrawString(t.c_str(),-1,&font,r,&sf,&br);
}
struct Btn{ float x,y,w,h; std::wstring label; int id; bool primary; };
static std::vector<Btn> g_btns;
static void DrawButton(Graphics& g,const Btn& b,bool hover){
    GraphicsPath* p=RoundRect(b.x,b.y,b.w,b.h,13);
    if(b.primary){
        SolidBrush br(hover?Color(255,62,52,94):Color(255,52,43,89)); g.FillPath(&br,p);
        Pen pen(Accent(255),1.2f); g.DrawPath(&pen,p);
    } else {
        SolidBrush br(hover?Color(255,44,46,62):CElev()); g.FillPath(&br,p);
        Pen pen(CLine(),1.0f); g.DrawPath(&pen,p);
    }
    delete p;
    Text(g,b.label,15,FontStyleBold,b.primary?Accent():CText(),RectF(b.x,b.y,b.w,b.h),StringAlignmentCenter);
}
static void DrawCheck(Graphics& g,float x,float y,const std::wstring& label,bool on,bool hover){
    GraphicsPath* box=RoundRect(x,y,24,24,7);
    if(on){ SolidBrush br(Color(255,52,43,89)); g.FillPath(&br,box);
        Pen pen(Accent(255),1.2f); g.DrawPath(&pen,box); }
    else { SolidBrush br(hover?Color(255,44,46,62):CElev()); g.FillPath(&br,box);
        Pen pen(CLine(),1.0f); g.DrawPath(&pen,box); }
    delete box;
    if(on) Text(g,L"✓",16,FontStyleBold,Accent(),RectF(x,y,24,24),StringAlignmentCenter);
    Text(g,label,15,FontStyleRegular,CText(),RectF(x+38,y-2,460,28));
}
static void Paint(HWND hwnd){
    RECT rc; GetClientRect(hwnd,&rc);
    HDC dc=GetDC(hwnd); HDC mem=CreateCompatibleDC(dc);
    HBITMAP hb=CreateCompatibleBitmap(dc,rc.right,rc.bottom);
    HGDIOBJ old=SelectObject(mem,hb);
    {
        Graphics g(mem); g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(TextRenderingHintAntiAlias);
        SolidBrush bg(CBg()); g.FillRectangle(&bg,0,0,W,H);
        // logo V no quadrado lavanda escuro, como na referência
        GraphicsPath* lp=RoundRect(64,44,72,72,20);
        SolidBrush lg(Color(255,52,43,89)); g.FillPath(&lg,lp);
        Pen lpen(CLine(),1.0f); g.DrawPath(&lpen,lp); delete lp;
        { PointF v[]={PointF(78,64),PointF(100,98),PointF(122,64),PointF(110,64),PointF(100,80),PointF(90,64)};
          SolidBrush vf(Accent()); g.FillPolygon(&vf,v,6); }
        Color text=CText(), sub=CSub();
        g_btns.clear();
        if(g_page==3){ // desinstalar
            Text(g,L"Desinstalar o Velkyns Mouse?",27,FontStyleBold,text,RectF(160,52,480,40));
            Text(g,L"Suas configurações e perfis serão mantidos\npara uma futura reinstalação.",15,FontStyleRegular,sub,RectF(160,98,480,48));
            g_btns.push_back({W-330,H-84,150,46,L"Cancelar",2,false});
            g_btns.push_back({W-166,H-84,150,46,L"Desinstalar",3,true});
        } else if(g_page==0){
            Text(g,L"Velkyns Mouse",32,FontStyleBold,text,RectF(160,48,460,44));
            Text(g,L"Versão "+std::wstring(VERSION)+L"  ·  central do seu KNUP KP-MU021",
                 15,FontStyleRegular,sub,RectF(160,94,480,26));
            // painel de prévia como na visão geral
            float dx=64,dy=142,dw=W-128,dh=84;
            GraphicsPath* dp=RoundRect(dx,dy,dw,dh,16);
            LinearGradientBrush dg(PointF(dx,dy),PointF(dx+dw,dy+dh),Color(255,39,36,60),CSurf());
            g.FillPath(&dg,dp);
            Pen dpen(CLine(),1.0f); g.DrawPath(&dpen,dp); delete dp;
            { float mx=dx+52,my=dy+10,mw=42,mh=64;
              GraphicsPath* mp=RoundRect(mx,my,mw,mh,20);
              LinearGradientBrush mg(PointF(mx,my),PointF(mx+mw,my+mh),Color(255,98,102,121),Color(255,23,25,34));
              g.FillPath(&mg,mp); delete mp;
              GraphicsPath* wp=RoundRect(mx+mw/2-3,my+9,6,15,3);
              SolidBrush wf(Accent()); g.FillPath(&wf,wp); delete wp;
              LinearGradientBrush rgb(PointF(mx,0),PointF(mx+mw,0),Color(255,104,224,229),Color(255,255,200,132));
              Color rc[]={Color(255,104,224,229),Color(255,136,169,255),Color(255,167,149,255),Color(255,255,200,132)};
              REAL rp2[]={0,0.33f,0.65f,1}; rgb.SetInterpolationColors(rc,rp2,4);
              Pen rp(&rgb,3.5f); rp.SetLineCap(LineCapRound,LineCapRound,DashCapRound);
              GraphicsPath strip; strip.AddArc(mx+3,my+mh-18,mw-6,26.0f,15.0f,150.0f);
              g.DrawPath(&rp,&strip); }
            Text(g,L"KNUP KP-MU021",17,FontStyleBold,text,RectF(dx+116,dy+14,360,24));
            Text(g,L"7 botões  ·  7.200 DPI  ·  RGB  ·  USB com fio",14,FontStyleRegular,sub,RectF(dx+116,dy+44,420,22));
            Text(g,L"Perfis por jogo, botões laterais, macros e sensibilidade. Instala só para você, em:",14.5f,FontStyleRegular,sub,RectF(64,238,W-128,24));
            Text(g,InstallDir(),14.5f,FontStyleBold,text,RectF(64,262,W-128,24));
            DrawCheck(g,64,306,L"Criar atalho na área de trabalho",g_optDesktop,g_hover==10);
            DrawCheck(g,64,344,L"Iniciar junto com o Windows",g_optAutostart,g_hover==11);
            DrawCheck(g,64,382,L"Abrir o Velkyns Mouse ao terminar",g_optOpen,g_hover==12);
            g_btns.push_back({W-330,H-84,150,46,L"Cancelar",2,false});
            g_btns.push_back({W-166,H-84,150,46,L"Instalar",1,true});
        } else if(g_page==1){
            Text(g,L"Instalando…",30,FontStyleBold,text,RectF(160,54,460,42));
            const wchar_t* steps[5]={L"Preparando a pasta",L"Copiando o Velkyns Mouse",
                L"Guardando o desinstalador",L"Criando atalhos",L"Registrando no Windows"};
            Text(g,g_failed?L"Algo deu errado. Feche o app se ele estiver aberto e tente de novo."
                           :steps[std::min(g_step,4)],
                 15.5f,FontStyleRegular,sub,RectF(160,102,480,26));
            float bx=64,by=250,bw=W-128,bh=16;
            GraphicsPath* track=RoundRect(bx,by,bw,bh,8);
            SolidBrush tb(CElev()); g.FillPath(&tb,track); delete track;
            if(g_progress>0.005){
                GraphicsPath* fill=RoundRect(bx,by,(float)(bw*g_progress),bh,8);
                SolidBrush fb(Accent());
                g.FillPath(&fb,fill); delete fill;
                SolidBrush glow(Color(90,184,167,255));
                g.FillEllipse(&glow,bx+(float)(bw*g_progress)-8,by-4,16.0f,24.0f);
            }
            wchar_t pct[16]; swprintf(pct,16,L"%d%%",(int)(g_progress*100));
            Text(g,pct,17,FontStyleBold,Accent(255),RectF(bx,by+28,bw,26),StringAlignmentCenter);
            if(g_failed) g_btns.push_back({W-166,H-84,150,46,L"Fechar",2,true});
        } else if(g_page==4){ // desinstalado
            Text(g,L"Desinstalado.",32,FontStyleBold,text,RectF(160,52,460,44));
            Text(g,L"O Velkyns Mouse foi removido. Suas configurações ficaram guardadas.",15.5f,FontStyleRegular,sub,RectF(160,100,500,26));
            Text(g,L"Até logo!",15.5f,FontStyleRegular,text,RectF(64,190,W-128,28));
            g_btns.push_back({W-166,H-84,150,46,L"Concluir",4,true});
        } else { // concluido
            Text(g,L"Tudo pronto!",32,FontStyleBold,text,RectF(160,52,460,44));
            Text(g,L"O app já está instalado e do seu jeito.",15.5f,FontStyleRegular,sub,RectF(160,100,480,26));
            const wchar_t* tips[4]={
                L"\u2022  Os perfis trocam sozinhos quando o jogo abre.",
                L"\u2022  Clique numa linha para trocar a ação do botão lateral.",
                L"\u2022  DPI e cor do RGB ficam no botão físico do mouse.",
                L"\u2022  Fechar a janela manda o app para a bandeja; sair é pelo menu dela."};
            for(int i=0;i<4;i++)
                Text(g,tips[i],15.5f,FontStyleRegular,text,RectF(64,190+i*38,W-128,28));
            g_btns.push_back({W-166,H-84,150,46,L"Concluir",4,true});
        }
        for(size_t i=0;i<g_btns.size();i++) DrawButton(g,g_btns[i],g_hover==(int)i);
        Text(g,L"Velkyns Mouse "+std::wstring(VERSION)+L" — central de configurações do KP-MU021",
             12,FontStyleRegular,Color(255,130,134,156),RectF(64,H-52,380,20));
    }
    BitBlt(dc,0,0,rc.right,rc.bottom,mem,0,0,SRCCOPY);
    SelectObject(mem,old); DeleteObject(hb); DeleteDC(mem); ReleaseDC(hwnd,dc);
}
static int HitTest(POINT pt){
    for(size_t i=0;i<g_btns.size();i++){ auto& b=g_btns[i];
        if(pt.x>=b.x&&pt.x<=b.x+b.w&&pt.y>=b.y&&pt.y<=b.y+b.h) return (int)i; }
    if(g_page==0){
        if(pt.x>=64&&pt.x<=520&&pt.y>=306&&pt.y<=330) return 10;
        if(pt.x>=64&&pt.x<=520&&pt.y>=344&&pt.y<=368) return 11;
        if(pt.x>=64&&pt.x<=520&&pt.y>=382&&pt.y<=406) return 12;
    }
    return -1;
}
static LRESULT CALLBACK WndProc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp){
    switch(msg){
    case WM_CREATE: SetTimer(hwnd,1,16,nullptr); return 0;
    case WM_TIMER:
        if(g_page==1 && !g_failed){
            double target=(g_step+1)/5.0;
            g_progress += (target-g_progress)*0.10;
            if(target-g_progress<0.02){
                if(g_step<5){ if(!InstallStep(g_step)) g_failed=true; g_step++; }
                if(g_step>=5 && g_progress>0.97){ g_progress=1; g_page=2; }
            }
            InvalidateRect(hwnd,nullptr,FALSE);
        }
        return 0;
    case WM_PAINT: { PAINTSTRUCT ps; BeginPaint(hwnd,&ps); Paint(hwnd); EndPaint(hwnd,&ps); return 0; }
    case WM_ERASEBKGND: return 1;
    case WM_MOUSEMOVE: { POINT pt={GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};
        int h=HitTest(pt);
        if(h!=g_hover){ g_hover=h; InvalidateRect(hwnd,nullptr,FALSE); }
        SetCursor(LoadCursorW(nullptr,h>=0?IDC_HAND:IDC_ARROW));
        return 0; }
    case WM_LBUTTONDOWN: { POINT pt={GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};
        int h=HitTest(pt);
        if(h==10) g_optDesktop=!g_optDesktop;
        else if(h==11) g_optAutostart=!g_optAutostart;
        else if(h==12) g_optOpen=!g_optOpen;
        else if(h>=0 && h<(int)g_btns.size()){
            int id=g_btns[h].id;
            if(id==1){ g_page=1; g_step=0; g_progress=0; g_failed=false; }
            else if(id==2) DestroyWindow(hwnd);
            else if(id==3){ DoUninstall(); g_page=4; }
            else if(id==4){
                if(!g_uninstall && g_optOpen)
                    ShellExecuteW(nullptr,L"open",(InstallDir()+L"\\VelkynsMouse.exe").c_str(),
                                  nullptr,InstallDir().c_str(),SW_SHOWNORMAL);
                DestroyWindow(hwnd);
            }
        }
        InvalidateRect(hwnd,nullptr,FALSE);
        return 0; }
    case WM_CLOSE: if(g_page!=1||g_failed) DestroyWindow(hwnd); return 0;
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(hwnd,msg,wp,lp);
}
int WINAPI wWinMain(HINSTANCE inst,HINSTANCE,LPWSTR cmd,int){
    g_inst=inst;
    CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    GdiplusStartupInput gsi; ULONG_PTR token; GdiplusStartup(&token,&gsi,nullptr);
    wchar_t self[MAX_PATH]; GetModuleFileNameW(nullptr,self,MAX_PATH);
    g_uninstall = wcsstr(cmd,L"/uninstall")!=nullptr ||
                  std::wstring(self).find(L"Desinstalar")!=std::wstring::npos;
    if(g_uninstall) g_page=3;
    if(wcsstr(cmd,L"/silent")!=nullptr && !g_uninstall){
        // atualização silenciosa: instala preservando config (fica em %APPDATA%)
        bool ok=true;
        for(int i=0;i<5;i++) ok=InstallStep(i)&&ok;
        if(ok && wcsstr(cmd,L"/reopen")!=nullptr)
            ShellExecuteW(nullptr,L"open",(InstallDir()+L"\\VelkynsMouse.exe").c_str(),
                          nullptr,InstallDir().c_str(),SW_SHOWNORMAL);
        GdiplusShutdown(token); CoUninitialize();
        return ok?0:1;
    }
    WNDCLASSW wc={}; wc.lpfnWndProc=WndProc; wc.hInstance=inst;
    wc.hCursor=LoadCursorW(nullptr,IDC_ARROW); wc.lpszClassName=L"VelkynsMouseInstaller";
    wc.hIcon=LoadIconW(inst,MAKEINTRESOURCEW(1));
    RegisterClassW(&wc);
    int sw=GetSystemMetrics(SM_CXSCREEN), sh=GetSystemMetrics(SM_CYSCREEN);
    g_hwnd=CreateWindowExW(0,L"VelkynsMouseInstaller",
        g_uninstall?L"Velkyns Mouse — Desinstalar":L"Velkyns Mouse — Instalação",
        WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU,(sw-W-16)/2,(sh-H-39)/2,W+16,H+39,
        nullptr,nullptr,inst,nullptr);
    DarkTitle(g_hwnd);
    RECT cr,wr; GetClientRect(g_hwnd,&cr); GetWindowRect(g_hwnd,&wr);
    SetWindowPos(g_hwnd,nullptr,(sw-(W+(wr.right-wr.left-cr.right)))/2,
                 (sh-(H+(wr.bottom-wr.top-cr.bottom)))/2,
                 W+(wr.right-wr.left-cr.right),H+(wr.bottom-wr.top-cr.bottom),SWP_NOZORDER);
    ShowWindow(g_hwnd,SW_SHOW); SetForegroundWindow(g_hwnd);
    MSG m; while(GetMessageW(&m,nullptr,0,0)>0){ TranslateMessage(&m); DispatchMessageW(&m); }
    GdiplusShutdown(token); CoUninitialize();
    return 0;
}
