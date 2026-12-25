#include "x_engine.hpp"
using namespace uv;
int wmain(int argc,wchar_t**argv){try{
 if(argc==2&&std::wstring(argv[1])==L"--help"){std::cout<<"C_G_W111 fixed research method\nUsage: best_fuse A B OUTPUT.png\nSame-size uint8 RGB images, minimum 8x8. No mask/GT argument.\n";return 0;}
 require(argc==4,"Usage: best_fuse A B OUTPUT.png (no method, mask or GT argument)");
 cv::setNumThreads(1);wchar_t exe[32768];DWORD count=GetModuleFileNameW(nullptr,exe,32768);require(count>0&&count<32768,"executable path");
 auto root=fs::path(exe).parent_path().parent_path();auto dict=root/L"resources"/L"DCT256.payload",cfg=root/L"config"/L"frozen_config.json";
 require(sha(dict)=="ec0ebd59adb5384544e6dcdd8039041895b2ecd40534fae1962c5a5d1d000477","DCT dictionary SHA256 mismatch");
 require(sha(cfg)=="e942dfc36b9aa8b0bf5e859521d5632e7f467a4368addf38228e388d642ca1b8","fixed config SHA256 mismatch");
 fs::path pa(argv[1]),pb(argv[2]),po=fs::absolute(fs::path(argv[3]));
 require(po.extension()==L".png"||po.extension()==L".PNG","output extension must be .png");
 require(fs::weakly_canonical(po)!=fs::weakly_canonical(pa)&&fs::weakly_canonical(po)!=fs::weakly_canonical(pb),"output must differ from both inputs");
 auto a=read(pa.u8string()),b=read(pb.u8string());require(a.type()==CV_8UC3&&b.type()==CV_8UC3,"only uint8 three-channel RGB input supported");require(a.size()==b.size(),"A/B dimensions differ");require(a.rows>=8&&a.cols>=8,"minimum supported size is 8x8; no resizing performed");
 auto sel=json(cfg);Sparse sparse(dict,2);ons::Filters filters;
 auto performance=json(root/"config/performance.json");fast::Options options{(int)performance["mask"],(int)performance["threads"],512};require(options.mask>=0&&options.mask<=7&&options.threads>=1&&options.threads<=16,"performance configuration outside exact whitelist");auto y=fast::infer(a,b,sparse,filters,sel,options); require(cv::checkRange(y,true,nullptr,-1e100,1e100),"nonfinite reconstruction");save(po,quantize(y));std::cout<<"COMPLETE C_G_W111 "<<a.cols<<"x"<<a.rows<<"\n";return 0;
}catch(const std::exception&e){std::cerr<<"ERROR: "<<e.what()<<"\n";return 2;}}

