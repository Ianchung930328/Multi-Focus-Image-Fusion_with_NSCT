#pragma once
#include "mst.hpp"
#include "table.hpp"
#include <bcrypt.h>
#include <set>
namespace omst {
inline std::string sha(const fs::path&p){BCRYPT_ALG_HANDLE a=nullptr;BCRYPT_HASH_HANDLE h=nullptr;DWORD n=0,len=0;BCryptOpenAlgorithmProvider(&a,BCRYPT_SHA256_ALGORITHM,nullptr,0);BCryptGetProperty(a,BCRYPT_OBJECT_LENGTH,(PUCHAR)&len,sizeof len,&n,0);std::vector<uchar>object(len),hash(32),buf(1<<20);BCryptCreateHash(a,&h,object.data(),len,nullptr,0,0);std::ifstream f(p,std::ios::binary);if(!f)throw std::runtime_error("hash missing "+p.u8string());while(f){f.read((char*)buf.data(),buf.size());if(f.gcount())BCryptHashData(h,buf.data(),ULONG(f.gcount()),0);}BCryptFinishHash(h,hash.data(),32,0);BCryptDestroyHash(h);BCryptCloseAlgorithmProvider(a,0);std::ostringstream s;for(auto b:hash)s<<std::hex<<std::setw(2)<<std::setfill('0')<<int(b);return s.str();}
inline std::string number(double v){if(std::isnan(v))return "";if(std::isinf(v))return v>0?"inf":"-inf";return val(v);}
inline void rawsave(const fs::path&p,const cv::Mat&x){std::ofstream f(p,std::ios::binary);int r=x.rows,c=x.cols,t=x.type();f.write((char*)&r,4);f.write((char*)&c,4);f.write((char*)&t,4);for(int y=0;y<r;y++)f.write((char*)x.ptr(y),c*x.elemSize());}
inline void rootCheck(const fs::path&root,const fs::path&p){auto r=fs::weakly_canonical(root),q=fs::weakly_canonical(p);auto it=q.begin();for(auto s:r){if(it==q.end()||_wcsicmp(s.c_str(),it->c_str()))throw std::runtime_error("write outside run");++it;}}
inline std::vector<nt::Row> manifest(const fs::path&r){auto rows=nt::read(r/"manifests/benchmark312_manifest.csv");if(rows.size()!=312)throw std::runtime_error("312 whitelist required");auto j=json(r/"manifests/inference_AB.json");std::set<std::string>sealed,keys;for(auto x:j["sealed_ids"])sealed.insert((std::string)x);for(auto p:rows){auto c=nt::s(p,"cohort"),id=nt::s(p,"id");if(!keys.insert(c+"/"+id).second)throw std::runtime_error("duplicate pair");if(c=="Real-MFF_Benchmark180"&&sealed.count(id))throw std::runtime_error("sealed scene");if(c!="Real-MFF_Benchmark180"&&c!="MFI-WHU"&&c!="Teacher_Level1"&&c!="Teacher_Level2")throw std::runtime_error("unregistered cohort");}return rows;}
}
