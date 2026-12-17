#pragma once
#include <windows.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <tlhelp32.h>
#include <commdlg.h>
#include <filesystem>
#include <fstream>
#include <cstring>
#include "json.hpp"
#include "storage.hpp"

namespace pulse {
template<class T> inline T functionAddress(HMODULE module,const char* name) {
    FARPROC raw=GetProcAddress(module,name);T typed=nullptr;
    static_assert(sizeof(raw)==sizeof(typed),"Windows function pointer size mismatch");
    std::memcpy(&typed,&raw,sizeof(typed));return typed;
}
inline std::wstring wide(const std::string& text) {
    if(text.empty()) return {};
    int n=MultiByteToWideChar(CP_UTF8,0,text.data(),static_cast<int>(text.size()),nullptr,0);
    std::wstring out(n,0);MultiByteToWideChar(CP_UTF8,0,text.data(),static_cast<int>(text.size()),out.data(),n);return out;
}
inline std::string narrow(const std::wstring& text) {
    if(text.empty()) return {};
    int n=WideCharToMultiByte(CP_UTF8,0,text.data(),static_cast<int>(text.size()),nullptr,0,nullptr,nullptr);
    std::string out(n,0);WideCharToMultiByte(CP_UTF8,0,text.data(),static_cast<int>(text.size()),out.data(),n,nullptr,nullptr);return out;
}
inline std::wstring windowText(HWND h) {
    int size=GetWindowTextLengthW(h);std::wstring out(size+1,0);GetWindowTextW(h,out.data(),size+1);out.resize(size);return out;
}
inline std::wstring number(double v,int precision=2) {
    std::wostringstream out;out.imbue(std::locale::classic());out<<std::fixed<<std::setprecision(precision)<<v;
    auto s=out.str();if(s.find(L'.')!=std::wstring::npos) {while(s.back()==L'0') s.pop_back();if(s.back()==L'.') s.pop_back();}return s;
}
inline bool parseNumber(std::wstring text,double& out) {
    std::replace(text.begin(),text.end(),L',',L'.');wchar_t* end=nullptr;
    if(text.empty()) return false;out=wcstod(text.c_str(),&end);
    while(end&&*end&&iswspace(*end)) ++end;return end&&!*end&&std::isfinite(out);
}
inline std::wstring keyName(const Key& k,bool english) {
    switch(k.vk) {
        case VK_LBUTTON:return english?L"Left mouse button":L"Lewy przycisk myszy";
        case VK_RBUTTON:return english?L"Right mouse button":L"Prawy przycisk myszy";
        case VK_MBUTTON:return english?L"Middle mouse button":L"Środkowy przycisk myszy";
        case VK_XBUTTON1:return L"Mouse X1";case VK_XBUTTON2:return L"Mouse X2";
    }
    unsigned scan=k.scan?k.scan:MapVirtualKeyW(k.vk,MAPVK_VK_TO_VSC);
    bool extended=k.extended;
    switch(k.vk) {case VK_LEFT:case VK_RIGHT:case VK_UP:case VK_DOWN:case VK_HOME:case VK_END:case VK_PRIOR:case VK_NEXT:case VK_INSERT:case VK_DELETE:case VK_DIVIDE:case VK_NUMLOCK:extended=true;break;}
    wchar_t name[128]{};
    if(GetKeyNameTextW(static_cast<LONG>((scan<<16)|(extended?1u<<24:0)),name,128)>0) return name;
    if(k.vk>='A'&&k.vk<='Z') return std::wstring(1,static_cast<wchar_t>(k.vk));
    if(k.vk>=VK_F1&&k.vk<=VK_F24) return L"F"+std::to_wstring(k.vk-VK_F1+1);
    return L"VK "+std::to_wstring(k.vk);
}
inline std::string uniqueId() {
    GUID g{};if(SUCCEEDED(CoCreateGuid(&g))) {wchar_t b[40];StringFromGUID2(g,b,40);return narrow(b);}
    static unsigned serial=0;return std::to_string(GetTickCount64())+"-"+std::to_string(++serial);
}
inline std::wstring configDir() {
    wchar_t path[MAX_PATH]{};
    if(FAILED(SHGetFolderPathW(nullptr,CSIDL_APPDATA|CSIDL_FLAG_CREATE,nullptr,SHGFP_TYPE_CURRENT,path))) throw std::runtime_error("AppData is unavailable");
    return profileDirectory(std::filesystem::path(path)).wstring();
}
inline void writeFile(const std::wstring& path,const std::string& text) {
    auto file=CreateFileW(path.c_str(),GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(file==INVALID_HANDLE_VALUE) throw std::runtime_error("Cannot write file");
    DWORD n=0;bool ok=WriteFile(file,text.data(),static_cast<DWORD>(text.size()),&n,nullptr)&&n==text.size();
    if(ok) ok=FlushFileBuffers(file);CloseHandle(file);if(!ok) throw std::runtime_error("Cannot save file");
}
inline void atomicSave(const std::wstring& path,const Settings& settings) {
    auto tmp=path+L".tmp";writeFile(tmp,encodeSettings(settings));
    if(GetFileAttributesW(path.c_str())!=INVALID_FILE_ATTRIBUTES) CopyFileW(path.c_str(),(path+L".bak").c_str(),FALSE);
    if(!MoveFileExW(tmp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)) {DeleteFileW(tmp.c_str());throw std::runtime_error("Cannot replace settings file");}
}
inline std::string readFile(const std::wstring& path) {
    std::ifstream file{std::filesystem::path(path),std::ios::binary};if(!file) throw std::runtime_error("Cannot read file");
    file.seekg(0,std::ios::end);auto n=file.tellg();if(n<0||n>1024*1024) throw std::runtime_error("Settings file too large");
    file.seekg(0);std::string data(static_cast<std::size_t>(n),'\0');file.read(data.data(),n);if(!file&&n) throw std::runtime_error("Cannot read settings");
    if(data.size()>=3&&data.compare(0,3,"\xef\xbb\xbf")==0) data.erase(0,3);return data;
}
inline bool getAutostart() {
    HKEY key=nullptr;if(RegOpenKeyExW(HKEY_CURRENT_USER,L"Software\\Microsoft\\Windows\\CurrentVersion\\Run",0,KEY_QUERY_VALUE,&key)!=ERROR_SUCCESS) return false;
    bool enabled=RegQueryValueExW(key,L"BakstonClicker",nullptr,nullptr,nullptr,nullptr)==ERROR_SUCCESS ||
        RegQueryValueExW(key,L"PulseClicker",nullptr,nullptr,nullptr,nullptr)==ERROR_SUCCESS;
    RegCloseKey(key);return enabled;
}
inline bool setAutostart(bool enabled) {
    HKEY key=nullptr;if(RegCreateKeyExW(HKEY_CURRENT_USER,L"Software\\Microsoft\\Windows\\CurrentVersion\\Run",0,nullptr,0,KEY_SET_VALUE,nullptr,&key,nullptr)!=ERROR_SUCCESS) return false;
    LONG result;
    if(enabled) {
        wchar_t path[32768]{};GetModuleFileNameW(nullptr,path,32768);auto cmd=L"\""+std::wstring(path)+L"\" --tray";
        result=RegSetValueExW(key,L"BakstonClicker",0,REG_SZ,reinterpret_cast<const BYTE*>(cmd.c_str()),static_cast<DWORD>((cmd.size()+1)*sizeof(wchar_t)));
    } else {result=RegDeleteValueW(key,L"BakstonClicker");if(result==ERROR_FILE_NOT_FOUND) result=ERROR_SUCCESS;}
    if(result==ERROR_SUCCESS) {
        LONG legacy=RegDeleteValueW(key,L"PulseClicker");
        if(legacy!=ERROR_SUCCESS&&legacy!=ERROR_FILE_NOT_FOUND) result=legacy;
    }
    RegCloseKey(key);return result==ERROR_SUCCESS;
}
inline std::vector<std::wstring> runningApps() {
    std::vector<std::wstring> names;auto h=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);if(h==INVALID_HANDLE_VALUE) return names;
    PROCESSENTRY32W entry{};entry.dwSize=sizeof(entry);
    if(Process32FirstW(h,&entry)) do {if(entry.th32ProcessID>4) names.push_back(entry.szExeFile);} while(Process32NextW(h,&entry));
    CloseHandle(h);std::sort(names.begin(),names.end(),[](const auto& a,const auto& b){return _wcsicmp(a.c_str(),b.c_str())<0;});
    names.erase(std::unique(names.begin(),names.end(),[](const auto& a,const auto& b){return _wcsicmp(a.c_str(),b.c_str())==0;}),names.end());return names;
}
inline std::wstring chooseFile(HWND parent,bool save) {
    wchar_t path[32768]{};OPENFILENAMEW o{};o.lStructSize=sizeof(o);o.hwndOwner=parent;
    o.lpstrFilter=L"Bakston Clicker profiles (*.json)\0*.json\0All files\0*.*\0";o.lpstrFile=path;o.nMaxFile=32768;
    o.lpstrDefExt=L"json";o.Flags=OFN_EXPLORER|OFN_NOCHANGEDIR|(save?OFN_OVERWRITEPROMPT:OFN_FILEMUSTEXIST);
    return (save?GetSaveFileNameW(&o):GetOpenFileNameW(&o))?path:L"";
}
} // namespace pulse
