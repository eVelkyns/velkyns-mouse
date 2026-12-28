// Velkyns Mouse 1.1.1 - configurador autoral para o Knup KP-MU021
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

static const wchar_t* VERSION = L"1.1.1";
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
static int g_page = 0;             // 0 Perfis 1 Botões 2 Macros 3 Sensibilidade 4 Rodinha 5 Ajustes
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
    s+=L",\n  \"updateMode\": "+std::to_wstring(g_updateMode)+L",\n  \"active\": "+std::to_wstring(g_active)+L",\n  \"profiles\": [\n";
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
        HINTERNET s=WinHttpOpen(L"VelkynsMouse/1.1.1",WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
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
                const wchar_t* hdr=L"Accept: application/vnd.github+json\r\nUser-Agent: VelkynsMouse/1.1.1\r\n";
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

// ---------- desenho ----------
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
       H_AUTOPROF,H_AUTOSTART,H_UPDMODE,H_CHECKNOW,H_MACROEDIT,H_MACRONAME };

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

static void DrawMouse(Graphics& g,float cx,float cy,float w,float h){
    // halo violeta contido
    GraphicsPath halo; halo.AddEllipse(cx-w*1.25f,cy-h*0.72f,w*2.5f,h*1.44f);
    PathGradientBrush hb(&halo);
    hb.SetCenterColor(Color(52,109,40,217)); hb.SetSurroundColors((Color[]){Color(0,109,40,217)},(INT[]){1});
    g.FillPath(&hb,&halo);
    float x=cx-w/2, y=cy-h/2;
    auto* body=RoundRect(x,y,w,h,w*0.52f);
    LinearGradientBrush bg(PointF(x,y),PointF(x+w*0.4f,y+h),Color(255,58,52,80),Color(255,24,20,38));
    g.FillPath(&bg,body);
    Pen edge(Color(255,112,100,148),1.8f); g.DrawPath(&edge,body);
    auto* inner=RoundRect(x+7,y+7,w-14,h-14,w*0.48f);
    Pen rim(Color(70,237,234,227),1.0f); g.DrawPath(&rim,inner); delete inner;
    delete body;
    Pen split(Color(255,104,94,138),1.4f);
    g.DrawLine(&split,cx,y+2,cx,y+h*0.40f);
    // rodinha acesa (pulsa quando gira de verdade)
    float wp=1+g_wheelGlow*0.35f;
    auto* wheel=RoundRect(cx-w*0.045f*wp,y+h*0.15f,w*0.09f*wp,h*0.19f,w*0.045f*wp);
    LinearGradientBrush wg(PointF(cx,y+h*0.15f),PointF(cx,y+h*0.34f),
        Mix(Color(255,226,214,255),Color(255,255,255,255),g_wheelGlow),
        Mix(Color(255,124,58,237),Color(255,183,166,245),g_wheelGlow));
    g.FillPath(&wg,wheel); delete wheel;
    // botões laterais
    for(int i=0;i<2;i++){
        float by=y+h*(i==0?0.485f:0.705f);
        float glow=g_sideGlow[i];
        if(glow>0.01f){ // halo ao apertar o botao fisico
            GraphicsPath gh; gh.AddEllipse(x-34.0f,by-16.0f,58.0f,h*0.18f+32);
            PathGradientBrush gb(&gh);
            gb.SetCenterColor(Color((int)(120*glow),139,92,246));
            gb.SetSurroundColors((Color[]){Color(0,139,92,246)},(INT[]){1});
            g.FillPath(&gb,&gh);
        }
        float bw2=8+glow*5;
        auto* b=RoundRect(x-bw2+3,by-glow*3,bw2,h*0.18f+glow*6,4);
        SolidBrush bb(Mix(i==0?Color(255,183,166,245):Color(255,104,94,138),
                          Color(255,237,234,227),glow));
        g.FillPath(&bb,b); delete b;
    }
    // pedestal
    LinearGradientBrush pg(PointF(cx-w*0.85f,0),PointF(cx+w*0.85f,0),Color(0,76,68,112),Color(0,76,68,112));
    pg.SetInterpolationColors((Color[]){Color(0,76,68,112),Color(255,76,68,112),Color(0,76,68,112)},
                             (REAL[]){0,0.5f,1},3);
    Pen pl(&pg,1.2f);
    g.DrawLine(&pl,cx-w*0.85f,cy+h/2+26,cx+w*0.85f,cy+h/2+26);
}

static const wchar_t* NAV[]={L"Perfis",L"Botões",L"Macros",L"Sensibilidade",L"Rodinha",L"Ajustes"};
static void Row(Graphics& g,float x,float y,float w,const std::wstring& small,const std::wstring& big,
                const std::wstring& key,int hitId){
    float hov=(g_hover==hitId*100)?g_hoverAmt:0;
    float prs=(g_press==hitId*100)?g_pressAmt:0;
    if(hov>0.01f||prs>0.01f){
        auto* bg2=RoundRect(x-8,y+3,w+16,48,10);
        SolidBrush fb(Color((int)(16*hov+34*prs),167,139,250));
        g.FillPath(&fb,bg2); delete bg2;
    }
    Pen line(LineC(),1); g.DrawLine(&line,x,y+54,x+w,y+54);
    DrawText(g,small,12,FontStyleRegular,Muted(),RectF(x,y+8,w-160,16));
    DrawText(g,big,16,FontStyleBold,Bone(),RectF(x,y+26,w-160,22));
    if(!key.empty()){
        FontFamily ff(L"Segoe UI"); Font font(&ff,13,FontStyleRegular,UnitPixel);
        RectF meas; g.MeasureString(key.c_str(),-1,&font,RectF(0,0,400,30),&meas);
        float kw=meas.Width+26;
        auto* pill=RoundRect(x+w-kw,y+14,kw,30,8);
        SolidBrush fill(Color(255,17,16,22)); g.FillPath(&fill,pill);
        Pen edge(Mix(Color(255,51,45,68),Violet(),hov),1); g.DrawPath(&edge,pill); delete pill;
        DrawText(g,key,13,FontStyleRegular,Color(255,216,212,202),RectF(x+w-kw,y+20,kw,20),StringAlignmentCenter);
    }
    if(hitId) AddHit(x,y,w,54,hitId);
}
static void PaintMain(Graphics& g,float W,float H){
    g_hits.clear();
    SolidBrush bg(Color(255,9,9,11)); g.FillRectangle(&bg,0.0f,0.0f,W,H);
    // topo
    Pen line(LineC(),1); g.DrawLine(&line,0.0f,58.0f,W,58.0f);
    DrawText(g,L"V E L K Y N \u01A7",15,FontStyleRegular,Bone(),RectF(26,20,300,24),StringAlignmentNear,true);
    DrawText(g,L"\u25CF  Conectado \u00B7 Knup KP-MU021",12,FontStyleRegular,Muted(),RectF(W-326,22,300,20),StringAlignmentFar);
    // lateral
    float sideW=168;
    g.DrawLine(&line,sideW,58.0f,sideW,H-52);
    g_navPillTY=84+g_page*46;
    if(g_navPillY<0) g_navPillY=g_navPillTY;
    { auto* pill=RoundRect(14,g_navPillY,sideW-28,40,20);
      SolidBrush fill(Bone()); g.FillPath(&fill,pill); delete pill; }
    for(int i=0;i<6;i++){
        float y=84+i*46;
        float hov=(g_hover==H_NAV*100+i)?g_hoverAmt:0;
        if(i!=g_page&&hov>0.01f){
            auto* hb=RoundRect(14,y,sideW-28,40,20);
            SolidBrush fb(Color((int)(22*hov),237,234,227)); g.FillPath(&fb,hb); delete hb;
        }
        float perto=std::max(0.0f,1-fabsf(g_navPillY-y)/46.0f);
        Color tc=Mix(Mix(Muted(),Bone(),hov),Color(255,9,9,11),perto);
        DrawText(g,NAV[i],14,perto>0.5f?FontStyleBold:FontStyleRegular,tc,
                 RectF(28+hov*3,y+10,sideW-50,22));
        AddHit(14,y,sideW-28,40,H_NAV,i);
    }
    DrawText(g,L"Agora jogando",12,FontStyleRegular,Muted(),RectF(26,H-152,sideW-40,18));
    std::wstring now=g_profiles.empty()?L"-":g_profiles[g_active].name;
    DrawText(g,now,14,FontStyleBold,Bone(),RectF(26,H-132,sideW-40,20));
    DrawText(g,L"perfil ativo",12,FontStyleRegular,Violet(),RectF(26,H-110,sideW-40,18));
    // rodape
    g.DrawLine(&line,0.0f,H-52,W,H-52);
    std::wstring foot=std::wstring(L"Perfis automáticos ")+(g_autoProfile?L"ligados":L"desligados")+
        L"      Precisão do ponteiro desligada      Inicia com o Windows "+(AutostartOn()?L"sim":L"não")+
        L"      Versão "+VERSION;
    DrawText(g,foot,12,FontStyleRegular,Muted(),RectF(26,H-36,W-52,20));

    if(g_profiles.empty()) return;
    Profile& p=g_profiles[g_selected];
    float cx=sideW+215, cy=58+(H-110)/2-16;
    float panelX=sideW+430+(1-EaseOut(g_trans))*16, panelW=W-(sideW+430)-34;
    // centro: mouse + chamadas
    g.DrawLine(&line,sideW+406,58.0f,sideW+406,H-52);
    DrawMouse(g,cx,cy,150,258);
    auto callout=[&](float yy,const wchar_t* lab,const std::wstring& fn,bool sel,int side){
        float glow=g_sideGlow[side];
        float off=(1-EaseOut(g_trans))*-8;
        DrawText(g,lab,12,FontStyleRegular,Mix(sel?Violet():Muted(),Bone(),glow),RectF(cx-198+off,yy,104,16),StringAlignmentFar);
        DrawText(g,fn,12,FontStyleBold,Mix(Bone(),Violet(),glow),RectF(cx-198+off,yy+17,104,16),StringAlignmentFar);
        Pen cp(sel?Color(160,139,92,246):Color(255,62,55,85),1);
        g.DrawLine(&cp,cx-90,yy+12,cx-80,yy+12);
    };
    callout(cy-18,L"Lateral 1",ACTIONS[p.side1].label,true,0);
    callout(cy+39,L"Lateral 2",ACTIONS[p.side2].label,false,1);
    DrawText(g,L"DPI 1600 e cor do RGB",12,FontStyleRegular,Muted(),RectF(cx-140,cy+178,280,18),StringAlignmentCenter);
    DrawText(g,L"no botão físico do mouse",12,FontStyleRegular,Muted(),RectF(cx-140,cy+197,280,18),StringAlignmentCenter);

    // direita
    float y=92;
    if(g_page==0){
        DrawText(g,p.name,40,FontStyleRegular,Bone(),RectF(panelX,y,panelW,50),StringAlignmentNear,true);
        y+=58;
        DrawText(g,g_selected==0?L"Perfil sem configuração, carregado ao abrir o app.":L"Este perfil entra sozinho quando o jogo abre.",13,FontStyleRegular,Muted(),RectF(panelX,y,panelW,20));
        y+=20;
        DrawText(g,g_selected==0?L"Botões, rodinha e sensibilidade originais.":(g_autoProfile?L"Troca automática ligada.":L"Troca automática desligada (Ajustes)."),
                 13,FontStyleBold,Violet(),RectF(panelX,y,panelW,20));
        y+=36;
        // seletor de perfis em pilula
        float tx=panelX;
        auto* track=RoundRect(panelX-5,y-5,panelW+10,44,22);
        SolidBrush tf(Color(255,17,16,22)); g.FillPath(&tf,track);
        Pen te(Color(255,34,34,43),1); g.DrawPath(&te,track); delete track;
        FontFamily ff(L"Segoe UI"); Font font(&ff,13,FontStyleRegular,UnitPixel);
        // mede primeiro para a pilula saber onde pousar
        std::vector<float> tws; float acc=panelX;
        for(size_t i=0;i<g_profiles.size();i++){
            RectF meas; g.MeasureString(g_profiles[i].name.c_str(),-1,&font,RectF(0,0,300,30),&meas);
            float tw=meas.Width+30;
            if(acc+tw>panelX+panelW) break;
            tws.push_back(tw);
            if((int)i==g_selected){ g_profPillTX=acc; g_profPillTW=tw; }
            acc+=tw+4;
        }
        if(g_profPillX<0){ g_profPillX=g_profPillTX; g_profPillW=g_profPillTW; }
        { auto* pill=RoundRect(g_profPillX,y,g_profPillW,34,17);
          SolidBrush fill(Bone()); g.FillPath(&fill,pill); delete pill; }
        for(size_t i=0;i<tws.size();i++){
            float tw=tws[i];
            float hov=(g_hover==H_PROFILE*100+(int)i)?g_hoverAmt:0;
            float perto=std::max(0.0f,1-fabsf(g_profPillX-tx)/std::max(1.0f,tw));
            if(perto<0.9f&&hov>0.01f){
                auto* hb=RoundRect(tx,y,tw,34,17);
                SolidBrush fb(Color((int)(20*hov),237,234,227)); g.FillPath(&fb,hb); delete hb;
            }
            Color tc=Mix(Mix(Muted(),Bone(),hov),Color(255,9,9,11),perto);
            DrawText(g,g_profiles[i].name,13,perto>0.5f?FontStyleBold:FontStyleRegular,tc,
                     RectF(tx,y+8,tw,20),StringAlignmentCenter);
            AddHit(tx,y,tw,34,H_PROFILE,(int)i);
            tx+=tw+4;
        }
        y+=56;
        Pen l2(LineC(),1); g.DrawLine(&l2,panelX,y,panelX+panelW,y);
        Row(g,panelX,y,panelW,L"Botão lateral 1",ACTIONS[p.side1].label==std::wstring(L"Macro do perfil")?p.macroName:ACTIONS[p.side1].label,
            p.side1==5?L"tecla 4":ACTIONS[p.side1].label,H_SIDE1); y+=54;
        Row(g,panelX,y,panelW,L"Botão lateral 2",ACTIONS[p.side2].label,
            p.side2==3?L"Ctrl":ACTIONS[p.side2].label,H_SIDE2); y+=54;
        Row(g,panelX,y,panelW,L"Macro",g_selected==0?std::wstring(L"Sem macro"):p.macroName,g_selected==0?std::wstring(L""):std::wstring(L"editar"),g_selected==0?0:H_MACRO); y+=54;
        // sensibilidade com barra
        Pen l3(LineC(),1); g.DrawLine(&l3,panelX,y+54,panelX+panelW,y+54);
        DrawText(g,g_selected==0?L"Sensibilidade":L"Sensibilidade fina",12,FontStyleRegular,Muted(),RectF(panelX,y+8,260,16));
        DrawText(g,g_selected==0?L"Neutra (original do Windows)":L"Ajuste deste perfil",16,FontStyleBold,Bone(),RectF(panelX,y+26,320,22));
        float bw=140,bx=panelX+panelW-bw-52;
        auto* bar=RoundRect(bx,y+26,bw,4,2);
        SolidBrush bf(Color(255,38,38,49)); g.FillPath(&bf,bar); delete bar;
        if(g_sensShown<0) g_sensShown=p.sensitivity;
        float frac=(g_sensShown-1)/19.0f;
        if(g_selected!=0){
            auto* fillb=RoundRect(bx,y+26,bw*frac,4,2);
            SolidBrush vf(Violet()); g.FillPath(&vf,fillb); delete fillb;
            DrawText(g,std::to_wstring((int)std::round(frac*100))+L"%",13,FontStyleRegular,Muted(),
                     RectF(bx+bw+10,y+18,44,20));
            AddHit(panelX,y,panelW,54,H_SENS);
        }
        y+=54;
        Row(g,panelX,y,panelW,L"Rodinha",WHEEL_MODES[p.wheel],L"trocar",H_WHEEL); y+=64;
        DrawText(g,L"+ Novo perfil",13,FontStyleBold,Violet(),RectF(panelX,y,140,20));
        AddHit(panelX,y,140,24,H_NEW);
        if(g_selected==0){
            DrawText(g,L"Perfil padrão (fixo)",13,FontStyleRegular,Muted(),RectF(panelX+160,y,190,20));
        } else {
            DrawText(g,L"Apagar este perfil",13,FontStyleRegular,Muted(),RectF(panelX+160,y,170,20));
            AddHit(panelX+160,y,170,24,H_DEL);
        }
        DrawText(g,g_selected==0?std::wstring(L"Sem remapeamento: botões e rodinha originais."):L"Programa: "+(p.process.empty()?std::wstring(L"(manual)"):p.process)+L"  (clique para editar)",
                 12,FontStyleRegular,Muted(),RectF(panelX,y+28,panelW,18));
        AddHit(panelX,y+28,panelW,20,H_PROCESS);
    } else if(g_page==1){
        DrawText(g,L"Botões",36,FontStyleRegular,Bone(),RectF(panelX,y,panelW,46),StringAlignmentNear,true); y+=56;
        DrawText(g,L"Clique numa linha para trocar a ação do botão, no perfil "+p.name+L".",
                 13,FontStyleRegular,Muted(),RectF(panelX,y,panelW,36)); y+=44;
        Pen l2(LineC(),1); g.DrawLine(&l2,panelX,y,panelX+panelW,y);
        Row(g,panelX,y,panelW,L"Botão lateral 1 (frente)",ACTIONS[p.side1].label,L"trocar",H_SIDE1); y+=54;
        Row(g,panelX,y,panelW,L"Botão lateral 2 (trás)",ACTIONS[p.side2].label,L"trocar",H_SIDE2); y+=70;
        DrawText(g,L"DPI e cor do RGB ficam no botão físico do mouse: nenhum programa",
                 12,FontStyleRegular,Muted(),RectF(panelX,y,panelW,20)); y+=18;
        DrawText(g,L"consegue mudar isso no KP-MU021. O resto é daqui.",12,FontStyleRegular,Muted(),RectF(panelX,y,panelW,20));
    } else if(g_page==2){
        DrawText(g,L"Macros",36,FontStyleRegular,Bone(),RectF(panelX,y,panelW,46),StringAlignmentNear,true); y+=56;
        DrawText(g,g_selected==0?std::wstring(L"O perfil Padrão não tem macro."):L"Sequência de teclas com atrasos, do perfil "+p.name+L".",
                 13,FontStyleRegular,Muted(),RectF(panelX,y,panelW,20)); y+=36;
        Pen l2(LineC(),1); g.DrawLine(&l2,panelX,y,panelX+panelW,y);
        Row(g,panelX,y,panelW,L"Nome da macro",g_selected==0?std::wstring(L"Sem macro"):p.macroName,g_selected==0?std::wstring(L""):std::wstring(L"editar"),g_selected==0?0:H_MACRONAME); y+=54;
        Row(g,panelX,y,panelW,L"Passos (tecla, atraso em ms, tecla...)",g_selected==0?std::wstring(L"Nada"):p.macroSteps,g_selected==0?std::wstring(L""):std::wstring(L"editar"),g_selected==0?0:H_MACROEDIT); y+=70;
        DrawText(g,L"Exemplo: 4,150,ctrl  =  aperta 4, espera 150 ms, aperta Ctrl.",
                 12,FontStyleRegular,Muted(),RectF(panelX,y,panelW,20)); y+=18;
        DrawText(g,L"Para usar, ponha um botão lateral em \"Macro do perfil\" (aba Botões).",
                 12,FontStyleRegular,Muted(),RectF(panelX,y,panelW,20));
    } else if(g_page==3){
        DrawText(g,L"Sensibilidade",36,FontStyleRegular,Bone(),RectF(panelX,y,panelW,46),StringAlignmentNear,true); y+=56;
        DrawText(g,g_selected==0?L"No perfil Padrão ela é neutra: a velocidade original do Windows, sem ajuste.":L"Velocidade do ponteiro do Windows, por perfil. Clique na barra.",
                 13,FontStyleRegular,Muted(),RectF(panelX,y,panelW,20)); y+=48;
        float bw=panelW-70;
        auto* bar=RoundRect(panelX,y+10,bw,5,2);
        SolidBrush bf(Color(255,38,38,49)); g.FillPath(&bf,bar); delete bar;
        if(g_sensShown<0) g_sensShown=p.sensitivity;
        float frac=(g_sensShown-1)/19.0f;
        if(g_selected!=0){ auto* fillb=RoundRect(panelX,y+10,bw*frac,5,2);
        SolidBrush vf(Violet()); g.FillPath(&vf,fillb); delete fillb; }
        float kr=(g_dragSens||g_hover==H_SENS*100)?11.0f:9.0f;
        if(g_dragSens){ GraphicsPath gh; gh.AddEllipse(panelX+bw*frac-22.0f,y-9.0f,44.0f,44.0f);
            PathGradientBrush gb(&gh); gb.SetCenterColor(Color(110,139,92,246));
            gb.SetSurroundColors((Color[]){Color(0,139,92,246)},(INT[]){1}); g.FillPath(&gb,&gh); }
        if(g_selected!=0){ auto* knob=RoundRect(panelX+bw*frac-kr,y+11-kr,kr*2,kr*2,kr);
        SolidBrush kb(Bone()); g.FillPath(&kb,knob); delete knob; }
        DrawText(g,g_selected==0?std::wstring(L"Neutra"):std::to_wstring(p.sensitivity)+L" de 20",14,FontStyleBold,Bone(),
                 RectF(panelX+bw+12,y+2,90,20));
        if(g_selected!=0) AddHit(panelX,y-6,bw,34,H_SENS);
        y+=56;
        DrawText(g,L"Para mira, DPI baixo no mouse (800 ou 1600) e sensibilidade",
                 12,FontStyleRegular,Muted(),RectF(panelX,y,panelW,20)); y+=18;
        DrawText(g,L"ajustada aqui e dentro do jogo. Precisão do ponteiro: desligada.",
                 12,FontStyleRegular,Muted(),RectF(panelX,y,panelW,20));
    } else if(g_page==4){
        DrawText(g,L"Rodinha",36,FontStyleRegular,Bone(),RectF(panelX,y,panelW,46),StringAlignmentNear,true); y+=56;
        DrawText(g,L"O que a rodinha faz no perfil "+p.name+L". Clique para trocar.",
                 13,FontStyleRegular,Muted(),RectF(panelX,y,panelW,20)); y+=36;
        Pen l2(LineC(),1); g.DrawLine(&l2,panelX,y,panelX+panelW,y);
        Row(g,panelX,y,panelW,L"Modo da rodinha",WHEEL_MODES[p.wheel],L"trocar",H_WHEEL);
    } else {
        DrawText(g,L"Ajustes",36,FontStyleRegular,Bone(),RectF(panelX,y,panelW,46),StringAlignmentNear,true); y+=56;
        Pen l2(LineC(),1); g.DrawLine(&l2,panelX,y,panelX+panelW,y);
        Row(g,panelX,y,panelW,L"Troca automática de perfil",g_autoProfile?L"Ligada":L"Desligada",L"alternar",H_AUTOPROF); y+=54;
        Row(g,panelX,y,panelW,L"Iniciar com o Windows",AutostartOn()?L"Sim":L"Não",L"alternar",H_AUTOSTART); y+=54;
        const wchar_t* um[]={L"Desligado",L"Só avisar",L"Automático"};
        Row(g,panelX,y,panelW,L"Atualização pelo GitHub",um[g_updateMode],L"trocar",H_UPDMODE); y+=54;
        Row(g,panelX,y,panelW,L"Versão atual",VERSION,L"verificar agora",H_CHECKNOW); y+=66;
        if(!g_updateMsg.empty())
            DrawText(g,g_updateMsg,12,FontStyleRegular,Violet(),RectF(panelX,y,panelW,44));
    }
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
        SolidBrush bg(Color(255,9,9,11)); g.FillRectangle(&bg,0,0,rc.right,rc.bottom);
        float cx=rc.right/2.0f, cy=rc.bottom/2.0f-26;
        double t=std::min(1.0,g_splashT/520.0);
        double ease=1-pow(1-t,3);
        float R=(float)(90+150*ease);
        GraphicsPath halo; halo.AddEllipse(cx-R,cy-R,R*2,R*2);
        PathGradientBrush hb(&halo);
        hb.SetCenterColor(Color((int)(70*ease),109,40,217));
        hb.SetSurroundColors((Color[]){Color(0,109,40,217)},(INT[]){1});
        g.FillPath(&hb,&halo);
        float mr=34;
        SolidBrush moon(Bone((int)(255*ease)));
        g.FillEllipse(&moon,cx-mr,cy-mr-58,mr*2,mr*2);
        SolidBrush cut(Color(255,9,9,11));
        g.FillEllipse(&cut,cx-mr+20,cy-mr-70,mr*2,mr*2);
        DrawText(g,L"V E L K Y N \u01A7",30,FontStyleRegular,Bone((int)(255*ease)),
                 RectF(0,cy+34,(float)rc.right,44),StringAlignmentCenter,true);
        DrawText(g,L"o ritual do clique",13,FontStyleRegular,Muted((int)(255*ease)),
                 RectF(0,cy+86,(float)rc.right,22),StringAlignmentCenter);
        float bw=180*(float)std::min(1.0,g_splashT/760.0);
        Pen pl(Violet((int)(255*ease)),2);
        g.DrawLine(&pl,cx-bw/2,cy+126,cx+bw/2,cy+126);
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
        SolidBrush bg(Color(255,12,12,15)); g.FillRectangle(&bg,0,0,rc.right,rc.bottom);
        EndPaint(h,&ps); return 0;
    }
    if(m==WM_CTLCOLORSTATIC||m==WM_CTLCOLOREDIT){
        HDC dc=(HDC)w; SetTextColor(dc,RGB(237,234,227)); SetBkColor(dc,RGB(17,16,22));
        static HBRUSH br=CreateSolidBrush(RGB(17,16,22)); return (LRESULT)br;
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
    case H_SENS: {
        // clique na barra: pagina principal usa metade direita; pagina 3 usa largura toda
        RECT rc; GetClientRect(g_hwnd,&rc);
        float W=rc.right/g_scale;
        float panelX=168+430, panelW=W-panelX-34;
        float bx,bw;
        if(g_page==3){ bx=panelX; bw=panelW-70; }
        else { bw=140; bx=panelX+panelW-bw-52; }
        float frac=std::clamp((mx-bx)/bw,0.0f,1.0f);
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
    int W=(int)(1120*g_scale), H=(int)(690*g_scale);
    int x=(GetSystemMetrics(SM_CXSCREEN)-W)/2, y=(GetSystemMetrics(SM_CYSCREEN)-H)/2;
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
