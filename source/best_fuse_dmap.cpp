// Same fusion as best_fuse.cpp, plus the algorithm's own decision maps.
// Usage: best_fuse_dmap A B OUTPUT.png
// Writes OUTPUT.png (fused) and, next to it:
//   <stem>_dmap_low.png      share of 8x8 SR low-frequency patches that picked A (255 = all A)
//   <stem>_dmap_high.png     share of NSCT high-frequency coefficients that picked A (255 = all A)
//   <stem>_dmap_combined.png mean of the two maps
// Maps are pooled over the 3 colour channels and both NSCT depths (2 and 4).
#include "dmap_engine.hpp"
using namespace uv;
static cv::Mat ratio8(const cv::Mat&num,const cv::Mat&den){
 cv::Mat r(num.size(),CV_64F);
 for(int y=0;y<r.rows;y++)for(int x=0;x<r.cols;x++){double n=den.at<double>(y,x);
  // Pixels no patch covered (last odd row/column) copy the nearest covered neighbour.
  r.at<double>(y,x)=n>0?num.at<double>(y,x)/n:(x>0?r.at<double>(y,x-1):y>0?r.at<double>(y-1,x):0.5);}
 return r;}
static cv::Mat to8(const cv::Mat&r){cv::Mat o;r.convertTo(o,CV_8U,255.0,0.5);return o;}
int wmain(int argc,wchar_t**argv){try{
 if(argc==2&&std::wstring(argv[1])==L"--help"){std::cout<<"C_G_W111 fixed research method + decision maps\nUsage: best_fuse_dmap A B OUTPUT.png\nWrites OUTPUT.png and OUTPUT_dmap_{low,high,combined}.png (white = A selected).\n";return 0;}
 require(argc==4,"Usage: best_fuse_dmap A B OUTPUT.png");
 cv::setNumThreads(1);wchar_t exe[32768];DWORD count=GetModuleFileNameW(nullptr,exe,32768);require(count>0&&count<32768,"executable path");
 auto root=fs::path(exe).parent_path().parent_path();auto dict=root/L"resources"/L"DCT256.payload",cfg=root/L"config"/L"frozen_config.json";
 require(sha(dict)=="ec0ebd59adb5384544e6dcdd8039041895b2ecd40534fae1962c5a5d1d000477","DCT dictionary SHA256 mismatch");
 require(sha(cfg)=="e942dfc36b9aa8b0bf5e859521d5632e7f467a4368addf38228e388d642ca1b8","fixed config SHA256 mismatch");
 fs::path pa(argv[1]),pb(argv[2]),po=fs::absolute(fs::path(argv[3]));
 require(po.extension()==L".png"||po.extension()==L".PNG","output extension must be .png");
 require(fs::weakly_canonical(po)!=fs::weakly_canonical(pa)&&fs::weakly_canonical(po)!=fs::weakly_canonical(pb),"output must differ from both inputs");
 auto a=read(pa.u8string()),b=read(pb.u8string());require(a.type()==CV_8UC3&&b.type()==CV_8UC3,"only uint8 three-channel RGB input supported");require(a.size()==b.size(),"A/B dimensions differ");require(a.rows>=8&&a.cols>=8,"minimum supported size is 8x8; no resizing performed");
 auto sel=json(cfg);Sparse sparse(dict,2);ons::Filters filters;
 auto performance=json(root/"config/performance.json");fastdm::Options options{(int)performance["mask"],(int)performance["threads"],512};
 // Decision recording lives in the blocklow (mask bit 4) and selectHighDM paths of the mask==7 engine.
 require(options.mask==7&&options.threads>=1&&options.threads<=16,"decision maps require performance mask 7");
 fastdm::DecisionMaps dm;dm.init(a.size());fastdm::g_dm=&dm;
 auto y=fastdm::infer(a,b,sparse,filters,sel,options);fastdm::g_dm=nullptr;
 require(cv::checkRange(y,true,nullptr,-1e100,1e100),"nonfinite reconstruction");save(po,quantize(y));
 cv::Mat low=ratio8(dm.lowA,dm.lowN),high=ratio8(dm.highA,dm.highN),comb=(low+high)*0.5;
 auto stem=po.parent_path()/po.stem();
 save(fs::path(stem.wstring()+L"_dmap_low.png"),to8(low));
 save(fs::path(stem.wstring()+L"_dmap_high.png"),to8(high));
 save(fs::path(stem.wstring()+L"_dmap_combined.png"),to8(comb));
 std::cout<<"COMPLETE C_G_W111+DMAP "<<a.cols<<"x"<<a.rows<<" lowA="<<cv::mean(low)[0]<<" highA="<<cv::mean(high)[0]<<"\n";return 0;
}catch(const std::exception&e){std::cerr<<"ERROR: "<<e.what()<<"\n";return 2;}}
