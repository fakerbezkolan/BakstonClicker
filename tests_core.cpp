#include "json.hpp"
#include "storage.hpp"
#include <chrono>
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>
using namespace pulse;
int main() {
    int checks=0;
    auto expect=[&](bool v,const char* message){++checks;if(!v)throw std::runtime_error(message);};
    Activation t;t.edge(true,false);expect(t.active,"toggle starts");t.edge(true,false);expect(t.active,"auto repeat does not toggle");t.edge(false,false);expect(t.active,"release preserves toggle");t.edge(true,false);expect(!t.active,"second physical press stops");
    Activation h;h.edge(true,true);expect(h.active,"hold starts");h.finish(true);expect(!h.active&&h.exhausted,"hold limit locks until release");h.edge(true,true);expect(!h.active,"no restart while held");h.edge(false,true);h.edge(true,true);expect(h.active,"hold re-arms");h.stop(true);h.edge(false,true);expect(!h.active,"stopped hold stays stopped");
    Profile p;p.cps=20;expect(std::abs(intervalSeconds(p,.5)-.05)<1e-9,"20 CPS interval");p.random=true;p.variation=10;expect(std::abs(intervalSeconds(p,0)-1.0/18)<1e-9,"random lower bound");expect(std::abs(intervalSeconds(p,1)-1.0/22)<1e-9,"random upper bound");
    Profile timed;timed.intervalMode=true;timed.intervalMs=500;
    expect(std::abs(intervalSeconds(timed,.5)-.5)<1e-9,"500 ms gives two actions per second");
    timed.intervalMs=250;timed.cps=100;
    expect(std::abs(intervalSeconds(timed,.5)-.25)<1e-9,"interval mode takes precedence over stored CPS");
    timed.intervalMode=false;
    expect(std::abs(intervalSeconds(timed,.5)-.01)<1e-9,"switching to CPS restores stored frequency");
    timed.intervalMode=true;timed.intervalMs=60000;
    expect(intervalSeconds(timed,.5)==60,"long intervals are not clipped to the CPS range");
    timed.intervalMs=500;timed.random=true;timed.variation=20;
    expect(std::abs(intervalSeconds(timed,0)-.625)<1e-9&&std::abs(intervalSeconds(timed,1)-1.0/2.4)<1e-9,"interval mode retains random frequency bounds");
    timed.unlimited=true;
    expect(intervalSeconds(timed,0)==.001,"unlimited overrides interval and randomness");
    timed.intervalMs=std::numeric_limits<double>::quiet_NaN();normalize(timed);
    expect(timed.intervalMs==50,"invalid interval falls back to 50 ms");
    timed.intervalMs=-1;normalize(timed);expect(timed.intervalMs==.1,"interval lower bound normalized");
    timed.intervalMs=1e20;normalize(timed);expect(timed.intervalMs==3600000,"interval upper bound normalized");
    expect(appAllowed("","x.exe"),"empty app filter");expect(appAllowed("NOTEPAD.exe; calc.exe","Notepad.EXE"),"app filter case insensitive");expect(appAllowed("notepad.exe;  calc.exe  ","calc.exe"),"app filter trims whitespace");expect(!appAllowed("notepad.exe","other.exe"),"app filter rejects mismatch");
    p.cps=std::numeric_limits<double>::quiet_NaN();p.duty=999;p.variation=-10;p.delay=-1;normalize(p);expect(p.cps==20&&p.duty==90&&p.variation==0&&p.delay==0,"normalization handles corrupt values");
    Settings s;p.name="Profil \"A\" — żółć ";p.apps="one.exe;two.exe";p.id="test";p.output={'S',31,false};p.clickLimit=1000000000000ULL;s.profiles={p};s.english=true;
    auto copy=decodeSettings(encodeSettings(s));expect(copy.profiles.size()==1&&copy.profiles[0].name==p.name&&copy.profiles[0].output.vk=='S'&&copy.profiles[0].clickLimit==p.clickLimit,"JSON Unicode roundtrip");
    timed.id="milliseconds";timed.unlimited=false;timed.intervalMs=1234.56789;timed.delay=2.5;s.profiles.push_back(timed);
    copy=decodeSettings(encodeSettings(s));
    expect(copy.profiles[1].intervalMode&&std::abs(copy.profiles[1].intervalMs-1234.56789)<1e-8&&copy.profiles[1].delay==2.5,"JSON preserves click interval and separate start delay");
    expect(!copy.profiles[0].intervalMode&&copy.profiles[0].cps==20,"mixed profiles keep independent rate modes");
    auto legacy=decodeSettings("{\"version\":1,\"profiles\":[{\"id\":\"old\",\"cps\":40,\"delay\":3}]}");
    expect(!legacy.profiles[0].intervalMode&&legacy.profiles[0].intervalMs==25&&legacy.profiles[0].delay==3&&intervalSeconds(legacy.profiles[0],.5)==.025,"old profiles retain CPS and startup delay");
    auto unicode=JsonReader("{\"x\":\"\\u017c\\ud83d\\udc2d\"}").parse();expect(unicode.at("x").string=="ż🐭","JSON Unicode escape and surrogate pair");
    for(auto bad:{"{", "[1,]", "{\"x\":NaN}", "{\"x\":01}", "{\"x\":\"\\ud800\"}", "true false"}) {bool rejected=false;try{JsonReader(bad).parse();}catch(...){rejected=true;}expect(rejected,"malformed JSON rejected");}
    auto sparse=decodeSettings("{\"profiles\":[{\"name\":\"test\",\"cps\":-10,\"output\":{\"vk\":9999},\"trigger\":{\"vk\":123}}]}");expect(sparse.profiles[0].cps==.1&&sparse.profiles[0].output.vk==1&&sparse.profiles[0].trigger.vk==0x75,"malformed profile fields normalized");
    auto badInterval=decodeSettings("{\"profiles\":[{\"intervalMode\":true,\"intervalMs\":-9}]}");
    expect(badInterval.profiles[0].intervalMode&&badInterval.profiles[0].intervalMs==.1,"malformed JSON interval normalized");
    namespace fs=std::filesystem;
    auto sandbox=fs::temp_directory_path()/("bakston-core-test-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    struct Cleanup {fs::path path;~Cleanup(){std::error_code ec;fs::remove_all(path,ec);}} cleanup{sandbox};
    auto fresh=profileDirectory(sandbox);
    expect(fresh==sandbox/"BakstonClicker"&&fs::is_directory(fresh),"fresh settings use the Bakston directory");
    fs::create_directories(sandbox/"PulseClicker");
    std::ofstream(sandbox/"PulseClicker"/"profiles.json")<<encodeSettings(legacy);
    std::ofstream(sandbox/"PulseClicker"/"profiles.json.bak")<<"previous backup";
    auto migrated=profileDirectory(sandbox);
    std::ifstream loaded(migrated/"profiles.json");std::string contents((std::istreambuf_iterator<char>(loaded)),{});
    auto migratedSettings=decodeSettings(contents);
    expect(migratedSettings.profiles[0].id=="old"&&migratedSettings.profiles[0].cps==40,"rebrand copies existing profile contents");
    expect(fs::exists(sandbox/"PulseClicker"/"profiles.json")&&fs::exists(migrated/"profiles.json.bak"),"migration preserves legacy files and copies backup");
    loaded.close();std::ofstream(migrated/"profiles.json")<<"new settings";
    profileDirectory(sandbox);std::ifstream kept(migrated/"profiles.json");std::getline(kept,contents);
    expect(contents=="new settings","migration never overwrites an existing Bakston config");
    auto parsedEmpty=parseAppFilter("");expect(parsedEmpty.empty()&&appAllowedParsed(parsedEmpty,"any.exe"),"parsed empty filter allows all");
    auto parsedApps=parseAppFilter("  CS2.exe ; notepad.exe ;  ");expect(parsedApps.size()==2&&appAllowedParsed(parsedApps,"cs2.exe")&&appAllowedParsed(parsedApps,"notepad.exe")&&!appAllowedParsed(parsedApps,"calc.exe")&&!appAllowedParsed(parsedApps,""),"parsed app filter matches trimmed lowercase names");
    Profile synced;applyCps(synced,25.0);
    expect(!synced.intervalMode&&std::abs(synced.cps-25.0)<1e-9&&std::abs(synced.intervalMs-40.0)<1e-9&&std::abs(effectiveCps(synced)-25.0)<1e-9&&std::abs(effectiveIntervalMs(synced)-40.0)<1e-9,"applyCps syncs intervalMs");
    applyIntervalMs(synced,500.0);
    expect(synced.intervalMode&&std::abs(synced.intervalMs-500.0)<1e-9&&std::abs(synced.cps-2.0)<1e-9&&std::abs(effectiveCps(synced)-2.0)<1e-9&&std::abs(effectiveIntervalMs(synced)-500.0)<1e-9,"applyIntervalMs syncs cps");
    applyIntervalMs(synced,60000.0);
    expect(synced.intervalMode&&std::abs(synced.intervalMs-60000.0)<1e-9&&std::abs(effectiveCps(synced)-1000.0/60000.0)<1e-9&&std::abs(intervalSeconds(synced,.5)-60.0)<1e-9,"long interval preserves exact 60s period");
    applyCps(synced,std::numeric_limits<double>::quiet_NaN());expect(synced.cps==20.0&&synced.intervalMs==50.0,"applyCps handles NaN");
    applyIntervalMs(synced,-5.0);expect(synced.intervalMs==0.1&&synced.cps==10000.0,"applyIntervalMs clamps lower bound");
    applyIntervalMs(synced,9e9);expect(synced.intervalMs==3600000.0&&synced.cps==0.1,"applyIntervalMs clamps upper bound");
    std::cout<<checks<<" core checks passed\n";
}
