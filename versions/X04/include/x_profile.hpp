#pragma once
#include <chrono>
#include <map>
#include <string>
#include <mutex>
#include <fstream>
namespace xprof {
using Clock=std::chrono::steady_clock;
#ifdef X_PROFILE
inline bool enabled=true; inline std::map<std::string,std::pair<double,long long>> data; inline std::mutex mutex;
inline void add(const std::string&k,double ms=0,long long count=1){if(enabled){std::lock_guard<std::mutex>l(mutex);data[k].first+=ms;data[k].second+=count;}}
struct Scope{std::string key;Clock::time_point start;Scope(const char*k):key(k),start(Clock::now()){}~Scope(){add(key,std::chrono::duration<double,std::milli>(Clock::now()-start).count());}};
struct Sample{bool yes;Clock::time_point start;Sample(int i):yes(enabled&&i%1024==0){if(yes)start=Clock::now();}void mark(const char*k){if(yes){auto now=Clock::now();add(k,std::chrono::duration<double,std::milli>(now-start).count());start=now;}}};
inline void dump(const std::string&p){std::ofstream f(p);f<<"stage,inclusive_ms,calls_or_count,scope\n";for(auto z:data)f<<z.first<<','<<z.second.first<<','<<z.second.second<<",instrumented_inclusive_wall_or_thread_sample_not_additive\n";}
#else
inline void add(const std::string&,double=0,long long=1){} struct Scope{Scope(const char*){}};struct Sample{Sample(int){}void mark(const char*){}};inline void dump(const std::string&){}
#endif
}
