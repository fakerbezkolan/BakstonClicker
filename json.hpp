#pragma once
#include "core.hpp"
#include <cctype>
#include <cstdlib>
#include <iomanip>
#include <map>
#include <sstream>
#include <stdexcept>

namespace pulse {
// Small strict JSON reader for the application's own settings. No third party runtime.
struct Json {
    enum Type { Null, Bool, Number, String, Array, Object } type = Null;
    bool boolean = false;
    double number = 0;
    std::string string;
    std::vector<Json> array;
    std::map<std::string,Json> object;
    const Json& at(const char* key) const {
        static const Json empty;
        auto i = object.find(key);
        return i == object.end() ? empty : i->second;
    }
    bool b(bool fallback) const { return type == Bool ? boolean : fallback; }
    double n(double fallback) const { return type == Number && std::isfinite(number) ? number : fallback; }
    std::string s(const std::string& fallback = {}) const { return type == String ? string : fallback; }
};
class JsonReader {
    const std::string& s;
    std::size_t p = 0;
    [[noreturn]] void fail() const { throw std::runtime_error("Invalid JSON at byte " + std::to_string(p)); }
    void ws() { while (p < s.size() && std::isspace(static_cast<unsigned char>(s[p]))) ++p; }
    bool take(char c) { ws(); if (p<s.size() && s[p]==c) {++p;return true;} return false; }
    unsigned hex4() {
        unsigned n=0;
        for (int i=0;i<4;++i) {
            if(p>=s.size()) fail();
            char c=s[p++]; n<<=4;
            if(c>='0'&&c<='9') n+=c-'0';
            else if(c>='a'&&c<='f') n+=c-'a'+10;
            else if(c>='A'&&c<='F') n+=c-'A'+10;
            else fail();
        }
        return n;
    }
    static void utf8(std::string& out,unsigned c) {
        if(c<128) out+=static_cast<char>(c);
        else if(c<2048) {out+=static_cast<char>(0xc0|(c>>6));out+=static_cast<char>(0x80|(c&63));}
        else if(c<65536) {out+=static_cast<char>(0xe0|(c>>12));out+=static_cast<char>(0x80|((c>>6)&63));out+=static_cast<char>(0x80|(c&63));}
        else {out+=static_cast<char>(0xf0|(c>>18));out+=static_cast<char>(0x80|((c>>12)&63));out+=static_cast<char>(0x80|((c>>6)&63));out+=static_cast<char>(0x80|(c&63));}
    }
    std::string str() {
        if(!take('"')) fail();
        std::string out;
        while(p<s.size()) {
            unsigned char c=s[p++];
            if(c=='"') return out;
            if(c<32) fail();
            if(c!='\\') {out+=static_cast<char>(c);continue;}
            if(p>=s.size()) fail();
            c=s[p++];
            switch(c) {
                case '"':case '\\':case '/':out+=static_cast<char>(c);break;
                case 'b':out+='\b';break; case 'f':out+='\f';break;
                case 'n':out+='\n';break; case 'r':out+='\r';break; case 't':out+='\t';break;
                case 'u': {
                    unsigned v=hex4();
                    if(v>=0xd800&&v<=0xdbff) {
                        if(p+2>s.size()||s[p]!='\\'||s[p+1]!='u') fail();p+=2;
                        unsigned low=hex4(); if(low<0xdc00||low>0xdfff) fail();
                        v=0x10000+((v-0xd800)<<10)+(low-0xdc00);
                    } else if(v>=0xdc00&&v<=0xdfff) fail();
                    utf8(out,v);break;
                }
                default:fail();
            }
        }
        fail();
    }
    Json value(int depth) {
        if(depth>24) fail(); ws();if(p>=s.size()) fail();Json j;
        if(s[p]=='"') {j.type=Json::String;j.string=str();return j;}
        if(take('{')) {
            j.type=Json::Object;if(take('}')) return j;
            do {auto key=str();if(!take(':')) fail();j.object[key]=value(depth+1);} while(take(','));
            if(!take('}')) fail();return j;
        }
        if(take('[')) {
            j.type=Json::Array;if(take(']')) return j;
            do {j.array.push_back(value(depth+1));if(j.array.size()>1024) fail();} while(take(','));
            if(!take(']')) fail();return j;
        }
        if(s.compare(p,4,"true")==0) {p+=4;j.type=Json::Bool;j.boolean=true;return j;}
        if(s.compare(p,5,"false")==0) {p+=5;j.type=Json::Bool;return j;}
        if(s.compare(p,4,"null")==0) {p+=4;return j;}
        const auto start=p;
        if(s[p]=='-') ++p;
        if(p>=s.size()) fail();
        if(s[p]=='0') ++p;
        else {if(s[p]<'1'||s[p]>'9') fail();while(p<s.size()&&std::isdigit(static_cast<unsigned char>(s[p]))) ++p;}
        if(p<s.size()&&s[p]=='.') {++p;auto b=p;while(p<s.size()&&std::isdigit(static_cast<unsigned char>(s[p]))) ++p;if(p==b) fail();}
        if(p<s.size()&&(s[p]=='e'||s[p]=='E')) {++p;if(p<s.size()&&(s[p]=='+'||s[p]=='-')) ++p;auto b=p;while(p<s.size()&&std::isdigit(static_cast<unsigned char>(s[p]))) ++p;if(p==b) fail();}
        auto num=s.substr(start,p-start);char* end=nullptr;j.number=std::strtod(num.c_str(),&end);
        if(!end||*end||!std::isfinite(j.number)) fail();j.type=Json::Number;return j;
    }
public:
    explicit JsonReader(const std::string& text):s(text){}
    Json parse() {if(s.size()>1024*1024) fail();auto j=value(0);ws();if(p!=s.size()) fail();return j;}
};
inline std::string quoteJson(const std::string& text) {
    std::ostringstream o;o<<'"';
    for(unsigned char c:text) {
        switch(c) {
            case '"':o<<"\\\"";break;case '\\':o<<"\\\\";break;
            case '\n':o<<"\\n";break;case '\r':o<<"\\r";break;case '\t':o<<"\\t";break;
            default:if(c<32) o<<"\\u"<<std::hex<<std::setw(4)<<std::setfill('0')<<int(c)<<std::dec;else o<<static_cast<char>(c);
        }
    }
    o<<'"';return o.str();
}
inline Settings decodeSettings(const std::string& text) {
    auto root=JsonReader(text).parse();if(root.type!=Json::Object) throw std::runtime_error("Settings must be an object");
    Settings s;s.english=root.at("english").b(false);s.autostart=root.at("autostart").b(false);
    s.tray=root.at("tray").b(true);s.pauseInEditor=root.at("pauseInEditor").b(true);
    auto& ps=root.at("profiles");if(ps.type!=Json::Array) throw std::runtime_error("Missing profiles array");
    for(auto& j:ps.array) {
        if(j.type!=Json::Object||s.profiles.size()>=256) throw std::runtime_error("Invalid profile list");
        Profile p;p.id=j.at("id").s();p.name=j.at("name").s("Profil");p.enabled=j.at("enabled").b(true);
        auto key=[](const Json& a,Key def) {
            double vk=a.at("vk").n(def.vk),scan=a.at("scan").n(0);
            return Key{static_cast<int>(std::clamp(vk,0.0,255.0)),static_cast<int>(std::clamp(scan,0.0,65535.0)),a.at("extended").b(false)};
        };
        p.output=key(j.at("output"),p.output);p.trigger=key(j.at("trigger"),p.trigger);
        p.hold=j.at("hold").b(false);p.consume=j.at("consume").b(true);
        p.cps=j.at("cps").n(20);p.variation=j.at("variation").n(10);p.duty=j.at("duty").n(0);
        p.intervalMode=j.at("intervalMode").b(false);
        p.intervalMs=j.at("intervalMs").n(1000.0/std::clamp(p.cps,0.1,10000.0));
        p.unlimited=j.at("unlimited").b(false);p.random=j.at("random").b(false);
        p.clickLimit=static_cast<std::uint64_t>(std::clamp(j.at("clickLimit").n(0),0.0,1000000000000.0));
        p.duration=j.at("duration").n(0);p.delay=j.at("delay").n(0);p.fixed=j.at("fixed").b(false);
        p.x=static_cast<int>(std::clamp(j.at("x").n(0),-100000.0,100000.0));p.y=static_cast<int>(std::clamp(j.at("y").n(0),-100000.0,100000.0));
        p.apps=j.at("apps").s();normalize(p);s.profiles.push_back(p);
    }
    return s;
}
inline std::string encodeSettings(const Settings& s) {
    std::ostringstream o;o.imbue(std::locale::classic());o<<std::setprecision(12)<<std::boolalpha;
    o<<"{\n  \"version\": 2,\n  \"english\": "<<s.english<<",\n  \"autostart\": "<<s.autostart
      <<",\n  \"tray\": "<<s.tray<<",\n  \"pauseInEditor\": "<<s.pauseInEditor<<",\n  \"profiles\": [";
    auto key=[&](const Key& k){o<<"{\"vk\":"<<k.vk<<",\"scan\":"<<k.scan<<",\"extended\":"<<k.extended<<'}';};
    for(std::size_t i=0;i<s.profiles.size();++i) {
        const auto& p=s.profiles[i];if(i) o<<',';o<<"\n    {\n      \"id\": "<<quoteJson(p.id)<<", \"name\": "<<quoteJson(p.name)<<", \"enabled\": "<<p.enabled;
        o<<",\n      \"output\": ";key(p.output);o<<", \"trigger\": ";key(p.trigger);
        o<<",\n      \"hold\": "<<p.hold<<", \"consume\": "<<p.consume<<", \"cps\": "<<p.cps
          <<",\n      \"intervalMode\": "<<p.intervalMode<<", \"intervalMs\": "<<p.intervalMs
          <<",\n      \"unlimited\": "<<p.unlimited<<", \"random\": "<<p.random<<", \"variation\": "<<p.variation<<", \"duty\": "<<p.duty
          <<",\n      \"clickLimit\": "<<p.clickLimit<<", \"duration\": "<<p.duration<<", \"delay\": "<<p.delay
          <<",\n      \"fixed\": "<<p.fixed<<", \"x\": "<<p.x<<", \"y\": "<<p.y<<", \"apps\": "<<quoteJson(p.apps)<<"\n    }";
    }
    o<<"\n  ]\n}\n";return o.str();
}
} // namespace pulse
