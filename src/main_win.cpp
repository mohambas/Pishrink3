#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#include <commdlg.h>
#include <filesystem>
#include <string>
#include <thread>
#include "pishrink_core.hpp"

#pragma comment(lib, "Comdlg32.lib")

namespace {
HMENU menuId(int id){return reinterpret_cast<HMENU>(static_cast<INT_PTR>(id));}
constexpr int ID_INPUT=101, ID_OUTPUT=102, ID_BROWSE_IN=103, ID_BROWSE_OUT=104, ID_START=105, ID_LOG=106, ID_STATUS=107;
HWND gInput{}, gOutput{}, gStart{}, gLog{}, gStatus{};

std::string getText(HWND h) {
    int len = GetWindowTextLengthA(h);
    std::string s(static_cast<std::size_t>(len) + 1, '\0');
    GetWindowTextA(h, s.data(), len + 1);
    s.resize(static_cast<std::size_t>(len));
    return s;
}
void appendLog(const std::string& text) {
    auto* heap = new std::string(text);
    PostMessageA(GetParent(gLog), WM_APP + 1, 0, reinterpret_cast<LPARAM>(heap));
}
std::string pickFile(HWND owner, bool save) {
    char buf[MAX_PATH]{};
    OPENFILENAMEA ofn{}; ofn.lStructSize=sizeof(ofn); ofn.hwndOwner=owner; ofn.lpstrFile=buf; ofn.nMaxFile=MAX_PATH;
    ofn.lpstrFilter="Disk images (*.img)\0*.img\0All files\0*.*\0";
    ofn.Flags=OFN_PATHMUSTEXIST | (save ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST);
    if (save) { ofn.lpstrDefExt="img"; if (GetSaveFileNameA(&ofn)) return buf; }
    else if (GetOpenFileNameA(&ofn)) return buf;
    return {};
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_CREATE) {
        CreateWindowA("STATIC", "Input image", WS_CHILD|WS_VISIBLE, 20,20,100,20,hwnd,nullptr,nullptr,nullptr);
        gInput=CreateWindowExA(WS_EX_CLIENTEDGE,"EDIT","",WS_CHILD|WS_VISIBLE|ES_AUTOHSCROLL,20,42,570,26,hwnd,menuId(ID_INPUT),nullptr,nullptr);
        CreateWindowA("BUTTON","Browse...",WS_CHILD|WS_VISIBLE,600,42,90,26,hwnd,menuId(ID_BROWSE_IN),nullptr,nullptr);
        CreateWindowA("STATIC", "Output image", WS_CHILD|WS_VISIBLE, 20,82,100,20,hwnd,nullptr,nullptr,nullptr);
        gOutput=CreateWindowExA(WS_EX_CLIENTEDGE,"EDIT","",WS_CHILD|WS_VISIBLE|ES_AUTOHSCROLL,20,104,570,26,hwnd,menuId(ID_OUTPUT),nullptr,nullptr);
        CreateWindowA("BUTTON","Browse...",WS_CHILD|WS_VISIBLE,600,104,90,26,hwnd,menuId(ID_BROWSE_OUT),nullptr,nullptr);
        gStart=CreateWindowA("BUTTON","Shrink image",WS_CHILD|WS_VISIBLE|BS_DEFPUSHBUTTON,20,145,140,34,hwnd,menuId(ID_START),nullptr,nullptr);
        gStatus=CreateWindowA("STATIC","Ready",WS_CHILD|WS_VISIBLE,175,153,515,20,hwnd,menuId(ID_STATUS),nullptr,nullptr);
        gLog=CreateWindowExA(WS_EX_CLIENTEDGE,"EDIT","",WS_CHILD|WS_VISIBLE|ES_MULTILINE|ES_AUTOVSCROLL|ES_READONLY|WS_VSCROLL,20,195,670,300,hwnd,menuId(ID_LOG),nullptr,nullptr);
        return 0;
    }
    if (msg == WM_COMMAND) {
        switch (LOWORD(wp)) {
            case ID_BROWSE_IN: {
                auto p=pickFile(hwnd,false); if(!p.empty()){SetWindowTextA(gInput,p.c_str()); if(getText(gOutput).empty()){auto out=std::filesystem::path(p); out.replace_filename(out.stem().string()+"-shrunk.img"); SetWindowTextA(gOutput,out.string().c_str());}}
                return 0;
            }
            case ID_BROWSE_OUT: { auto p=pickFile(hwnd,true); if(!p.empty()) SetWindowTextA(gOutput,p.c_str()); return 0; }
            case ID_START: {
                auto in=getText(gInput), out=getText(gOutput); if(in.empty()||out.empty()){MessageBoxA(hwnd,"Select input and output images.","Pishrink Native",MB_ICONWARNING);return 0;}
                if(std::filesystem::exists(out) && MessageBoxA(hwnd,"The output file already exists. Replace it?","Pishrink Native",MB_ICONWARNING|MB_YESNO)!=IDYES) return 0;
                SetWindowTextA(gLog,""); EnableWindow(gStart,FALSE); SetWindowTextA(gStatus,"Working...");
                std::thread([hwnd,in,out]{
                    try {
                        auto tools=pishrink::DefaultBackendDirectory();
                        pishrink::ShrinkOptions o{in,out,tools,true,false};
                        pishrink::ShrinkImage(o,appendLog);
                        PostMessageA(hwnd,WM_APP+2,1,0);
                    } catch(const std::exception& e){ auto* s=new std::string(e.what()); PostMessageA(hwnd,WM_APP+3,0,reinterpret_cast<LPARAM>(s)); }
                }).detach();
                return 0;
            }
        }
    }
    if (msg == WM_APP+1) {
        auto* s=reinterpret_cast<std::string*>(lp); int len=GetWindowTextLengthA(gLog); SendMessageA(gLog,EM_SETSEL,len,len); SendMessageA(gLog,EM_REPLACESEL,FALSE,reinterpret_cast<LPARAM>(s->c_str())); delete s; return 0;
    }
    if (msg == WM_APP+2) { EnableWindow(gStart,TRUE); SetWindowTextA(gStatus,"Completed and verified"); MessageBoxA(hwnd,"Image shrink completed and verification passed.","Pishrink Native",MB_ICONINFORMATION); return 0; }
    if (msg == WM_APP+3) { auto* s=reinterpret_cast<std::string*>(lp); EnableWindow(gStart,TRUE); SetWindowTextA(gStatus,"Failed - output removed"); MessageBoxA(hwnd,s->c_str(),"Pishrink Native - Error",MB_ICONERROR); delete s; return 0; }
    if (msg == WM_DESTROY) { PostQuitMessage(0); return 0; }
    return DefWindowProcA(hwnd,msg,wp,lp);
}
}

int WINAPI WinMain(HINSTANCE h, HINSTANCE, LPSTR, int show) {
    WNDCLASSA wc{}; wc.lpfnWndProc=WndProc; wc.hInstance=h; wc.lpszClassName="PishrinkNativeWindow"; wc.hCursor=LoadCursor(nullptr,IDC_ARROW); wc.hbrBackground=(HBRUSH)(COLOR_WINDOW+1);
    RegisterClassA(&wc);
    HWND hwnd=CreateWindowA(wc.lpszClassName,"Pishrink Native for Windows",WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX,CW_USEDEFAULT,CW_USEDEFAULT,730,550,nullptr,nullptr,h,nullptr);
    ShowWindow(hwnd,show); UpdateWindow(hwnd);
    MSG msg{}; while(GetMessageA(&msg,nullptr,0,0)>0){TranslateMessage(&msg);DispatchMessageA(&msg);} return 0;
}
#endif
