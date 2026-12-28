// Velkyns Mouse 2.0.0 - configurador autoral para o Knup KP-MU021
// C++ nativo Win32 + GDI+. DPI/RGB do mouse sao físicos (botão do mouse);
// este app cuida de perfis por programa, botões laterais, macros,
// sensibilidade fina e rodinha. Sem NSIS, sem framework pesado.
#define WINVER 0x0A00
#define _WIN32_WINNT 0x0A00
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <windowsx.h>
#include <shellapi.h>
#include <shlobj.h>
#include <psapi.h>
#include <winhttp.h>
#include <bcrypt.h>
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
#include <thread>
#include <atomic>
using namespace Gdiplus;

static const wchar_t* VERSION = L"2.0.0";
static const wchar_t* UPDATE_API = L"api.github.com";
static const wchar_t* UPDATE_PATH = L"/repos/eVelkyns/velkyns-mouse/releases/latest";

// ---------- modelo ----------
struct Profile {
    std::wstring name = L"Padrão";
    std::wstring process;          // exe que ativa o perfil (vazio = manual)
    int side1 = 5;                 // índice em ACTIONS
    int side2 = 3;
    std::wstring macroName = L"Combo rápido";
    std::wstring macroSteps = L"4,150,ctrl"; // tecla,atrasoMs,tecla...
    int sensitivity = 13;          // 1..20 (velocidade do ponteiro do Windows)
    int wheel = 0;                 // 0 padrão, 1 volume, 2 zoom, 3 pagina
};
struct Action { const wchar_t* label; int vk; }; // vk -1 = macro, 0 = nada
static const Action ACTIONS[] = {
    {L"Nada",0},{L"Tecla 1",'1'},{L"Tecla 2",'2'},{L"Ctrl",VK_CONTROL},
    {L"Shift",VK_SHIFT},{L"Tecla 4",'4'},{L"Tecla 5",'5'},{L"Espaço",VK_SPACE},
    {L"Q",'Q'},{L"E",'E'},{L"R",'R'},{L"F",'F'},{L"Tab",VK_TAB},
    {L"Esc",VK_ESCAPE},{L"Alt",VK_MENU},{L"Macro do perfil",-1},
};
static const int NACTIONS = sizeof(ACTIONS)/sizeof(ACTIONS[0]);
static const wchar_t* WHEEL_MODES[] = {L"Trocar de arma (padrão)",L"Volume",L"Zoom (Ctrl + rodinha)",L"Página acima/abaixo"};

static std::vector<Profile> g_profiles;
static int g_active = 0;           // perfil aplicado agora
static int g_selected = 0;         // perfil aberto na tela
static int g_page = 0;             // 0 Visão geral 1 Sensibilidade 2 Botões 3 Iluminação 4 Perfis 5 Configurações
static int g_dpiRef = 2;           // nível de DPI de referência visual (1600)
static int g_rgbRef = 0;           // efeito RGB de referência visual
static bool g_autoProfile = true;
static int g_updateMode = 1;       // 0 desligado 1 só avisar 2 automático
static std::wstring g_updateMsg; // so a thread da interface escreve/le
static std::atomic<bool> g_updateBusy{false};
static int g_origSpeed = 10;
static HINSTANCE g_inst=nullptr; static HWND g_hwnd=nullptr;
static HHOOK g_hook=nullptr;
static NOTIFYICONDATAW g_tray={};
static bool g_trayAdded=false;
static float g_scale=1.0f;
static int g_hover=-1;              // chave id*100+arg sob o cursor
static float g_hoverAmt=0;          // 0..1 subida suave do hover
static int g_press=-1; static float g_pressAmt=0;
static float g_navPillY=-1, g_navPillTY=0;       // pilula da aba deslizando
static float g_profPillX=-1, g_profPillW=0, g_profPillTX=0, g_profPillTW=0;
static float g_trans=1;             // transicao de pagina/perfil 0..1
static float g_sideGlow[2]={0,0};   // botao lateral fisico acendendo
static float g_wheelGlow=0;
static float g_sensShown=-1;        // sensibilidade exibida (anima ate o valor)
static bool g_dragSens=false;
static float EaseOut(float t){ return 1-powf(1-t,3); }
static float Lerp(float a,float b,float t){ return a+(b-a)*t; }
static Color Mix(Color a,Color b,float t){
    return Color((int)Lerp(a.GetAlpha(),b.GetAlpha(),t),(int)Lerp(a.GetRed(),b.GetRed(),t),
                 (int)Lerp(a.GetGreen(),b.GetGreen(),t),(int)Lerp(a.GetBlue(),b.GetBlue(),t));
}
static void StartAnim(){ if(g_hwnd) SetTimer(g_hwnd,3,16,nullptr); }

static Color Bone(int a=255){ return Color(a,237,234,227); }
static Color Muted(int a=255){ return Color(a,143,140,132); }
static Color Violet(int a=255){ return Color(a,167,139,250); }
static Color LineC(int a=255){ return Color(a,27,27,33); }

// ---------- util ----------
static std::wstring Known(int csidl){ wchar_t p[MAX_PATH]; SHGetFolderPathW(nullptr,csidl,nullptr,0,p); return p; }
static std::wstring ConfigDir(){ return Known(CSIDL_APPDATA)+L"\\VelkynsMouse"; }
static std::wstring ConfigPath(){ return ConfigDir()+L"\\config.json"; }
static std::string ToUtf8(const std::wstring& w){
    if(w.empty()) return "";
    int n=WideCharToMultiByte(CP_UTF8,0,w.c_str(),-1,nullptr,0,nullptr,nullptr);
    std::string s(n-1,0); WideCharToMultiByte(CP_UTF8,0,w.c_str(),-1,&s[0],n,nullptr,nullptr); return s;
}
static std::wstring FromUtf8(const std::string& s){
    if(s.empty()) return L"";
    int n=MultiByteToWideChar(CP_UTF8,0,s.c_str(),-1,nullptr,0);
    std::wstring w(n-1,0); MultiByteToWideChar(CP_UTF8,0,s.c_str(),-1,&w[0],n); return w;
}
static std::wstring Lower(std::wstring s){ for(auto&c:s) c=towlower(c); return s; }
static std::wstring JsonEsc(const std::wstring& s){
    std::wstring o; for(wchar_t c:s){ if(c==L'"'||c==L'\\') o+=L'\\'; o+=c; } return o;
}
// extrai "chave": "valor" ou número de um trecho
static std::wstring JsonStr(const std::wstring& t,const wchar_t* key){
    std::wstring k=std::wstring(L"\"")+key+L"\"";
    size_t p=t.find(k); if(p==std::wstring::npos) return L"";
    p=t.find(L':',p+k.size()); if(p==std::wstring::npos) return L"";
    p=t.find(L'"',p); if(p==std::wstring::npos) return L"";
    std::wstring o; for(size_t i=p+1;i<t.size();i++){
        if(t[i]==L'\\'&&i+1<t.size()){ o+=t[++i]; continue; }
        if(t[i]==L'"') break; o+=t[i];
    } return o;
}
static int JsonInt(const std::wstring& t,const wchar_t* key,int def){
    std::wstring k=std::wstring(L"\"")+key+L"\"";
    size_t p=t.find(k); if(p==std::wstring::npos) return def;
    p=t.find(L':',p+k.size()); if(p==std::wstring::npos) return def;
    return _wtoi(t.c_str()+p+1);
}
static Profile DefaultProfile(){
    Profile d; d.name=L"Padrão"; d.process=L"";
    d.side1=0; d.side2=0; d.wheel=0; d.sensitivity=10; // sem remapeamento, neutro
    d.macroName=L""; d.macroSteps=L"";
    return d;
}
static void Defaults(){
    g_profiles.clear();
    g_profiles.push_back(DefaultProfile());
    Profile w; w.name=L"Warframe"; w.process=L"Warframe.x64.exe";
    w.side1=5; w.side2=3; w.sensitivity=13; g_profiles.push_back(w);
    Profile v; v.name=L"Valorant"; v.process=L"VALORANT-Win64-Shipping.exe";
    v.side1=9; v.side2=3; v.sensitivity=11; g_profiles.push_back(v);
    Profile c; c.name=L"Chrome"; c.process=L"chrome.exe";
    c.side1=12; c.side2=3; c.sensitivity=10; c.wheel=2; g_profiles.push_back(c);
    Profile d; d.name=L"Discord"; d.process=L"Discord.exe";
    d.side1=0; d.side2=0; d.sensitivity=10; g_profiles.push_back(d);
    g_active=0; g_selected=0;
}
static void SaveConfig(){
    CreateDirectoryW(ConfigDir().c_str(),nullptr);
    std::wstring s=L"{\n  \"version\": 1,\n  \"autoProfile\": ";
    s+= g_autoProfile?L"true":L"false";
    s+=L",\n  \"updateMode\": "+std::to_wstring(g_updateMode)+L",\n  \"dpiRef\": "+std::to_wstring(g_dpiRef)+L",\n  \"rgbRef\": "+std::to_wstring(g_rgbRef)+L",\n  \"active\": "+std::to_wstring(g_active)+L",\n  \"profiles\": [\n";
    for(size_t i=0;i<g_profiles.size();i++){
        auto&p=g_profiles[i];
        s+=L"    {\"name\": \""+JsonEsc(p.name)+L"\", \"process\": \""+JsonEsc(p.process)+
           L"\", \"side1\": "+std::to_wstring(p.side1)+L", \"side2\": "+std::to_wstring(p.side2)+
           L", \"macroName\": \""+JsonEsc(p.macroName)+L"\", \"macroSteps\": \""+JsonEsc(p.macroSteps)+
           L"\", \"sensitivity\": "+std::to_wstring(p.sensitivity)+L", \"wheel\": "+std::to_wstring(p.wheel)+L"}";
        s+= (i+1<g_profiles.size()?L",\n":L"\n");
    }
    s+=L"  ]\n}\n";
    std::string u=ToUtf8(s);
    HANDLE f=CreateFileW(ConfigPath().c_str(),GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(f!=INVALID_HANDLE_VALUE){ DWORD w=0; WriteFile(f,u.data(),(DWORD)u.size(),&w,nullptr); CloseHandle(f); }
}
static void LoadConfig(){
    Defaults();
    HANDLE f=CreateFileW(ConfigPath().c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(f==INVALID_HANDLE_VALUE){ SaveConfig(); return; }
    DWORD sz=GetFileSize(f,nullptr); std::string buf(sz,0); DWORD r=0;
    ReadFile(f,&buf[0],sz,&r,nullptr); CloseHandle(f);
    std::wstring t=FromUtf8(buf);
    if(t.empty()) return;
    g_autoProfile = t.find(L"\"autoProfile\": false")==std::wstring::npos;
    g_updateMode = JsonInt(t,L"updateMode",1);
    g_dpiRef = std::clamp(JsonInt(t,L"dpiRef",2),0,5);
    g_rgbRef = std::clamp(JsonInt(t,L"rgbRef",0),0,2);
    // perfis: cada bloco {...} dentro de "profiles"
    size_t pp=t.find(L"\"profiles\""); if(pp==std::wstring::npos) return;
    std::vector<Profile> list;
    size_t i=pp;
    while(true){
        size_t a=t.find(L'{',i); if(a==std::wstring::npos) break;
        // pula o bloco externo: exige "name" dentro
        size_t b=t.find(L'}',a); if(b==std::wstring::npos) break;
        std::wstring block=t.substr(a,b-a+1);
        if(block.find(L"\"name\"")!=std::wstring::npos){
            Profile p;
            p.name=JsonStr(block,L"name"); p.process=JsonStr(block,L"process");
            p.side1=std::clamp(JsonInt(block,L"side1",0),0,NACTIONS-1);
            p.side2=std::clamp(JsonInt(block,L"side2",0),0,NACTIONS-1);
            p.macroName=JsonStr(block,L"macroName"); if(p.macroName.empty()) p.macroName=L"Macro";
            if(p.macroName==L"Combo rapido") p.macroName=L"Combo rápido";
            p.macroSteps=JsonStr(block,L"macroSteps");
            p.sensitivity=std::clamp(JsonInt(block,L"sensitivity",10),1,20);
            p.wheel=std::clamp(JsonInt(block,L"wheel",0),0,3);
            if(!p.name.empty()) list.push_back(p);
        }
        i=b+1;
    }
    if(!list.empty()) g_profiles=list;
    // migracao: perfil Padrao sempre existe, na frente e sem configuracao;
    // os demais perfis do Julio ficam intactos
    int di=-1;
    for(size_t i=0;i<g_profiles.size();i++)
        if(g_profiles[i].name==L"Padrão"){ di=(int)i; break; }
    if(di<0) g_profiles.insert(g_profiles.begin(),DefaultProfile());
    else if(di>0){ Profile d=g_profiles[di];
        g_profiles.erase(g_profiles.begin()+di);
        g_profiles.insert(g_profiles.begin(),d); }
    { Profile& d=g_profiles[0];
      d.process=L""; d.side1=0; d.side2=0; d.wheel=0; d.macroName=L""; d.macroSteps=L""; }
    // abertura sempre no Padrao, independente do ultimo perfil usado
    g_active=0; g_selected=0;
}

// ---------- ações / macros ----------
static void SendVk(int vk,bool down){
    INPUT in={}; in.type=INPUT_KEYBOARD; in.ki.wVk=(WORD)vk;
    in.ki.dwFlags= down?0:KEYEVENTF_KEYUP;
    SendInput(1,&in,sizeof(in));
}
static int VkFromToken(std::wstring tok){
    tok=Lower(tok);
    if(tok==L"ctrl") return VK_CONTROL;
    if(tok==L"shift") return VK_SHIFT;
    if(tok==L"alt") return VK_MENU;
    if(tok==L"space"||tok==L"espaco"||tok==L"espaço") return VK_SPACE;
    if(tok==L"tab") return VK_TAB;
    if(tok==L"esc") return VK_ESCAPE;
    if(tok.size()==1) return VkKeyScanW(tok[0])&0xFF;
    return 0;
}
static void RunMacro(const Profile& p){
    std::wstring steps=p.macroSteps;
    std::thread([steps]{
        size_t i=0;
        while(i<steps.size()){
            size_t j=steps.find(L',',i); if(j==std::wstring::npos) j=steps.size();
            std::wstring tok=steps.substr(i,j-i);
            // trim
            while(!tok.empty()&&tok.front()==L' ') tok.erase(tok.begin());
            while(!tok.empty()&&tok.back()==L' ') tok.pop_back();
            if(!tok.empty()){
                bool numeric=true; for(wchar_t c:tok) if(!iswdigit(c)) numeric=false;
                if(numeric){ Sleep(std::clamp(_wtoi(tok.c_str()),0,5000)); }
                else { int vk=VkFromToken(tok); if(vk){ SendVk(vk,true); Sleep(30); SendVk(vk,false); } }
            }
            i=j+1;
        }
    }).detach();
}
static bool DoAction(int idx,bool down){
    if(idx<0||idx>=NACTIONS) return false;
    int vk=ACTIONS[idx].vk;
    if(vk==0) return false;                    // nada: deixa passar
    if(vk==-1){ if(down) RunMacro(g_profiles[g_active]); return true; }
    SendVk(vk,down);
    return true;
}
static LRESULT CALLBACK MouseHook(int code,WPARAM wp,LPARAM lp){
    if(code==HC_ACTION && !g_profiles.empty()){
        auto* ms=(MSLLHOOKSTRUCT*)lp;
        const Profile& p=g_profiles[g_active];
        if(wp==WM_XBUTTONDOWN||wp==WM_XBUTTONUP){
            int btn=HIWORD(ms->mouseData);
            if(g_hwnd) PostMessageW(g_hwnd,WM_APP+9,(btn==XBUTTON1)?0:1,wp==WM_XBUTTONDOWN?1:0);
            int idx=(btn==XBUTTON1)?p.side1:p.side2;
            if(DoAction(idx,wp==WM_XBUTTONDOWN)) return 1;
        } else if(wp==WM_MOUSEWHEEL && ms->dwExtraInfo!=0x564D){
            if(g_hwnd) PostMessageW(g_hwnd,WM_APP+9,2,1);
            if(p.wheel==0) return CallNextHookEx(g_hook,code,wp,lp);
            int delta=(short)HIWORD(ms->mouseData);
            bool up=delta>0;
            if(p.wheel==1){ SendVk(up?VK_VOLUME_UP:VK_VOLUME_DOWN,true); SendVk(up?VK_VOLUME_UP:VK_VOLUME_DOWN,false); return 1; }
            if(p.wheel==2){ SendVk(VK_CONTROL,true);
                INPUT in={}; in.type=INPUT_MOUSE; in.mi.dwFlags=MOUSEEVENTF_WHEEL; in.mi.mouseData=(DWORD)delta;
                // reenvia com Ctrl segurado via SendInput (não passa pelo hook de novo com flag)
                in.mi.dwExtraInfo=0x564D; SendInput(1,&in,sizeof(in));
                SendVk(VK_CONTROL,false); return 1; }
            if(p.wheel==3){ int vk=up?VK_PRIOR:VK_NEXT; SendVk(vk,true); SendVk(vk,false); return 1; }
        }
    }
    return CallNextHookEx(g_hook,code,wp,lp);
}
// evita loop: rodas reenviadas com dwExtraInfo 0x564D sao ignoradas acima
// porque o modo zoom consome e reenvia uma única vez com Ctrl.

// ---------- perfil automático ----------
static std::wstring ForegroundExe(){
    HWND fg=GetForegroundWindow(); if(!fg) return L"";
    DWORD pid=0; GetWindowThreadProcessId(fg,&pid);
    HANDLE h=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
    if(!h) return L"";
    wchar_t path[MAX_PATH]; DWORD n=MAX_PATH;
    std::wstring exe;
    if(QueryFullProcessImageNameW(h,0,path,&n)){
        exe=path; size_t s=exe.find_last_of(L"\\/"); if(s!=std::wstring::npos) exe=exe.substr(s+1);
    }
    CloseHandle(h); return exe;
}
static void ApplySensitivity(){
    if(g_profiles.empty()) return;
    int v=std::clamp(g_profiles[g_active].sensitivity,1,20);
    SystemParametersInfoW(SPI_SETMOUSESPEED,0,(PVOID)(INT_PTR)v,SPIF_SENDCHANGE);
}
static void SetActive(int idx,bool save=true){
    if(idx<0||idx>=(int)g_profiles.size()) return;
    g_active=idx; ApplySensitivity();
    if(save) SaveConfig();
    if(g_hwnd) InvalidateRect(g_hwnd,nullptr,FALSE);
}
static void PollForeground(){
    if(!g_autoProfile||g_profiles.empty()) return;
    std::wstring exe=Lower(ForegroundExe());
    if(exe.empty()||exe==L"velkynsmouse.exe") return;
    for(size_t i=1;i<g_profiles.size();i++){
        if(!g_profiles[i].process.empty() && Lower(g_profiles[i].process)==exe){
            if((int)i!=g_active) SetActive((int)i);
            return;
        }
    }
    // nenhum programa com perfil em primeiro plano: volta ao Padrao
    if(g_active!=0) SetActive(0);
}

// ---------- atualizador (GitHub Releases) ----------
// Erros em linguagem simples para a tela de Ajustes (sem detalhe tecnico cru).
enum class HttpErr { Ok, Conexao, Resposta, Redirecionamento, Leitura };
static bool SplitUrl(const std::wstring& u,std::wstring& host,std::wstring& path){
    size_t p=u.find(L"://"); if(p==std::wstring::npos) return false;
    size_t h=p+3, sl=u.find(L'/',h);
    host=u.substr(h,sl==std::wstring::npos?std::wstring::npos:sl-h);
    path=sl==std::wstring::npos?L"/":u.substr(sl);
    return !host.empty();
}
static bool HttpGetUrl(const std::wstring& url,std::string& out,HttpErr& err){
    std::wstring cur=url;
    for(int hop=0;hop<6;hop++){
        std::wstring host,path;
        if(!SplitUrl(cur,host,path)){ err=HttpErr::Resposta; return false; }
        HINTERNET s=WinHttpOpen(L"VelkynsMouse/2.0.0",WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
            WINHTTP_NO_PROXY_NAME,WINHTTP_NO_PROXY_BYPASS,0);
        if(!s){ err=HttpErr::Conexao; return false; }
        WinHttpSetTimeouts(s,5000,5000,10000,15000);
        HINTERNET c=WinHttpConnect(s,host.c_str(),INTERNET_DEFAULT_HTTPS_PORT,0);
        bool done=false, ok=false;
        if(c){
            HINTERNET r=WinHttpOpenRequest(c,L"GET",path.c_str(),nullptr,WINHTTP_NO_REFERER,
                WINHTTP_DEFAULT_ACCEPT_TYPES,WINHTTP_FLAG_SECURE);
            if(r){
                // Nao deixar o WinHTTP seguir sozinho: tratamos cada salto para
                // enxergar o destino final (github.com -> CDN de download).
                DWORD policy=WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
                WinHttpSetOption(r,WINHTTP_OPTION_REDIRECT_POLICY,&policy,sizeof(policy));
                const wchar_t* hdr=L"Accept: application/vnd.github+json\r\nUser-Agent: VelkynsMouse/2.0.0\r\n";
                if(WinHttpSendRequest(r,hdr,(DWORD)-1,nullptr,0,0,0)&&WinHttpReceiveResponse(r,nullptr)){
                    DWORD status=0,sz=sizeof(status);
                    WinHttpQueryHeaders(r,WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,
                        WINHTTP_HEADER_NAME_BY_INDEX,&status,&sz,WINHTTP_NO_HEADER_INDEX);
                    if(status>=300&&status<400){
                        wchar_t loc[4096]; DWORD lsz=sizeof(loc);
                        if(WinHttpQueryHeaders(r,WINHTTP_QUERY_LOCATION,WINHTTP_HEADER_NAME_BY_INDEX,loc,&lsz,WINHTTP_NO_HEADER_INDEX)){
                            cur=loc; done=true; // proximo salto do loop
                        } else err=HttpErr::Redirecionamento;
                    } else if(status==200){
                        char buf[65536]; DWORD read=0; out.clear(); ok=true;
                        for(;;){
                            if(!WinHttpReadData(r,buf,sizeof(buf),&read)){ ok=false; err=HttpErr::Leitura; break; }
                            if(read==0) break;
                            out.append(buf,read);
                        }
                        done=true;
                    } else err=HttpErr::Resposta;
                } else err=HttpErr::Conexao;
                WinHttpCloseHandle(r);
            } else err=HttpErr::Conexao;
            WinHttpCloseHandle(c);
        } else err=HttpErr::Conexao;
        WinHttpCloseHandle(s);
        if(ok){ err=HttpErr::Ok; return true; }
        if(!done) return false;
    }
    err=HttpErr::Redirecionamento; return false;
}
static bool HttpGet(const wchar_t* host,const std::wstring& path,std::string& out){
    HttpErr e; return HttpGetUrl(std::wstring(L"https://")+host+path,out,e);
}
static std::string Sha256Hex(const std::string& data){
    BCRYPT_ALG_HANDLE alg=nullptr; BCRYPT_HASH_HANDLE hash=nullptr;
    if(BCryptOpenAlgorithmProvider(&alg,BCRYPT_SHA256_ALGORITHM,nullptr,0)!=0) return "";
    DWORD objLen=0,hashLen=0,cb=0;
    BCryptGetProperty(alg,BCRYPT_OBJECT_LENGTH,(PUCHAR)&objLen,sizeof(objLen),&cb,0);
    BCryptGetProperty(alg,BCRYPT_HASH_LENGTH,(PUCHAR)&hashLen,sizeof(hashLen),&cb,0);
    std::vector<BYTE> obj(objLen), digest(hashLen);
    std::string hex;
    if(BCryptCreateHash(alg,&hash,obj.data(),objLen,nullptr,0,0)==0){
        BCryptHashData(hash,(PUCHAR)data.data(),(ULONG)data.size(),0);
        BCryptFinishHash(hash,digest.data(),hashLen,0);
        const char* d="0123456789abcdef";
        for(BYTE b:digest){ hex+=d[b>>4]; hex+=d[b&15]; }
        BCryptDestroyHash(hash);
    }
    BCryptCloseAlgorithmProvider(alg,0);
    return hex;
}
static int CmpVersion(const std::wstring& a,const std::wstring& b){
    auto parse=[](std::wstring s){ std::vector<int> v; size_t i=0;
        if(!s.empty()&&(s[0]==L'v'||s[0]==L'V')) s=s.substr(1);
        while(i<s.size()){ size_t j=s.find(L'.',i); if(j==std::wstring::npos)j=s.size();
            v.push_back(_wtoi(s.substr(i,j-i).c_str())); i=j+1; } return v; };
    auto va=parse(a), vb=parse(b);
    for(size_t i=0;i<std::max(va.size(),vb.size());i++){
        int x=i<va.size()?va[i]:0, y=i<vb.size()?vb[i]:0;
        if(x!=y) return x<y?-1:1;
    } return 0;
}
static void CheckUpdate(bool manual){
    bool esperado=false;
    if(!g_updateBusy.compare_exchange_strong(esperado,true)) return; // ja verificando
    int mode=g_updateMode;
    std::thread([manual,mode]{
        struct Guard{ ~Guard(){ g_updateBusy=false; } } guard;
        std::string body;
        // mensagem viaja por PostMessage; so a interface toca g_updateMsg
        auto say=[&](const std::wstring& m){
            if(g_hwnd) PostMessageW(g_hwnd,WM_APP+7,0,(LPARAM)new std::wstring(m)); };
        if(!HttpGet(UPDATE_API,UPDATE_PATH,body)){
            if(manual) say(L"Não consegui verificar agora. Sem internet ou o repositório ainda não tem release.");
            return;
        }
        std::wstring t=FromUtf8(body);
        std::wstring tag=JsonStr(t,L"tag_name");
        if(tag.empty()){ if(manual) say(L"Nenhuma release publicada ainda."); return; }
        if(CmpVersion(tag,VERSION)<=0){ if(manual) say(L"Você já está na versão mais nova ("+std::wstring(VERSION)+L")."); return; }
        // acha URLs dos assets: instalador e sha256
        std::wstring instUrl, shaUrl;
        size_t i=0;
        while(true){
            size_t p=t.find(L"\"browser_download_url\"",i); if(p==std::wstring::npos) break;
            std::wstring url=JsonStr(t.substr(p),L"browser_download_url");
            std::wstring low=Lower(url);
            bool ehSha=low.size()>=7&&low.compare(low.size()-7,7,L".sha256")==0;
            bool ehExe=low.size()>=4&&low.compare(low.size()-4,4,L".exe")==0;
            if(ehSha) shaUrl=url;
            else if(ehExe&&low.find(L"instalador")!=std::wstring::npos) instUrl=url;
            i=p+10;
        }
        if(instUrl.empty()){ say(L"Versão "+tag+L" existe, mas sem instalador na release."); return; }
        if(mode==1&&!manual){ say(L"Versão "+tag+L" disponível. Abra Ajustes para atualizar."); return; }
        if(mode==0&&!manual) return;
        say(L"Baixando a versão "+tag+L"...");
        auto fetch=[&](const std::wstring& u,std::string& o,HttpErr& e){
            return HttpGetUrl(u,o,e);
        };
        auto erroMsg=[](HttpErr e,const wchar_t* oque){
            switch(e){
                case HttpErr::Conexao: return std::wstring(L"Não consegui conectar para baixar ")+oque+L". Confira a internet e tente de novo.";
                case HttpErr::Redirecionamento: return std::wstring(L"O GitHub redirecionou ")+oque+L" de um jeito inesperado. Tente de novo em instantes.";
                case HttpErr::Leitura: return std::wstring(L"O download de ")+oque+L" caiu no meio. Tente de novo.";
                default: return std::wstring(L"O GitHub respondeu com erro ao baixar ")+oque+L". Tente de novo em instantes.";
            }
        };
        std::string exeData; HttpErr e1=HttpErr::Ok;
        if(!fetch(instUrl,exeData,e1)){ say(erroMsg(e1,L"a atualização")); return; }
        if(exeData.size()<100000||exeData[0]!='M'||exeData[1]!='Z'){
            say(L"O arquivo baixado veio incompleto. Tente de novo."); return;
        }
        if(shaUrl.empty()){
            say(L"A release não tem o arquivo de conferência, então não instalei por segurança."); return;
        }
        std::string shaBody; HttpErr e2=HttpErr::Ok;
        if(!fetch(shaUrl,shaBody,e2)){ say(erroMsg(e2,L"a conferência da atualização")); return; }
        std::string want;
        for(char c:shaBody){ if(isxdigit((unsigned char)c)) want+=(char)tolower(c); if(want.size()==64) break; }
        if(want.size()!=64){ say(L"Não consegui ler a conferência da atualização, então não instalei por segurança."); return; }
        if(Sha256Hex(exeData)!=want){
            say(L"Atualização recusada: o arquivo não confere com o publicado."); return;
        }
        std::wstring tmp=Known(CSIDL_LOCAL_APPDATA)+L"\\VelkynsMouse\\atualização.exe";
        CreateDirectoryW((Known(CSIDL_LOCAL_APPDATA)+L"\\VelkynsMouse").c_str(),nullptr);
        HANDLE f=CreateFileW(tmp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(f==INVALID_HANDLE_VALUE){ say(L"Falha ao salvar a atualização."); return; }
        DWORD w=0; WriteFile(f,exeData.data(),(DWORD)exeData.size(),&w,nullptr); CloseHandle(f);
        say(L"Instalando a versão "+tag+L" (suas configurações ficam)...");
        std::wstring cmd=L"\""+tmp+L"\" /silent /reopen";
        STARTUPINFOW si={sizeof(si)}; PROCESS_INFORMATION pi={};
        if(CreateProcessW(nullptr,(LPWSTR)cmd.c_str(),nullptr,nullptr,FALSE,0,nullptr,nullptr,&si,&pi)){
            CloseHandle(pi.hProcess); CloseHandle(pi.hThread);
            if(g_hwnd) PostMessageW(g_hwnd,WM_CLOSE,0,0);
        } else say(L"Falha ao iniciar o instalador da atualização.");
    }).detach();
}

// ---------- desenho (referência 2.0: central com navegação lateral) ----------
static GraphicsPath* RoundRect(float x,float y,float w,float h,float r){
    auto* p=new GraphicsPath(); r=std::min(r,std::min(w,h)/2);
    p->AddArc(x,y,r*2,r*2,180,90); p->AddArc(x+w-r*2,y,r*2,r*2,270,90);
    p->AddArc(x+w-r*2,y+h-r*2,r*2,r*2,0,90); p->AddArc(x,y+h-r*2,r*2,r*2,90,90);
    p->CloseFigure(); return p;
}
static void DrawText(Graphics& g,const std::wstring& t,float size,FontStyle style,Color col,
                     RectF r,StringAlignment align=StringAlignmentNear,bool serif=false){
    FontFamily ff(serif?L"Georgia":L"Segoe UI");
    Font font(&ff,size,style,UnitPixel);
    SolidBrush br(col); StringFormat sf;
    sf.SetAlignment(align); sf.SetLineAlignment(StringAlignmentNear);
    sf.SetTrimming(StringTrimmingEllipsisCharacter);
    g.DrawString(t.c_str(),-1,&font,r,&sf,&br);
}
struct Hit{ RectF r; int id; int arg; };
static std::vector<Hit> g_hits;
static void AddHit(float x,float y,float w,float h,int id,int arg=0){ g_hits.push_back({RectF(x,y,w,h),id,arg}); }

// ids de clique
enum { H_NAV=1,H_PROFILE,H_SIDE1,H_SIDE2,H_MACRO,H_SENS,H_WHEEL,H_NEW,H_DEL,H_PROCESS,
       H_AUTOPROF,H_AUTOSTART,H_UPDMODE,H_CHECKNOW,H_MACROEDIT,H_MACRONAME,H_DPI,H_RGB,H_GOTO };

static bool AutostartOn(){
    HKEY k; bool on=false;
    if(RegOpenKeyExW(HKEY_CURRENT_USER,L"Software\\Microsoft\\Windows\\CurrentVersion\\Run",0,KEY_QUERY_VALUE,&k)==ERROR_SUCCESS){
        on=RegQueryValueExW(k,L"VelkynsMouse",nullptr,nullptr,nullptr,nullptr)==ERROR_SUCCESS;
        RegCloseKey(k);
    } return on;
}
static void SetAutostart(bool on){
    HKEY k;
    if(RegOpenKeyExW(HKEY_CURRENT_USER,L"Software\\Microsoft\\Windows\\CurrentVersion\\Run",0,KEY_SET_VALUE,&k)!=ERROR_SUCCESS) return;
    if(on){ wchar_t self[MAX_PATH]; GetModuleFileNameW(nullptr,self,MAX_PATH);
        std::wstring v=std::wstring(L"\"")+self+L"\" /tray";
        RegSetValueExW(k,L"VelkynsMouse",0,REG_SZ,(BYTE*)v.c_str(),(DWORD)((v.size()+1)*2));
    } else RegDeleteValueW(k,L"VelkynsMouse");
    RegCloseKey(k);
}

// paleta da referência
static Color CBg(int a=255){ return Color(a,16,17,22); }        // #101116
static Color CNav(int a=255){ return Color(a,22,23,31); }       // #16171F
static Color CSurf(int a=255){ return Color(a,27,29,39); }      // #1B1D27
static Color CElev(int a=255){ return Color(a,36,38,51); }      // #242633
static Color CLine(int a=255){ return Color(a,50,53,68); }      // #323544
static Color CLav(int a=255){ return Color(a,184,167,255); }    // #B8A7FF
static Color CText(int a=255){ return Color(a,243,242,248); }   // #F3F2F8
static Color CSub(int a=255){ return Color(a,173,176,196); }    // #ADB0C4
static Color CDim(int a=255){ return Color(a,130,134,156); }    // #82869C
static Color CSelBg(int a=255){ return Color(a,48,42,72); }     // #302A48

static float g_sensBarX=0, g_sensBarW=100; // geometria do slider p/ clique
static const wchar_t* NAV[]={L"Visão geral",L"Sensibilidade",L"Botões",L"Iluminação",L"Perfis",L"Configurações"};
static const int DPI_LEVELS[]={400,800,1600,2400,4800,7200};
static const wchar_t* DPI_LABELS[]={L"400",L"800",L"1.600",L"2.400",L"4.800",L"7.200"};
static const wchar_t* RGB_EFFECTS[]={L"Ciclo RGB",L"Cor fixa",L"Desligado"};

static void Panel(Graphics& g,float x,float y,float w,float h,bool hero=false){
    auto* p=RoundRect(x,y,w,h,16);
    if(hero){
        LinearGradientBrush hb(PointF(x,y),PointF(x+w,y+h),Color(255,39,36,60),CSurf());
        g.FillPath(&hb,p);
    } else { SolidBrush fb(CSurf()); g.FillPath(&fb,p); }
    Pen edge(CLine(),1); g.DrawPath(&edge,p); delete p;
}
static void Chip(Graphics& g,float x,float y,float w,const std::wstring& t,bool sel,int hitId,int arg){
    float hov=(g_hover==hitId*100+arg)?g_hoverAmt:0;
    auto* p=RoundRect(x,y,w,38,10);
    SolidBrush fb(sel?CSelBg():Mix(CElev(),CSelBg(),hov*0.6f)); g.FillPath(&fb,p);
    Pen edge(sel?CLav():Mix(CLine(),CLav(),hov),sel?1.6f:1.0f); g.DrawPath(&edge,p); delete p;
    DrawText(g,t,14,sel?FontStyleBold:FontStyleRegular,sel?CText():CSub(),
             RectF(x,y+9,w,20),StringAlignmentCenter);
    AddHit(x,y,w,38,hitId,arg);
}
static void ActionBtn(Graphics& g,float x,float y,float w,const std::wstring& t,int hitId,int arg,bool primary=false){
    float hov=(g_hover==hitId*100+arg)?g_hoverAmt:0;
    float prs=(g_press==hitId*100+arg)?g_pressAmt:0;
    auto* p=RoundRect(x,y,w,40,10);
    SolidBrush fb(primary?Mix(Color(255,52,43,89),CSelBg(),hov):Mix(CElev(),CSelBg(),hov*0.7f+prs*0.3f));
    g.FillPath(&fb,p);
    Pen edge(Mix(CLine(),CLav(),std::max(hov,primary?0.7f:0.0f)),1); g.DrawPath(&edge,p); delete p;
    DrawText(g,t,14,FontStyleBold,primary?CLav():CText(),RectF(x,y+10,w,20),StringAlignmentCenter);
    AddHit(x,y,w,40,hitId,arg);
}
static void NavIcon(Graphics& g,int i,float x,float y,Color col){
    Pen pen(col,1.7f); pen.SetLineCap(LineCapRound,LineCapRound,DashCapRound);
    pen.SetLineJoin(LineJoinRound);
    float s=20.0f/24.0f;
    auto P=[&](float px,float py){ return PointF(x+px*s,y+py*s); };
    if(i==0){ PointF pts[]={P(3,10),P(12,3),P(21,10),P(21,20),P(3,20)}; g.DrawPolygon(&pen,pts,5);
        g.DrawLine(&pen,P(9,20),P(9,13)); g.DrawLine(&pen,P(9,13),P(15,13)); g.DrawLine(&pen,P(15,13),P(15,20)); }
    else if(i==1){ g.DrawEllipse(&pen,x+6*s,y+6*s,12*s,12*s);
        g.DrawLine(&pen,P(12,2),P(12,6)); g.DrawLine(&pen,P(12,18),P(12,22));
        g.DrawLine(&pen,P(2,12),P(6,12)); g.DrawLine(&pen,P(18,12),P(22,12)); }
    else if(i==2){ GraphicsPath gp; gp.AddArc(x+4*s,y+2*s,16*s,16*s,180,180);
        gp.AddLine(P(20,10),P(20,15)); gp.AddArc(x+4*s,y+6*s,16*s,16*s,0,180); gp.AddLine(P(4,15),P(4,10));
        g.DrawPath(&pen,&gp); g.DrawLine(&pen,P(12,2),P(12,10)); g.DrawLine(&pen,P(4,11),P(20,11)); }
    else if(i==3){ PointF pts[]={P(12,2),P(4,13),P(11,13),P(10,22),P(20,9),P(12,9)}; g.DrawPolygon(&pen,pts,6); }
    else if(i==4){ for(int k=0;k<3;k++){ float yy=3+k*4;
        g.DrawLine(&pen,P(12,yy),P(2,yy+5)); g.DrawLine(&pen,P(12,yy),P(22,yy+5));
        g.DrawLine(&pen,P(2,yy+5),P(12,yy+10)); g.DrawLine(&pen,P(22,yy+5),P(12,yy+10)); } }
    else { g.DrawEllipse(&pen,x+8*s,y+8*s,8*s,8*s);
        for(int k=0;k<6;k++){ double a=k*3.14159/3;
            g.DrawLine(&pen,PointF(x+(12+5*cos(a))*s,y+(12+5*sin(a))*s),
                            PointF(x+(12+9*cos(a))*s,y+(12+9*sin(a))*s)); } }
}

// ilustração técnica do mouse, brilho RGB concentrado nela
static void DrawMouse(Graphics& g,float cx,float cy,float w,float h,bool markers=false){
    GraphicsPath halo; halo.AddEllipse(cx-w*1.15f,cy-h*0.68f,w*2.3f,h*1.36f);
    PathGradientBrush hb(&halo);
    hb.SetCenterColor(Color(90,120,101,202)); Color hs[]={Color(0,67,62,112)}; INT hn=1; hb.SetSurroundColors(hs,&hn);
    g.FillPath(&hb,&halo);
    float x=cx-w/2, y=cy-h/2;
    auto* body=RoundRect(x,y,w,h,w*0.52f);
    LinearGradientBrush bg(PointF(x,y),PointF(x+w,y+h*0.8f),Color(255,98,102,121),Color(255,23,25,34));
    g.FillPath(&bg,body);
    Pen edge(Color(255,96,100,120),1.6f); g.DrawPath(&edge,body);
    // botões principais
    GraphicsPath clip; clip.AddPath(body,FALSE);
    Region old; g.GetClip(&old); g.SetClip(&clip);
    LinearGradientBrush bb(PointF(x,y),PointF(x+w*0.8f,y+h*0.42f),Color(255,103,107,128),Color(255,40,44,58));
    g.FillRectangle(&bb,x,y,w,h*0.40f);
    // faixa RGB
    if(g_rgbRef!=2){
        LinearGradientBrush rgb(PointF(x,0),PointF(x+w,0),Color(255,104,224,229),Color(255,255,200,132));
        Color rc[]={Color(255,104,224,229),Color(255,136,169,255),Color(255,167,149,255),Color(255,255,200,132)};
        REAL rp2[]={0,0.33f,0.65f,1}; rgb.SetInterpolationColors(rc,rp2,4);
        float ry=y+h*0.80f;
        GraphicsPath strip; strip.AddArc(x+6,ry,w-12,h*0.34f,15,150);
        Pen rp(&rgb,5); rp.SetLineCap(LineCapRound,LineCapRound,DashCapRound);
        g.DrawPath(&rp,&strip);
        GraphicsPath glow; glow.AddEllipse(cx-w*0.42f,ry-6,w*0.84f,44.0f);
        PathGradientBrush gb(&glow);
        gb.SetCenterColor(Color(70,167,149,255)); Color gs[]={Color(0,167,149,255)}; INT gn=1; gb.SetSurroundColors(gs,&gn);
        g.FillPath(&gb,&glow);
    }
    g.SetClip(&old);
    Pen split(Color(255,80,84,104),1.4f);
    g.DrawLine(&split,cx,y+3,cx,y+h*0.40f);
    g.DrawLine(&split,x+8,y+h*0.40f,x+w-8,y+h*0.40f);
    delete body;
    // rodinha (pulsa ao girar de verdade)
    float wp=1+g_wheelGlow*0.3f;
    auto* wheel=RoundRect(cx-w*0.045f*wp,y+h*0.13f,w*0.09f*wp,h*0.17f,w*0.045f*wp);
    LinearGradientBrush wg(PointF(cx,y+h*0.13f),PointF(cx,y+h*0.30f),
        Mix(CLav(),CText(),g_wheelGlow),Color(255,120,101,202));
    g.FillPath(&wg,wheel); delete wheel;
    // botões laterais (acendem ao apertar o físico)
    for(int i=0;i<2;i++){
        float by=y+h*(i==0?0.47f:0.65f);
        float glow=g_sideGlow[i];
        if(glow>0.01f){
            GraphicsPath gh; gh.AddEllipse(x-36.0f,by-16.0f,62.0f,h*0.15f+32);
            PathGradientBrush gb(&gh);
            gb.SetCenterColor(Color((int)(130*glow),184,167,255));
            Color gs2[]={Color(0,184,167,255)}; INT gn2=1; gb.SetSurroundColors(gs2,&gn2);
            g.FillPath(&gb,&gh);
        }
        float bw2=9+glow*5;
        auto* b=RoundRect(x-bw2+3,by-glow*3,bw2,h*0.15f+glow*6,4);
        SolidBrush bb2(Mix(CLav(),CText(),glow)); g.FillPath(&bb2,b); delete b;
    }
    if(markers){
        struct M{float px,py; const wchar_t* n;};
        M ms[]={{-0.34f,-0.34f,L"1"},{0.34f,-0.34f,L"2"},{0,-0.24f,L"3"},
                {-0.62f,0.02f,L"4"},{-0.62f,0.22f,L"5"},{0.30f,-0.10f,L"6"},{0.42f,0.30f,L"7"}};
        for(auto&m:ms){
            float mx=cx+m.px*w, my=cy+m.py*h;
            auto* c=RoundRect(mx-13,my-13,26,26,13);
            SolidBrush fb(CSelBg()); g.FillPath(&fb,c);
            Pen ep(CLav(),1.4f); g.DrawPath(&ep,c); delete c;
            DrawText(g,m.n,13,FontStyleBold,CText(),RectF(mx-13,my-9,26,18),StringAlignmentCenter);
        }
    }
}

static void Row(Graphics& g,float x,float y,float w,const std::wstring& small,const std::wstring& big,
                const std::wstring& key,int hitId,int arg=0,bool enabled=true){
    float hov=enabled&&(g_hover==hitId*100+arg)?g_hoverAmt:0;
    float prs=enabled&&(g_press==hitId*100+arg)?g_pressAmt:0;
    if(hov>0.01f||prs>0.01f){
        auto* bg2=RoundRect(x-10,y+2,w+20,56,12);
        SolidBrush fb(Color((int)(20*hov+40*prs),184,167,255));
        g.FillPath(&fb,bg2); delete bg2;
    }
    Pen line(CLine(),1); g.DrawLine(&line,x,y+60,x+w,y+60);
    DrawText(g,small,13,FontStyleRegular,enabled?CSub():CDim(),RectF(x,y+9,w-170,18));
    DrawText(g,big,16,FontStyleBold,enabled?CText():CDim(),RectF(x,y+30,w-170,22));
    if(!key.empty()){
        FontFamily ff(L"Segoe UI"); Font font(&ff,13,FontStyleRegular,UnitPixel);
        RectF meas; g.MeasureString(key.c_str(),-1,&font,RectF(0,0,400,30),&meas);
        float kw=meas.Width+28;
        auto* pill=RoundRect(x+w-kw,y+15,kw,32,9);
        SolidBrush fill(CElev()); g.FillPath(&fill,pill);
        Pen edge(Mix(CLine(),CLav(),hov),1); g.DrawPath(&edge,pill); delete pill;
        DrawText(g,key,13,FontStyleRegular,enabled?CText():CDim(),RectF(x+w-kw,y+22,kw,20),StringAlignmentCenter);
    }
    if(hitId&&enabled) AddHit(x,y,w,60,hitId,arg);
}

static void PageHead(Graphics& g,float W,const wchar_t* title,const wchar_t* sub){
    float cx=264;
    DrawText(g,L"Velkyns Mouse",15,FontStyleRegular,CSub(),RectF(cx,32,150,20));
    DrawText(g,L"/",15,FontStyleRegular,CDim(),RectF(cx+122,32,16,20));
    DrawText(g,title,15,FontStyleBold,CText(),RectF(cx+141,32,220,20));
    // selo Conectado
    float bw=132,bx=W-36-bw;
    auto* pill=RoundRect(bx,24,bw,34,17);
    SolidBrush fb(CSurf()); g.FillPath(&fb,pill);
    Pen ep(CLine(),1); g.DrawPath(&ep,pill); delete pill;
    SolidBrush dot(Color(255,94,220,160)); g.FillEllipse(&dot,bx+16,36.0f,9.0f,9.0f);
    DrawText(g,L"Conectado",14,FontStyleBold,CText(),RectF(bx+32,31,bw-36,20));
    DrawText(g,title,36,FontStyleBold,CText(),RectF(cx,88,W-cx-36,46));
    DrawText(g,sub,15,FontStyleRegular,CSub(),RectF(cx,140,W-cx-36,22));
}

static void DpiChips(Graphics& g,float x,float y,float w){
    float gap=10, cw=(w-gap*5)/6;
    for(int i=0;i<6;i++) Chip(g,x+i*(cw+gap),y,cw,DPI_LABELS[i],i==g_dpiRef,H_DPI,i);
}

static void PaintMain(Graphics& g,float W,float H){
    g_hits.clear();
    SolidBrush bg(CBg()); g.FillRectangle(&bg,0.0f,0.0f,W,H);
    // navegação lateral persistente (228 px)
    SolidBrush nb(CNav()); g.FillRectangle(&nb,0.0f,0.0f,228.0f,H);
    Pen line(CLine(),1); g.DrawLine(&line,228.0f,0.0f,228.0f,H);
    { auto* logo=RoundRect(20,25,36,36,11);
      SolidBrush lf(Color(255,52,43,89)); g.FillPath(&lf,logo); delete logo;
      PointF v[]={PointF(27,37),PointF(38,52),PointF(49,37),PointF(43,37),PointF(38,45),PointF(33,37)};
      SolidBrush vf(CLav()); g.FillPolygon(&vf,v,6); }
    DrawText(g,L"Velkyns",23,FontStyleBold,CText(),RectF(66,25,150,28));
    DrawText(g,L"Mouse",14,FontStyleRegular,CSub(),RectF(66,52,150,20));
    g.DrawLine(&line,18,88,210,88);
    DrawText(g,L"Navegação",12,FontStyleBold,CDim(),RectF(27,104,150,18));
    g_navPillTY=136+g_page*48;
    if(g_navPillY<0) g_navPillY=g_navPillTY;
    { auto* pill=RoundRect(12,g_navPillY,204,40,10);
      SolidBrush fill(CSelBg()); g.FillPath(&fill,pill); delete pill;
      auto* bar=RoundRect(12,g_navPillY+10,3,20,2);
      SolidBrush bf(CLav()); g.FillPath(&bf,bar); delete bar; }
    for(int i=0;i<6;i++){
        float y=136+i*48;
        float hov=(g_hover==H_NAV*100+i)?g_hoverAmt:0;
        float perto=std::max(0.0f,1-fabsf(g_navPillY-y)/48.0f);
        if(perto<0.9f&&hov>0.01f){
            auto* hb=RoundRect(12,y,204,40,10);
            SolidBrush fb(Color((int)(26*hov),184,167,255)); g.FillPath(&fb,hb); delete hb;
        }
        Color tc=Mix(Mix(CSub(),CText(),hov),CText(),perto);
        NavIcon(g,i,27,y+10,Mix(CSub(),CLav(),perto));
        DrawText(g,NAV[i],15,perto>0.5f?FontStyleBold:FontStyleRegular,tc,
                 RectF(59+hov*3,y+10,150,22));
        AddHit(12,y,204,40,H_NAV,i);
    }
    // bloco do dispositivo no rodapé da barra
    float dy=H-132;
    g.DrawLine(&line,18.0f,dy-16,210.0f,dy-16);
    DrawText(g,L"Dispositivo",13,FontStyleRegular,CDim(),RectF(43,dy,160,18));
    SolidBrush dot(Color(255,94,220,160)); g.FillEllipse(&dot,27.0f,dy+30,9.0f,9.0f);
    DrawText(g,L"KNUP KP-MU021",15,FontStyleBold,CText(),RectF(27,dy+24,190,20));
    DrawText(g,L"USB com fio",13,FontStyleRegular,CSub(),RectF(49,dy+48,160,18));
    std::wstring now=g_profiles.empty()?L"-":g_profiles[g_active].name;
    DrawText(g,L"Perfil ativo: "+now,12,FontStyleRegular,CLav(),RectF(27,dy+76,190,18));

    if(g_profiles.empty()) return;
    Profile& p=g_profiles[g_selected];
    float cx=264, cw=W-cx-36;
    float slide=(1-EaseOut(g_trans))*14;
    GraphicsState st=g.Save(); g.TranslateTransform(slide,0);

    if(g_page==0){
        PageHead(g,W,L"Visão geral",L"Acompanhe o mouse e acesse os ajustes principais.");
        // painel prévia do dispositivo
        float py=186, ph=316;
        Panel(g,cx,py,cw,ph,true);
        DrawText(g,L"Prévia do dispositivo",12,FontStyleBold,CDim(),RectF(cx+22,py+18,300,18));
        DrawMouse(g,cx+250,py+ph/2+14,168,268);
        float ix=cx+500;
        DrawText(g,L"Dispositivo conectado",14,FontStyleBold,CLav(),RectF(ix,py+40,cw-530,20));
        DrawText(g,L"KNUP KP-MU021",36,FontStyleBold,CText(),RectF(ix,py+66,cw-530,46));
        DrawText(g,L"Mouse gamer com fio",16,FontStyleRegular,CSub(),RectF(ix,py+118,cw-530,22));
        struct Stat{const wchar_t* v; const wchar_t* l;};
        Stat stats[]={{L"7 botões",L"Quantidade informada"},{L"7.200 DPI",L"Resolução máxima"},{L"RGB",L"Iluminação"}};
        for(int i=0;i<3;i++){
            float sx=ix+i*196;
            DrawText(g,stats[i].v,16,FontStyleBold,CText(),RectF(sx,py+164,190,22));
            DrawText(g,stats[i].l,13,FontStyleRegular,CSub(),RectF(sx,py+190,190,18));
        }
        ActionBtn(g,ix,py+ph-64,196,L"Ver configurações",H_GOTO,5,true);
        // painel sensibilidade
        float sy=py+ph+22, sh=H-sy-36;
        float sw=cw*0.565f;
        Panel(g,cx,sy,sw,sh);
        DrawText(g,L"Sensibilidade",21,FontStyleBold,CText(),RectF(cx+22,sy+20,300,28));
        DrawText(g,L"Selecione um nível de resolução.",14,FontStyleRegular,CSub(),RectF(cx+22,sy+52,420,20));
        DrawText(g,DPI_LABELS[g_dpiRef],40,FontStyleBold,CText(),RectF(cx+22,sy+82,150,50));
        DrawText(g,L"DPI",17,FontStyleBold,CSub(),RectF(cx+150,sy+104,60,22));
        DpiChips(g,cx+22,sy+146,sw-44);
        DrawText(g,L"Nível selecionado",14,FontStyleBold,CText(),RectF(cx+22,sy+198,300,20));
        DrawText(g,L"Referência visual: o DPI muda no botão físico do mouse, o app não altera.",
                 14,FontStyleRegular,CSub(),RectF(cx+22,sy+222,sw-44,36));
        ActionBtn(g,cx+22,sy+sh-62,196,L"Abrir sensibilidade",H_GOTO,1);
        // painel iluminação
        float rx=cx+sw+22, rw=cw-sw-22;
        Panel(g,rx,sy,rw,sh);
        DrawText(g,L"Iluminação",21,FontStyleBold,CText(),RectF(rx+22,sy+20,300,28));
        DrawText(g,L"Prévia da iluminação RGB.",14,FontStyleRegular,CSub(),RectF(rx+22,sy+52,rw-44,20));
        DrawMouse(g,rx+rw/2,sy+128,84,128);
        DrawText(g,L"Efeito",14,FontStyleRegular,CSub(),RectF(rx+22,sy+sh-128,rw-44,20));
        DrawText(g,RGB_EFFECTS[g_rgbRef],19,FontStyleBold,CText(),RectF(rx+22,sy+sh-104,rw-44,26));
        ActionBtn(g,rx+22,sy+sh-62,196,L"Abrir iluminação",H_GOTO,3);
    } else if(g_page==1){
        PageHead(g,W,L"Sensibilidade",L"Níveis do sensor e velocidade do ponteiro, separados como deve ser.");
        float py=186;
        Panel(g,cx,py,cw,300);
        DrawText(g,L"Níveis de DPI do sensor",21,FontStyleBold,CText(),RectF(cx+22,py+20,440,28));
        DrawText(g,L"Seleção única, como referência visual do nível escolhido.",14,FontStyleRegular,CSub(),RectF(cx+22,py+52,cw-44,20));
        DrawText(g,DPI_LABELS[g_dpiRef],40,FontStyleBold,CText(),RectF(cx+22,py+86,150,50));
        DrawText(g,L"DPI",17,FontStyleBold,CSub(),RectF(cx+150,py+108,60,22));
        DpiChips(g,cx+22,py+152,cw-44);
        DrawText(g,L"O KP-MU021 troca o DPI só pelo botão físico do mouse: nenhum programa consegue aplicar por software. Selecione aqui o nível que você deixou no mouse para manter a referência.",
                 14,FontStyleRegular,CSub(),RectF(cx+22,py+212,cw-44,44));
        float sy=py+322;
        Panel(g,cx,sy,cw,H-sy-36);
        DrawText(g,L"Velocidade do ponteiro (Windows)",21,FontStyleBold,CText(),RectF(cx+22,sy+20,520,28));
        DrawText(g,g_selected==0?L"Perfil Padrão: neutra, a velocidade original do Windows, sem ajuste.":
                 L"Sensibilidade fina do perfil "+p.name+L", aplicada de verdade pelo app. Arraste a barra.",
                 14,FontStyleRegular,CSub(),RectF(cx+22,sy+52,cw-44,20));
        float bx=cx+22, bw=cw-170, by=sy+118;
        g_sensBarX=bx; g_sensBarW=bw;
        auto* bar=RoundRect(bx,by,bw,6,3);
        SolidBrush bf(CElev()); g.FillPath(&bf,bar); delete bar;
        if(g_sensShown<0) g_sensShown=p.sensitivity;
        float frac=(g_sensShown-1)/19.0f;
        if(g_selected!=0){
            auto* fillb=RoundRect(bx,by,bw*frac,6,3);
            SolidBrush vf(CLav()); g.FillPath(&vf,fillb); delete fillb;
            float kr=(g_dragSens||g_hover==H_SENS*100)?12.0f:10.0f;
            if(g_dragSens){ GraphicsPath gh; gh.AddEllipse(bx+bw*frac-24,by-21,48.0f,48.0f);
                PathGradientBrush gb(&gh); gb.SetCenterColor(Color(110,184,167,255));
                Color gs2[]={Color(0,184,167,255)}; INT gn2=1; gb.SetSurroundColors(gs2,&gn2); g.FillPath(&gb,&gh); }
            auto* knob=RoundRect(bx+bw*frac-kr,by+3-kr,kr*2,kr*2,kr);
            SolidBrush kb(CText()); g.FillPath(&kb,knob); delete knob;
            AddHit(bx,by-14,bw,34,H_SENS);
        }
        DrawText(g,g_selected==0?std::wstring(L"Neutra"):std::to_wstring(p.sensitivity)+L" de 20",
                 16,FontStyleBold,CText(),RectF(bx+bw+18,by-8,110,22));
        DrawText(g,L"Precisão do ponteiro: desligada (recomendado para jogo). Para mira, DPI baixo no mouse e ajuste aqui e dentro do jogo.",
                 14,FontStyleRegular,CSub(),RectF(cx+22,sy+164,cw-44,22));
        DrawText(g,L"Perfil em edição: "+p.name+L"  ·  troque em Perfis.",14,FontStyleRegular,CLav(),RectF(cx+22,sy+194,cw-44,22));
    } else if(g_page==2){
        PageHead(g,W,L"Botões",L"Consulte as entradas e as opções de atribuição disponíveis.");
        float py=186, ph=H-py-36;
        float mw=cw*0.42f;
        Panel(g,cx,py,mw,ph);
        DrawText(g,L"Mapa de botões",21,FontStyleBold,CText(),RectF(cx+22,py+20,320,28));
        DrawText(g,L"Ilustração conceitual para seleção.",14,FontStyleRegular,CSub(),RectF(cx+22,py+52,mw-44,20));
        DrawMouse(g,cx+mw/2,py+ph/2+16,190,300,true);
        DrawText(g,L"Posições a validar no dispositivo.",14,FontStyleRegular,CSub(),RectF(cx+22,py+ph-40,mw-44,20));
        float lx=cx+mw+22, lw=cw-mw-22;
        Panel(g,lx,py,lw,ph);
        DrawText(g,L"Atribuições",21,FontStyleBold,CText(),RectF(lx+22,py+20,320,28));
        DrawText(g,L"Perfil "+p.name+L". Clique numa linha editável para trocar a ação.",14,FontStyleRegular,CSub(),RectF(lx+22,py+52,lw-44,20));
        float y=py+92;
        auto numRow=[&](int n,const std::wstring& name,const std::wstring& sub,
                        const std::wstring& key,int hitId,bool enabled=true){
            auto* c=RoundRect(lx+22,y+16,28,28,14);
            SolidBrush fb(CSelBg()); g.FillPath(&fb,c);
            Pen ep(CLine(),1); g.DrawPath(&ep,c); delete c;
            DrawText(g,std::to_wstring(n),13,FontStyleBold,CText(),RectF(lx+22,y+22,28,18),StringAlignmentCenter);
            Row(g,lx+66,y-4,lw-88,name,sub,key,hitId,0,enabled);
            y+=54;
        };
        numRow(1,L"Clique principal",L"Ação padrão",L"",0,false);
        numRow(2,L"Clique secundário",L"Ação padrão",L"",0,false);
        numRow(3,L"Clique da roda",L"Ação padrão",L"",0,false);
        numRow(4,L"Botão lateral 1 (frente)",g_selected==0?std::wstring(L"Função original (perfil Padrão)"):ACTIONS[p.side1].label,
               g_selected==0?std::wstring(L""):std::wstring(L"trocar"),H_SIDE1,g_selected!=0);
        numRow(5,L"Botão lateral 2 (trás)",g_selected==0?std::wstring(L"Função original (perfil Padrão)"):ACTIONS[p.side2].label,
               g_selected==0?std::wstring(L""):std::wstring(L"trocar"),H_SIDE2,g_selected!=0);
        numRow(6,L"Botão de DPI",L"Troca no botão físico do mouse",L"",0,false);
        numRow(7,L"Botão de RGB",L"Troca no botão físico do mouse",L"",0,false);
        y+=2;
        Row(g,lx+22,y-4,lw-44,L"Macro do perfil",g_selected==0?std::wstring(L"Sem macro"):p.macroName+L"  ·  "+p.macroSteps,
            g_selected==0?std::wstring(L""):std::wstring(L"editar"),H_MACROEDIT,0,g_selected!=0); y+=54;
        Row(g,lx+22,y-4,lw-44,L"Rodinha",WHEEL_MODES[p.wheel],
            g_selected==0?std::wstring(L""):std::wstring(L"trocar"),H_WHEEL,0,g_selected!=0);
    } else if(g_page==3){
        PageHead(g,W,L"Iluminação",L"Prévia do efeito e o que dá para ajustar de verdade.");
        float py=186, ph=H-py-36;
        float mw=cw*0.46f;
        Panel(g,cx,py,mw,ph,true);
        DrawText(g,L"Prévia da iluminação RGB",21,FontStyleBold,CText(),RectF(cx+22,py+20,mw-44,28));
        DrawMouse(g,cx+mw/2,py+ph/2+20,200,320);
        float lx=cx+mw+22, lw=cw-mw-22;
        Panel(g,lx,py,lw,ph);
        DrawText(g,L"Efeito",21,FontStyleBold,CText(),RectF(lx+22,py+20,320,28));
        DrawText(g,L"Referência visual do efeito que você deixou no mouse.",14,FontStyleRegular,CSub(),RectF(lx+22,py+52,lw-44,20));
        float y=py+96;
        for(int i=0;i<3;i++){ Chip(g,lx+22+i*((lw-64)/3+10),y,(lw-64)/3,RGB_EFFECTS[i],i==g_rgbRef,H_RGB,i); }
        y+=64;
        DrawText(g,L"Selecionado: "+std::wstring(RGB_EFFECTS[g_rgbRef]),16,FontStyleBold,CText(),RectF(lx+22,y,lw-44,22)); y+=40;
        DrawText(g,L"A cor e o efeito do RGB trocam só pelo botão físico do KP-MU021: nenhum programa consegue aplicar por software. Esta tela guarda a sua referência e mostra a prévia.",
                 14,FontStyleRegular,CSub(),RectF(lx+22,y,lw-44,66)); y+=86;
        Row(g,lx+22,y,lw-44,L"Brilho",L"Indisponível por software",L"",0,0,false); y+=62;
        Row(g,lx+22,y,lw-44,L"Velocidade do efeito",L"Indisponível por software",L"",0,0,false);
    } else if(g_page==4){
        PageHead(g,W,L"Perfis",L"Conjuntos locais por programa, com troca automática.");
        float py=186, ph=H-py-36;
        float lw=cw*0.44f;
        Panel(g,cx,py,lw,ph);
        DrawText(g,L"Seus perfis",21,FontStyleBold,CText(),RectF(cx+22,py+20,320,28));
        DrawText(g,L"O Padrão carrega ao abrir e é fixo.",14,FontStyleRegular,CSub(),RectF(cx+22,py+52,lw-44,20));
        float y=py+92;
        for(size_t i=0;i<g_profiles.size()&&y<py+ph-110;i++){
            float hov=(g_hover==H_PROFILE*100+(int)i)?g_hoverAmt:0;
            bool sel=(int)i==g_selected;
            auto* pth=RoundRect(cx+22,y,lw-44,52,12);
            SolidBrush fb(sel?CSelBg():Mix(CElev(),CSelBg(),hov*0.6f)); g.FillPath(&fb,pth);
            Pen ep(sel?CLav():CLine(),sel?1.6f:1.0f); g.DrawPath(&ep,pth); delete pth;
            DrawText(g,g_profiles[i].name,15,FontStyleBold,CText(),RectF(cx+40,y+8,lw-150,20));
            DrawText(g,i==0?std::wstring(L"Sem configuração · fixo"):
                     (g_profiles[i].process.empty()?std::wstring(L"Manual"):g_profiles[i].process),
                     13,FontStyleRegular,CSub(),RectF(cx+40,y+29,lw-150,18));
            if((int)i==g_active)
                DrawText(g,L"ativo",13,FontStyleBold,CLav(),RectF(cx+lw-110,y+16,66,20),StringAlignmentFar);
            AddHit(cx+22,y,lw-44,52,H_PROFILE,(int)i);
            y+=62;
        }
        ActionBtn(g,cx+22,py+ph-62,170,L"+ Novo perfil",H_NEW,0,true);
        if(g_selected!=0) ActionBtn(g,cx+204,py+ph-62,190,L"Apagar este perfil",H_DEL,0);
        else DrawText(g,L"Perfil padrão (fixo)",14,FontStyleRegular,CSub(),RectF(cx+204,py+ph-50,190,20));
        float rx=cx+lw+22, rw=cw-lw-22;
        Panel(g,rx,py,rw,ph);
        DrawText(g,p.name,21,FontStyleBold,CText(),RectF(rx+22,py+20,rw-44,28));
        DrawText(g,g_selected==0?L"Sem remapeamento: botões, rodinha e sensibilidade originais.":
                 (g_autoProfile?L"Entra sozinho quando o programa abre.":L"Troca automática desligada em Configurações."),
                 14,FontStyleRegular,CSub(),RectF(rx+22,py+52,rw-44,20));
        float ry=py+92;
        Row(g,rx+22,ry,rw-44,L"Programa",g_selected==0?std::wstring(L"Nenhum (sempre ao abrir)"):
            (p.process.empty()?std::wstring(L"Manual"):p.process),
            g_selected==0?std::wstring(L""):std::wstring(L"editar"),H_PROCESS,0,g_selected!=0); ry+=62;
        Row(g,rx+22,ry,rw-44,L"Botão lateral 1",ACTIONS[p.side1].label,
            g_selected==0?std::wstring(L""):std::wstring(L"trocar"),H_SIDE1,0,g_selected!=0); ry+=62;
        Row(g,rx+22,ry,rw-44,L"Botão lateral 2",ACTIONS[p.side2].label,
            g_selected==0?std::wstring(L""):std::wstring(L"trocar"),H_SIDE2,0,g_selected!=0); ry+=62;
        Row(g,rx+22,ry,rw-44,L"Macro",g_selected==0?std::wstring(L"Sem macro"):p.macroName+L"  ·  "+p.macroSteps,
            g_selected==0?std::wstring(L""):std::wstring(L"editar"),H_MACROEDIT,0,g_selected!=0); ry+=62;
        Row(g,rx+22,ry,rw-44,L"Nome da macro",g_selected==0?std::wstring(L"Sem macro"):p.macroName,
            g_selected==0?std::wstring(L""):std::wstring(L"editar"),H_MACRONAME,0,g_selected!=0); ry+=62;
        Row(g,rx+22,ry,rw-44,L"Sensibilidade fina",g_selected==0?std::wstring(L"Neutra (original do Windows)"):
            std::to_wstring(p.sensitivity)+L" de 20",L"abrir",H_GOTO,1); ry+=62;
        Row(g,rx+22,ry,rw-44,L"Rodinha",WHEEL_MODES[p.wheel],
            g_selected==0?std::wstring(L""):std::wstring(L"trocar"),H_WHEEL,0,g_selected!=0);
    } else {
        PageHead(g,W,L"Configurações",L"Inicialização, bandeja e atualizações do Velkyns Mouse.");
        float py=186;
        Panel(g,cx,py,cw,H-py-36);
        float y=py+24;
        Row(g,cx+22,y,cw-44,L"Troca automática de perfil",g_autoProfile?L"Ligada":L"Desligada",L"alternar",H_AUTOPROF); y+=62;
        Row(g,cx+22,y,cw-44,L"Iniciar com o Windows",AutostartOn()?L"Sim, na bandeja":L"Não",L"alternar",H_AUTOSTART); y+=62;
        const wchar_t* um[]={L"Desligado",L"Só avisar",L"Automático"};
        Row(g,cx+22,y,cw-44,L"Atualização pelo GitHub",um[g_updateMode],L"trocar",H_UPDMODE); y+=62;
        Row(g,cx+22,y,cw-44,L"Versão atual",VERSION,L"verificar agora",H_CHECKNOW); y+=76;
        if(!g_updateMsg.empty()){
            auto* pth=RoundRect(cx+22,y,cw-44,54,12);
            SolidBrush fb(CSelBg()); g.FillPath(&fb,pth);
            Pen ep(CLav(),1); g.DrawPath(&ep,pth); delete pth;
            DrawText(g,g_updateMsg,14,FontStyleBold,CText(),RectF(cx+40,y+16,cw-80,24));
            y+=70;
        }
        DrawText(g,L"Fechar a janela mantém o app na bandeja do Windows, com os perfis funcionando. Para sair de vez, botão direito no ícone da bandeja, Sair.",
                 14,FontStyleRegular,CSub(),RectF(cx+22,y,cw-44,44)); y+=56;
        DrawText(g,L"DPI e RGB são do botão físico do KP-MU021; o app cuida de perfis, botões laterais, macros, sensibilidade fina e rodinha.",
                 14,FontStyleRegular,CSub(),RectF(cx+22,y,cw-44,44));
    }
    g.Restore(st);
    DrawText(g,L"Velkyns Mouse "+std::wstring(VERSION),12,FontStyleRegular,CDim(),RectF(264,H-26,300,18));
}

// ---------- splash autoral curta (<1 s), sem flicker ----------
// A janela principal nasce mostrada e pre-renderizada ATRAS da splash,
// que a cobre por inteiro; ao sair, a splash so some e revela o app
// pronto. Sem tela preta, sem espera, sem AnimateWindow.
static HWND g_splash=nullptr; static int g_splashT=0;
static const int SPLASH_MS=820;
static LRESULT CALLBACK SplashProc(HWND h,UINT m,WPARAM w,LPARAM l){
    if(m==WM_TIMER){
        g_splashT+=16;
        int a=255;
        if(g_splashT<160) a=(int)(255*g_splashT/160.0);
        else if(g_splashT>SPLASH_MS-220) a=(int)(255*std::max(0.0,(SPLASH_MS-g_splashT)/220.0));
        SetLayeredWindowAttributes(h,0,(BYTE)std::clamp(a,0,255),LWA_ALPHA);
        InvalidateRect(h,nullptr,FALSE);
        if(g_splashT>=SPLASH_MS){ KillTimer(h,1); DestroyWindow(h); g_splash=nullptr;
            if(g_hwnd){ ShowWindow(g_hwnd,SW_SHOW); SetForegroundWindow(g_hwnd); } }
        return 0;
    }
    if(m==WM_ERASEBKGND) return 1;
    if(m==WM_PAINT){
        PAINTSTRUCT ps; HDC dc=BeginPaint(h,&ps);
        RECT rc; GetClientRect(h,&rc);
        HDC mem=CreateCompatibleDC(dc);
        HBITMAP bmp=CreateCompatibleBitmap(dc,rc.right,rc.bottom);
        HGDIOBJ old=SelectObject(mem,bmp);
        Graphics g(mem); g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(TextRenderingHintAntiAlias);
        SolidBrush bg(CBg()); g.FillRectangle(&bg,0,0,rc.right,rc.bottom);
        float cx=rc.right/2.0f, cy=rc.bottom/2.0f;
        double t=std::min(1.0,g_splashT/520.0);
        double ease=1-pow(1-t,3);
        int A=(int)(255*ease);
        // painel central como na visão geral
        float pw=std::min(560.0f,rc.right*0.6f), ph=330;
        Panel(g,cx-pw/2,cy-ph/2,pw,ph,true);
        DrawText(g,L"Prévia do dispositivo",12,FontStyleBold,CDim(A),RectF(cx-pw/2+22,cy-ph/2+18,300,18));
        DrawMouse(g,cx-130,cy+16,128,205);
        float ix=cx+6;
        DrawText(g,L"Dispositivo conectado",14,FontStyleBold,CLav(A),RectF(ix,cy-96,260,20));
        DrawText(g,L"KNUP",30,FontStyleBold,CText(A),RectF(ix,cy-70,260,38));
        DrawText(g,L"KP-MU021",30,FontStyleBold,CText(A),RectF(ix,cy-34,260,38));
        DrawText(g,L"Mouse gamer com fio",15,FontStyleRegular,CSub(A),RectF(ix,cy+10,260,20));
        DrawText(g,L"7 botões  ·  7.200 DPI  ·  RGB",14,FontStyleBold,CText(A),RectF(ix,cy+44,280,20));
        // marca + barra de progresso lavanda
        { auto* logo=RoundRect(cx-92,cy-ph/2-72,36,36,11);
          SolidBrush lf(Color(A,52,43,89)); g.FillPath(&lf,logo); delete logo;
          PointF v[]={PointF(cx-85,cy-ph/2-60),PointF(cx-74,cy-ph/2-45),PointF(cx-63,cy-ph/2-60),
                      PointF(cx-69,cy-ph/2-60),PointF(cx-74,cy-ph/2-52),PointF(cx-79,cy-ph/2-60)};
          SolidBrush vf(CLav(A)); g.FillPolygon(&vf,v,6); }
        DrawText(g,L"Velkyns Mouse",23,FontStyleBold,CText(A),RectF(cx-46,cy-ph/2-70,240,30));
        float bw=220*(float)std::min(1.0,g_splashT/760.0);
        auto* track=RoundRect(cx-110,cy+ph/2+34,220,5,2);
        SolidBrush tf(CElev(A)); g.FillPath(&tf,track); delete track;
        if(bw>4){ auto* fillb=RoundRect(cx-110,cy+ph/2+34,bw,5,2);
          SolidBrush vf2(CLav(A)); g.FillPath(&vf2,fillb); delete fillb; }
        BitBlt(dc,0,0,rc.right,rc.bottom,mem,0,0,SRCCOPY);
        SelectObject(mem,old); DeleteObject(bmp); DeleteDC(mem);
        EndPaint(h,&ps); return 0;
    }
    return DefWindowProcW(h,m,w,l);
}
static void ShowSplash(){
    WNDCLASSW wc={}; wc.lpfnWndProc=SplashProc; wc.hInstance=g_inst;
    wc.lpszClassName=L"VelkynsMouseSplash"; wc.hCursor=LoadCursor(nullptr,IDC_ARROW);
    RegisterClassW(&wc);
    // principal mostrada e pintada atras; splash cobre o retangulo inteiro
    ShowWindow(g_hwnd,SW_SHOWNOACTIVATE);
    UpdateWindow(g_hwnd);
    RECT wr; GetWindowRect(g_hwnd,&wr);
    g_splash=CreateWindowExW(WS_EX_LAYERED|WS_EX_TOPMOST|WS_EX_TOOLWINDOW,
        L"VelkynsMouseSplash",L"",WS_POPUP,wr.left,wr.top,
        wr.right-wr.left,wr.bottom-wr.top,nullptr,nullptr,g_inst,nullptr);
    SetLayeredWindowAttributes(g_splash,0,0,LWA_ALPHA);
    ShowWindow(g_splash,SW_SHOW);
    UpdateWindow(g_splash);
    SetTimer(g_splash,1,16,nullptr);
}

// ---------- dialogo simples de texto ----------
static std::wstring g_promptResult; static bool g_promptOk=false;
static HWND g_promptEdit=nullptr;
static LRESULT CALLBACK PromptProc(HWND h,UINT m,WPARAM w,LPARAM l){
    if(m==WM_COMMAND){
        if(LOWORD(w)==IDOK){ wchar_t buf[512]; GetWindowTextW(g_promptEdit,buf,512);
            g_promptResult=buf; g_promptOk=true; DestroyWindow(h); }
        if(LOWORD(w)==IDCANCEL){ g_promptOk=false; DestroyWindow(h); }
        return 0;
    }
    if(m==WM_PAINT){
        PAINTSTRUCT ps; HDC dc=BeginPaint(h,&ps); RECT rc; GetClientRect(h,&rc);
        Graphics g(dc); g.SetSmoothingMode(SmoothingModeAntiAlias);
        SolidBrush bg(CBg()); g.FillRectangle(&bg,0,0,rc.right,rc.bottom);
        EndPaint(h,&ps); return 0;
    }
    if(m==WM_CTLCOLORSTATIC||m==WM_CTLCOLOREDIT){
        HDC dc=(HDC)w; SetTextColor(dc,RGB(243,242,248)); SetBkColor(dc,RGB(27,29,39));
        static HBRUSH br=CreateSolidBrush(RGB(27,29,39)); return (LRESULT)br;
    }
    return DefWindowProcW(h,m,w,l);
}
static bool PromptText(const wchar_t* title,const wchar_t* label,const std::wstring& initial,std::wstring& out){
    WNDCLASSW wc={}; wc.lpfnWndProc=PromptProc; wc.hInstance=g_inst;
    wc.lpszClassName=L"VelkynsMousePrompt"; wc.hCursor=LoadCursor(nullptr,IDC_ARROW);
    RegisterClassW(&wc);
    RECT pr; GetWindowRect(g_hwnd,&pr);
    int w=460,h=196;
    HWND dlg=CreateWindowExW(WS_EX_TOPMOST,L"VelkynsMousePrompt",title,
        WS_POPUP|WS_CAPTION|WS_SYSMENU,pr.left+(pr.right-pr.left-w)/2,pr.top+(pr.bottom-pr.top-h)/2,
        w,h,g_hwnd,nullptr,g_inst,nullptr);
    DarkTitle(dlg);
    HFONT font=CreateFontW(-15,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
        OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
    HWND lab=CreateWindowW(L"STATIC",label,WS_CHILD|WS_VISIBLE,24,18,w-48,22,dlg,nullptr,g_inst,nullptr);
    SendMessageW(lab,WM_SETFONT,(WPARAM)font,TRUE);
    g_promptEdit=CreateWindowExW(WS_EX_CLIENTEDGE,L"EDIT",initial.c_str(),
        WS_CHILD|WS_VISIBLE|ES_AUTOHSCROLL,24,48,w-48,30,dlg,nullptr,g_inst,nullptr);
    SendMessageW(g_promptEdit,WM_SETFONT,(WPARAM)font,TRUE);
    HWND ok=CreateWindowW(L"BUTTON",L"Salvar",WS_CHILD|WS_VISIBLE|BS_DEFPUSHBUTTON,
        w-216,104,92,34,dlg,(HMENU)IDOK,g_inst,nullptr);
    HWND ca=CreateWindowW(L"BUTTON",L"Cancelar",WS_CHILD|WS_VISIBLE,
        w-116,104,92,34,dlg,(HMENU)IDCANCEL,g_inst,nullptr);
    SendMessageW(ok,WM_SETFONT,(WPARAM)font,TRUE);
    SendMessageW(ca,WM_SETFONT,(WPARAM)font,TRUE);
    EnableWindow(g_hwnd,FALSE);
    ShowWindow(dlg,SW_SHOW); SetForegroundWindow(dlg); SetFocus(g_promptEdit);
    SendMessageW(g_promptEdit,EM_SETSEL,0,-1);
    g_promptOk=false;
    MSG msg;
    while(IsWindow(dlg)&&GetMessageW(&msg,nullptr,0,0)>0){
        if(!IsDialogMessageW(dlg,&msg)){ TranslateMessage(&msg); DispatchMessageW(&msg); }
    }
    EnableWindow(g_hwnd,TRUE); SetForegroundWindow(g_hwnd);
    DeleteObject(font);
    if(g_promptOk) out=g_promptResult;
    return g_promptOk;
}

// ---------- janela principal ----------
static void TrayMenu(){
    HMENU menu=CreatePopupMenu();
    AppendMenuW(menu,MF_STRING,1,L"Abrir o Velkyns Mouse");
    AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
    for(size_t i=0;i<g_profiles.size();i++)
        AppendMenuW(menu,MF_STRING|( (int)i==g_active?MF_CHECKED:0),100+i,
            (L"Perfil: "+g_profiles[i].name).c_str());
    AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
    AppendMenuW(menu,MF_STRING,2,L"Sair");
    POINT pt; GetCursorPos(&pt);
    SetForegroundWindow(g_hwnd);
    int cmd=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_RIGHTBUTTON,pt.x,pt.y,0,g_hwnd,nullptr);
    DestroyMenu(menu);
    if(cmd==1){ if(g_splash) SetForegroundWindow(g_splash);
        else { ShowWindow(g_hwnd,SW_SHOW); SetForegroundWindow(g_hwnd); } }
    else if(cmd==2) PostMessageW(g_hwnd,WM_DESTROY,0,0);
    else if(cmd>=100) SetActive(cmd-100);
}
static void HandleHit(int id,int arg,float mx){
    if(g_profiles.empty()&&id!=H_NEW) return;
    Profile* p=g_profiles.empty()?nullptr:&g_profiles[g_selected];
    // perfil Padrao e fixo: sem remapeamento, nao edita nem apaga
    if(g_selected==0&&(id==H_SIDE1||id==H_SIDE2||id==H_WHEEL||id==H_SENS||
       id==H_MACRO||id==H_MACROEDIT||id==H_MACRONAME||id==H_PROCESS||id==H_DEL)){
        InvalidateRect(g_hwnd,nullptr,FALSE); return;
    }
    switch(id){
    case H_NAV: if(arg!=g_page){ g_page=arg; g_trans=0; StartAnim(); } break;
    case H_PROFILE: if(arg!=g_selected){ g_selected=arg; g_trans=0; g_sensShown=-1; StartAnim(); } SetActive(arg); break;
    case H_SIDE1: p->side1=(p->side1+1)%NACTIONS; SaveConfig(); break;
    case H_SIDE2: p->side2=(p->side2+1)%NACTIONS; SaveConfig(); break;
    case H_WHEEL: p->wheel=(p->wheel+1)%4; SaveConfig(); break;
    case H_DPI: g_dpiRef=arg; SaveConfig(); break;
    case H_RGB: g_rgbRef=arg; SaveConfig(); break;
    case H_GOTO: if(arg!=g_page){ g_page=arg; g_trans=0; StartAnim(); } break;
    case H_SENS: {
        float frac=std::clamp((mx-g_sensBarX)/std::max(1.0f,g_sensBarW),0.0f,1.0f);
        p->sensitivity=1+(int)std::round(frac*19);
        if(g_selected==g_active) ApplySensitivity();
        SaveConfig(); break; }
    case H_NEW: { std::wstring name;
        if(PromptText(L"Novo perfil",L"Nome do perfil (ex.: o nome do jogo):",L"",name)&&!name.empty()){
            Profile np; np.name=name; g_profiles.push_back(np);
            g_selected=(int)g_profiles.size()-1; SaveConfig();
        } break; }
    case H_DEL:
        if(g_selected!=0&&g_profiles.size()>1){
            g_profiles.erase(g_profiles.begin()+g_selected);
            g_selected=std::max(0,g_selected-1);
            g_active=std::min(g_active,(int)g_profiles.size()-1);
            ApplySensitivity(); SaveConfig();
        } break;
    case H_PROCESS: { std::wstring v;
        if(PromptText(L"Programa do perfil",L"Arquivo do programa (ex.: Warframe.x64.exe). Vazio = manual:",p->process,v)){
            p->process=v; SaveConfig(); } break; }
    case H_MACRO: case H_MACROEDIT: { std::wstring v;
        if(PromptText(L"Macro",L"Passos: tecla, atraso em ms, tecla... (ex.: 4,150,ctrl)",p->macroSteps,v)){
            p->macroSteps=v; SaveConfig(); } break; }
    case H_MACRONAME: { std::wstring v;
        if(PromptText(L"Macro",L"Nome da macro:",p->macroName,v)&&!v.empty()){
            p->macroName=v; SaveConfig(); } break; }
    case H_AUTOPROF: g_autoProfile=!g_autoProfile; SaveConfig(); break;
    case H_AUTOSTART: SetAutostart(!AutostartOn()); break;
    case H_UPDMODE: g_updateMode=(g_updateMode+1)%3; SaveConfig(); break;
    case H_CHECKNOW: g_updateMsg=L"Verificando..."; CheckUpdate(true); break;
    }
    InvalidateRect(g_hwnd,nullptr,FALSE);
}
static LRESULT CALLBACK WndProc(HWND h,UINT m,WPARAM w,LPARAM l){
    switch(m){
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC dc=BeginPaint(h,&ps); RECT rc; GetClientRect(h,&rc);
        static HDC mem=nullptr; static HBITMAP bmp=nullptr; static int bw=0,bh=0;
        if(!mem||bw!=rc.right||bh!=rc.bottom){
            if(bmp) DeleteObject(bmp); if(mem) DeleteDC(mem);
            mem=CreateCompatibleDC(dc);
            bmp=CreateCompatibleBitmap(dc,rc.right,rc.bottom);
            SelectObject(mem,bmp); bw=rc.right; bh=rc.bottom;
        }
        Graphics g(mem); g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(TextRenderingHintAntiAlias);
        g.ScaleTransform(g_scale,g_scale);
        PaintMain(g,rc.right/g_scale,rc.bottom/g_scale);
        BitBlt(dc,0,0,rc.right,rc.bottom,mem,0,0,SRCCOPY);
        EndPaint(h,&ps); return 0; }
    case WM_ERASEBKGND: return 1;
    case WM_LBUTTONDOWN: {
        float mx=GET_X_LPARAM(l)/g_scale, my=GET_Y_LPARAM(l)/g_scale;
        for(auto&hit:g_hits){
            if(mx>=hit.r.X&&mx<=hit.r.X+hit.r.Width&&my>=hit.r.Y&&my<=hit.r.Y+hit.r.Height){
                g_press=hit.id*100+hit.arg; g_pressAmt=1; StartAnim();
                if(hit.id==H_SENS){ g_dragSens=true; SetCapture(h); }
                HandleHit(hit.id,hit.arg,mx); break;
            }
        } return 0; }
    case WM_LBUTTONUP:
        if(g_dragSens){ g_dragSens=false; ReleaseCapture(); InvalidateRect(h,nullptr,FALSE); }
        return 0;
    case WM_MOUSEMOVE: {
        float mx=GET_X_LPARAM(l)/g_scale, my=GET_Y_LPARAM(l)/g_scale;
        if(g_dragSens){ HandleHit(H_SENS,0,mx); return 0; }
        int hov=-1;
        for(auto&hit:g_hits) if(mx>=hit.r.X&&mx<=hit.r.X+hit.r.Width&&
            my>=hit.r.Y&&my<=hit.r.Y+hit.r.Height) hov=hit.id*100+hit.arg;
        if(hov!=g_hover){ g_hover=hov; StartAnim(); }
        TRACKMOUSEEVENT tme={sizeof(tme),TME_LEAVE,h,0}; TrackMouseEvent(&tme);
        return 0; }
    case WM_MOUSELEAVE:
        g_hover=-1; StartAnim(); return 0;
    case WM_TIMER:
        if(w==2) PollForeground();
        if(w==3){
            bool busy=false;
            auto step=[&](float& v,float target,float k){
                v+=(target-v)*k;
                if(fabsf(target-v)>0.01f) busy=true; else v=target;
            };
            step(g_hoverAmt,g_hover>=0?1.0f:0.0f,0.25f);
            step(g_pressAmt,0,0.18f); if(g_pressAmt>0.01f) busy=true;
            if(g_navPillY>=0) step(g_navPillY,g_navPillTY,0.22f);
            if(g_profPillX>=0){ step(g_profPillX,g_profPillTX,0.22f); step(g_profPillW,g_profPillTW,0.22f); }
            if(g_trans<1){ g_trans=std::min(1.0f,g_trans+16.0f/240.0f); busy=true; }
            for(int i=0;i<2;i++){ g_sideGlow[i]*=0.88f; if(g_sideGlow[i]>0.01f) busy=true; }
            g_wheelGlow*=0.88f; if(g_wheelGlow>0.01f) busy=true;
            if(!g_profiles.empty()&&g_sensShown>=0)
                step(g_sensShown,(float)g_profiles[g_selected].sensitivity,0.25f);
            InvalidateRect(h,nullptr,FALSE);
            if(!busy) KillTimer(h,3);
        }
        return 0;
    case WM_APP+9: // botao lateral/rodinha fisico (do hook, sem bloquear)
        if(w<2) g_sideGlow[w]=l?1.0f:std::max(g_sideGlow[w],0.55f);
        else g_wheelGlow=1.0f;
        StartAnim();
        return 0;
    case WM_APP+7: { auto* m=(std::wstring*)l; if(m){ g_updateMsg=*m; delete m; }
        InvalidateRect(h,nullptr,FALSE); return 0; }
    case WM_APP+8: // bandeja
        if(l==WM_LBUTTONDBLCLK){ if(g_splash) SetForegroundWindow(g_splash);
            else { ShowWindow(h,SW_SHOW); SetForegroundWindow(h); } }
        else if(l==WM_RBUTTONUP) TrayMenu();
        return 0;
    case WM_CLOSE: ShowWindow(h,SW_HIDE); return 0; // mora na bandeja
    case WM_DESTROY:
        SystemParametersInfoW(SPI_SETMOUSESPEED,0,(PVOID)(INT_PTR)g_origSpeed,SPIF_SENDCHANGE);
        if(g_hook) UnhookWindowsHookEx(g_hook);
        if(g_trayAdded) Shell_NotifyIconW(NIM_DELETE,&g_tray);
        PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(h,m,w,l);
}
int WINAPI wWinMain(HINSTANCE inst,HINSTANCE,LPWSTR cmd,int){
    g_inst=inst;
    HANDLE mutex=CreateMutexW(nullptr,TRUE,L"VelkynsMouseSingle");
    if(GetLastError()==ERROR_ALREADY_EXISTS){
        // ja rodando (bandeja ou splash): sem splash nova, so traz a janela
        HWND splash=FindWindowW(L"VelkynsMouseSplash",nullptr);
        if(splash){ SetForegroundWindow(splash); return 0; }
        HWND other=FindWindowW(L"VelkynsMouse",nullptr);
        if(other){ ShowWindow(other,SW_SHOW); SetForegroundWindow(other); }
        return 0;
    }
    bool trayOnly=wcsstr(cmd,L"/tray")!=nullptr;
    ULONG_PTR token; GdiplusStartupInput gi; GdiplusStartup(&token,&gi,nullptr);
    CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    HDC dc=GetDC(nullptr); g_scale=GetDeviceCaps(dc,LOGPIXELSX)/96.0f; ReleaseDC(nullptr,dc);
    if(g_scale<1) g_scale=1;
    LoadConfig();
    SystemParametersInfoW(SPI_GETMOUSESPEED,0,&g_origSpeed,0);
    if(!g_profiles.empty())
        g_profiles[0].sensitivity=std::clamp(g_origSpeed,1,20); // neutra
    WNDCLASSW wc={}; wc.lpfnWndProc=WndProc; wc.hInstance=inst;
    wc.lpszClassName=L"VelkynsMouse"; wc.hCursor=LoadCursor(nullptr,IDC_ARROW);
    wc.hIcon=LoadIconW(inst,MAKEINTRESOURCEW(1));
    RegisterClassW(&wc);
    RECT wa; SystemParametersInfoW(SPI_GETWORKAREA,0,&wa,0);
    int W=std::min((int)(1440*g_scale),(int)(wa.right-wa.left));
    int H=std::min((int)(900*g_scale),(int)(wa.bottom-wa.top));
    int x=wa.left+((wa.right-wa.left)-W)/2, y=wa.top+((wa.bottom-wa.top)-H)/2;
    g_hwnd=CreateWindowExW(0,L"VelkynsMouse",L"Velkyns Mouse",
        WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX,x,y,W,H,nullptr,nullptr,inst,nullptr);
    DarkTitle(g_hwnd);
    // bandeja
    g_tray.cbSize=sizeof(g_tray); g_tray.hWnd=g_hwnd; g_tray.uID=1;
    g_tray.uFlags=NIF_ICON|NIF_MESSAGE|NIF_TIP;
    g_tray.uCallbackMessage=WM_APP+8;
    g_tray.hIcon=LoadIconW(inst,MAKEINTRESOURCEW(1));
    wcscpy_s(g_tray.szTip,L"Velkyns Mouse");
    g_trayAdded=Shell_NotifyIconW(NIM_ADD,&g_tray)!=FALSE;
    // hook global dos botões laterais e rodinha
    g_hook=SetWindowsHookExW(WH_MOUSE_LL,MouseHook,inst,0);
    ApplySensitivity();
    SetTimer(g_hwnd,2,500,nullptr);
    // janela principal nasce oculta; a splash e a unica coisa na tela
    // e ela mesma revela a janela ao terminar (fade no SplashProc)
    if(!trayOnly) ShowSplash();
    if(g_updateMode!=0) CheckUpdate(false);
    MSG msg;
    while(GetMessageW(&msg,nullptr,0,0)>0){ TranslateMessage(&msg); DispatchMessageW(&msg); }
    CloseHandle(mutex);
    GdiplusShutdown(token);
    return 0;
}
