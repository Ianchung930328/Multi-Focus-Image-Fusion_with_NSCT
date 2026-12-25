// MFIF Studio: multi-focus fusion + foreground/background masks + atmospheric
// haze + movable virtual light, all with classical (non-learning) methods.
//
// Usage:
//   mfif_studio.exe                      (file dialogs: pick A, B, optional GT)
//   mfif_studio.exe A.png B.png [F.png] [--out DIR] [--nogui]
// If F is omitted and A is named xxx_A.png, a sibling xxx_F.png is used as GT.
//
// Pipeline
//  1. Fusion: the frozen C_G_W111 NSCT + sparse-representation method
//     (dmap_engine.hpp, pixel-identical to best_fuse.exe) that also records its
//     own per-patch / per-coefficient A-vs-B decisions.
//  2. Masks: texture-weighted pooling of those decisions, Otsu split, confident
//     seeds, GrabCut (graph cut + colour GMM) refinement, morphological clean-up.
//  3. Metrics vs GT: RGB PSNR and RGB MS-SSIM.
//  4. Haze: atmospheric scattering I = J t + A (1 - t), t = exp(-beta d), with
//     relative depth d from the masks (near foreground, far background) and the
//     airlight A estimated with the dark-channel rule.
//  5. Light: point light at an adjustable (x, y, height); Lambert + Blinn-Phong
//     shading on a foreground relief built from the mask distance transform,
//     plus in-scattered glow of the light inside the haze.
#include "dmap_engine.hpp"
#include <opencv2/highgui.hpp>
#include <commdlg.h>
#include <chrono>
using namespace uv;

namespace studio {

using Clock=std::chrono::steady_clock;
static double secondsSince(Clock::time_point t){return std::chrono::duration<double>(Clock::now()-t).count();}

// ---------------------------------------------------------------- fusion
struct Fusion{cv::Mat fused8,low,high;};

static cv::Mat ratio(const cv::Mat&num,const cv::Mat&den){
 cv::Mat r(num.size(),CV_64F);
 for(int y=0;y<r.rows;y++)for(int x=0;x<r.cols;x++){double n=den.at<double>(y,x);
  r.at<double>(y,x)=n>0?num.at<double>(y,x)/n:(x>0?r.at<double>(y,x-1):y>0?r.at<double>(y-1,x):0.5);}
 return r;}

static Fusion fuse(const cv::Mat&a,const cv::Mat&b,const fs::path&root){
 auto dict=root/L"resources"/L"DCT256.payload",cfg=root/L"config"/L"frozen_config.json";
 require(sha(dict)=="ec0ebd59adb5384544e6dcdd8039041895b2ecd40534fae1962c5a5d1d000477","DCT dictionary SHA256 mismatch");
 require(sha(cfg)=="e942dfc36b9aa8b0bf5e859521d5632e7f467a4368addf38228e388d642ca1b8","fixed config SHA256 mismatch");
 auto sel=json(cfg);Sparse sparse(dict,2);ons::Filters filters;
 auto performance=json(root/"config/performance.json");
 fastdm::Options options{(int)performance["mask"],(int)performance["threads"],512};
 require(options.mask==7&&options.threads>=1&&options.threads<=16,"decision maps require performance mask 7");
 fastdm::DecisionMaps dm;dm.init(a.size());fastdm::g_dm=&dm;
 auto y=fastdm::infer(a,b,sparse,filters,sel,options);fastdm::g_dm=nullptr;
 require(cv::checkRange(y,true,nullptr,-1e100,1e100),"nonfinite reconstruction");
 return {quantize(y),ratio(dm.lowA,dm.lowN),ratio(dm.highA,dm.highN)};}

// ---------------------------------------------------------------- masks
static cv::Mat gauss(const cv::Mat&x,double s){cv::Mat z;int r=int(4*s+0.5);cv::GaussianBlur(x,z,{2*r+1,2*r+1},s,s,cv::BORDER_REFLECT);return z;}
static cv::Mat box(const cv::Mat&x,int r){cv::Mat z;cv::boxFilter(x,z,-1,{2*r+1,2*r+1},{-1,-1},true,cv::BORDER_REFLECT);return z;}
static double percentile(const cv::Mat&x,double p){std::vector<double>v(x.begin<double>(),x.end<double>());size_t k=size_t(p/100*(v.size()-1));std::nth_element(v.begin(),v.begin()+k,v.end());return v[k];}

// Keep components of a 0/255 mask that are large, or medium and touching the frame.
static cv::Mat keepLarge(const cv::Mat&m,double frac,double edgeFrac=-1){
 cv::Mat lab,stats,cent;int n=cv::connectedComponentsWithStats(m,lab,stats,cent,4,CV_32S);
 std::vector<char>edge(n,0);
 for(int x=0;x<m.cols;x++){edge[lab.at<int>(0,x)]=1;edge[lab.at<int>(m.rows-1,x)]=1;}
 for(int y=0;y<m.rows;y++){edge[lab.at<int>(y,0)]=1;edge[lab.at<int>(y,m.cols-1)]=1;}
 double total=double(m.total());std::vector<char>keep(n,0);
 for(int i=1;i<n;i++){double s=stats.at<int>(i,cv::CC_STAT_AREA);keep[i]=s>=frac*total||(edgeFrac>=0&&edge[i]&&s>=edgeFrac*total);}
 cv::Mat out=cv::Mat::zeros(m.size(),CV_8U);
 for(int y=0;y<m.rows;y++)for(int x=0;x<m.cols;x++)if(keep[lab.at<int>(y,x)])out.at<uchar>(y,x)=255;
 return out;}

// Background pieces fully enclosed by foreground are textureless foreground surface.
static cv::Mat fillEnclosed(const cv::Mat&fg){
 cv::Mat bg=255-fg,lab;int n=cv::connectedComponents(bg,lab,4,CV_32S);std::vector<char>edge(n,0);
 for(int x=0;x<fg.cols;x++){edge[lab.at<int>(0,x)]=1;edge[lab.at<int>(fg.rows-1,x)]=1;}
 for(int y=0;y<fg.rows;y++){edge[lab.at<int>(y,0)]=1;edge[lab.at<int>(y,fg.cols-1)]=1;}
 cv::Mat out=fg.clone();
 for(int y=0;y<fg.rows;y++)for(int x=0;x<fg.cols;x++){int l=lab.at<int>(y,x);if(l>0&&!edge[l])out.at<uchar>(y,x)=255;}
 return out;}

struct Masks{cv::Mat fg;bool aIsFg=true;double split=0.5;};

static Masks makeMasks(const Fusion&f){
 const int h=f.fused8.rows,w=f.fused8.cols;
 // Use the same saved decision maps and foreground extraction as dmap_to_masks.py.
 cv::Mat low8,high8,low,high;
 f.low.convertTo(low8,CV_8U,255,0.5);f.high.convertTo(high8,CV_8U,255,0.5);
 low8.convertTo(low,CV_64F);high8.convertTo(high,CV_64F);
 cv::Mat sm=gauss((low+high)/(2*255),8);
 cv::Mat s8,tmp;sm.convertTo(s8,CV_8U,255);
 Masks M;M.split=cv::threshold(s8,tmp,0,255,cv::THRESH_BINARY|cv::THRESH_OTSU)/255.0;
 cv::Mat vote=sm-M.split,selectsA=vote>0;
 const size_t countA=cv::countNonZero(selectsA), countB=selectsA.total()-countA;
 require(countA>0&&countB>0,"decision maps contain no separable two source regions");
 cv::Mat g8,g,gx,gy,gradient;cv::cvtColor(f.fused8,g8,cv::COLOR_BGR2GRAY);g8.convertTo(g,CV_64F);
 g=gauss(g,1.4);
 cv::Sobel(g,gx,CV_64F,1,0,3,1,0,cv::BORDER_REFLECT);
 cv::Sobel(g,gy,CV_64F,0,1,3,1,0,cv::BORDER_REFLECT);
 cv::magnitude(gx,gy,gradient);
 cv::Mat texture=gauss(gradient,8),textured=texture>percentile(texture,70);
 cv::Scalar mean,deviation;cv::meanStdDev(vote,mean,deviation);
 const double margin=0.6*deviation[0];
 cv::Mat sureA=(vote>margin)&textured,sureB=(vote<-margin)&textured;
 cv::Mat k5=cv::getStructuringElement(cv::MORPH_RECT,{5,5});
 cv::morphologyEx(sureA,sureA,cv::MORPH_OPEN,k5,{-1,-1},1,cv::BORDER_CONSTANT,0);
 cv::morphologyEx(sureB,sureB,cv::MORPH_OPEN,k5,{-1,-1},1,cv::BORDER_CONSTANT,0);
 sureA=keepLarge(sureA,0.02,0.004);sureB=keepLarge(sureB,0.02,0.004);
 cv::Rect bottom(0,int(h*0.7),w,h-int(h*0.7));
 M.aIsFg=2*cv::countNonZero(selectsA(bottom))>=bottom.area();
 const cv::Mat&sureFG=M.aIsFg?sureA:sureB,&sureBG=M.aIsFg?sureB:sureA;
 cv::Mat fg=M.aIsFg?selectsA:(255-selectsA);
 if(std::min(countA,countB)>=5){
   cv::Mat gc(h,w,CV_8U,cv::Scalar(cv::GC_PR_BGD));
   gc.setTo(cv::GC_PR_FGD,fg);gc.setTo(cv::GC_FGD,sureFG);gc.setTo(cv::GC_BGD,sureBG);
   cv::Mat bgd,fgd;cv::setRNGSeed(0);
   cv::grabCut(f.fused8,gc,cv::Rect(),bgd,fgd,8,cv::GC_INIT_WITH_MASK);
   fg=(gc==cv::GC_FGD)|(gc==cv::GC_PR_FGD);
 }
 fg=keepLarge(fg,0.005);fg=fillEnclosed(fg);fg=255-keepLarge(255-fg,0.005);
 M.fg=fg;return M;}

// ---------------------------------------------------------------- metrics
struct Metrics{bool has=false;double psnr=0,msssim=0,psnrA=0,psnrB=0;};
static cv::Mat unit(const cv::Mat&x){cv::Mat z;x.convertTo(z,CV_64F,1/255.0);return z;}
static double psnr(const cv::Mat&u,const cv::Mat&v){cv::Mat d=u-v;double mse=cv::mean(d.mul(d)).dot(cv::Scalar(1,1,1,0))/3;return -10*std::log10(mse);}

// ---------------------------------------------------------------- haze + light
static cv::Mat guided(const cv::Mat&I,const cv::Mat&p,int r,double eps){
 cv::Mat mI=box(I,r),mp=box(p,r),cIp=box(I.mul(p),r)-mI.mul(mp),vI=box(I.mul(I),r)-mI.mul(mI);
 cv::Mat a=cIp/(vI+eps),b=mp-a.mul(mI);return box(a,r).mul(I)+box(b,r);}

struct Scene{cv::Mat J,alpha,depth,H,nx,ny,nz;cv::Vec3d air;int w=0,h=0;};
struct Params{double beta=1.2,strength=0.6,lz=0,radius=0;cv::Point2d light;};

static Scene buildScene(const cv::Mat&fused8,const cv::Mat&fg){
 Scene s;s.w=fused8.cols;s.h=fused8.rows;s.J=unit(fused8);
 cv::Mat g8,g;cv::cvtColor(fused8,g8,cv::COLOR_BGR2GRAY);g=unit(g8);
 // Soft, edge-aware foreground alpha (guided filter on the binary mask).
 cv::Mat m=unit(fg);s.alpha=guided(g,m,6,1e-3);cv::max(s.alpha,0,s.alpha);cv::min(s.alpha,1,s.alpha);
 // Relative depth: foreground near; background far and farther toward the top.
 s.depth=cv::Mat(fused8.size(),CV_64F);
 for(int y=0;y<s.h;y++){double farDepth=0.7+0.3*(1-double(y)/std::max(1,s.h-1));
  for(int x=0;x<s.w;x++){double a=s.alpha.at<double>(y,x);s.depth.at<double>(y,x)=a*0.1+(1-a)*farDepth;}}
 // Airlight: mean colour of the brightest 0.1% of the dark channel (He et al.).
 std::vector<cv::Mat>ch;cv::split(s.J,ch);cv::Mat dark=cv::min(cv::min(ch[0],ch[1]),ch[2]);
 cv::erode(dark,dark,cv::getStructuringElement(cv::MORPH_RECT,{15,15}));
 double thr=percentile(dark,99.9);cv::Vec3d sum(0,0,0);int n=0;
 for(int y=0;y<s.h;y++)for(int x=0;x<s.w;x++)if(dark.at<double>(y,x)>=thr){sum+=s.J.at<cv::Vec3d>(y,x);n++;}
 s.air=sum/std::max(n,1);for(int c=0;c<3;c++)s.air[c]=std::clamp(s.air[c],0.75,0.97);
 // Foreground relief from the mask distance transform (a rounded object);
 // heavy smoothing removes the medial-axis ridges. Background stays flat.
 cv::Mat D;cv::distanceTransform(fg,D,cv::DIST_L2,5);D.convertTo(D,CV_64F);double mx=0;cv::minMaxLoc(D,nullptr,&mx);
 cv::Mat hn;cv::sqrt(D/std::max(mx,1.0),hn);const double md=std::min(s.w,s.h);
 s.H=gauss(gauss(hn,0.04*md)*(0.35*md),2).mul(s.alpha);
 cv::Mat hx,hy;cv::Sobel(s.H,hx,CV_64F,1,0,3,0.125,0,cv::BORDER_REFLECT);cv::Sobel(s.H,hy,CV_64F,0,1,3,0.125,0,cv::BORDER_REFLECT);
 s.nx=cv::Mat(s.H.size(),CV_64F);s.ny=s.nx.clone();s.nz=s.nx.clone();
 for(int y=0;y<s.h;y++)for(int x=0;x<s.w;x++){double a=-hx.at<double>(y,x),b=-hy.at<double>(y,x),l=std::sqrt(a*a+b*b+1);
  s.nx.at<double>(y,x)=a/l;s.ny.at<double>(y,x)=b/l;s.nz.at<double>(y,x)=1/l;}
 return s;}

static cv::Mat render(const Scene&s,const Params&p,bool light){
 cv::Mat out(s.J.size(),CV_8UC3);const cv::Vec3d lc(0.85,0.95,1.0);// warm white, BGR
 const double R2=p.radius*p.radius,gs2=2*std::pow(0.6*p.radius,2);const bool lit=light&&p.strength>0;
 for(int y=0;y<s.h;y++)for(int x=0;x<s.w;x++){
  cv::Vec3d j=s.J.at<cv::Vec3d>(y,x),c=j,glow(0,0,0);double t=std::exp(-p.beta*s.depth.at<double>(y,x));
  if(lit){double hz=s.H.at<double>(y,x),lx=p.light.x-x,ly=p.light.y-y,lz=p.lz-hz,d2=lx*lx+ly*ly+lz*lz,d=std::sqrt(d2)+1e-9;lx/=d;ly/=d;lz/=d;
   double nx=s.nx.at<double>(y,x),ny=s.ny.at<double>(y,x),nz=s.nz.at<double>(y,x),diff=std::max(0.,nx*lx+ny*ly+nz*lz),att=1/(1+d2/R2);
   double hx=lx,hy=ly,hz2=lz+1,hn=std::sqrt(hx*hx+hy*hy+hz2*hz2),spec=std::pow(std::max(0.,(nx*hx+ny*hy+nz*hz2)/hn),32)*s.alpha.at<double>(y,x);
   for(int k=0;k<3;k++)c[k]=j[k]*((1-p.strength)+p.strength*(0.55+0.9*diff*att*lc[k]))+p.strength*0.35*spec*att*lc[k];
   double r2=(p.light.x-x)*(p.light.x-x)+(p.light.y-y)*(p.light.y-y);glow=lc*(p.strength*0.8*(1-t)*std::exp(-r2/gs2));}
  cv::Vec3b&o=out.at<cv::Vec3b>(y,x);
  for(int k=0;k<3;k++)o[k]=cv::saturate_cast<uchar>(255*std::clamp(c[k]*t+s.air[k]*(1-t)+glow[k],0.,1.)+0.5);}
 return out;}

// ---------------------------------------------------------------- GUI
struct Gui{
 const char*win="MFIF Studio";Scene*scene=nullptr;Params p;cv::Mat fused,a,b,fg,overlay,result,canvas;Metrics met;
 int view=1;bool dragLight=false,magnify=false,showMarker=true;cv::Point mouse;double ds=1;
};
static Gui G;
static const char*viewNames[]={"Result (haze+light)","Before | After","Fused","Source A","Source B","Foreground mask","Background mask","Mask boundary"};

static void label(cv::Mat&img,const std::string&t,cv::Point at){cv::putText(img,t,at,cv::FONT_HERSHEY_SIMPLEX,0.55,{0,0,0},3,cv::LINE_AA);cv::putText(img,t,at,cv::FONT_HERSHEY_SIMPLEX,0.55,{255,255,255},1,cv::LINE_AA);}

static cv::Mat composeView(){
 cv::Mat r=G.result.clone();
 if(G.showMarker&&G.p.strength>0){cv::Point lp(int(G.p.light.x),int(G.p.light.y));cv::circle(r,lp,7,{0,255,255},2,cv::LINE_AA);cv::drawMarker(r,lp,{0,255,255},cv::MARKER_CROSS,20,1);}
 cv::Mat v;cv::Mat fg3;
 switch(G.view){
  case 0:v=r;break;
  case 1:{cv::Mat f=G.fused.clone();label(f,"Before (fused)",{10,24});label(r,"After (haze + light)",{10,24});cv::hconcat(f,r,v);break;}
  case 2:{v=G.fused.clone();if(G.met.has)label(v,cv::format("PSNR %.2f dB  MS-SSIM %.4f",G.met.psnr,G.met.msssim),{10,24});break;}
  case 3:v=G.a.clone();break;
  case 4:v=G.b.clone();break;
  case 5:cv::cvtColor(G.fg,v,cv::COLOR_GRAY2BGR);break;
  case 6:cv::cvtColor(255-G.fg,v,cv::COLOR_GRAY2BGR);break;
  default:v=G.overlay.clone();break;}
 if(G.ds!=1)cv::resize(v,v,{},G.ds,G.ds,cv::INTER_AREA);
 // Magnifier: 4x inset around the cursor (right mouse button held).
 if(G.magnify){const int half=30,zoom=4;cv::Rect src(G.mouse.x-half,G.mouse.y-half,2*half,2*half);src&=cv::Rect(0,0,v.cols,v.rows);
  if(src.area()>0){cv::Mat inset;cv::resize(v(src),inset,{},zoom,zoom,cv::INTER_NEAREST);
   cv::Rect dst(G.mouse.x<v.cols/2?v.cols-inset.cols-8:8,8,inset.cols,inset.rows);dst&=cv::Rect(0,0,v.cols,v.rows);
   cv::rectangle(v,src,{0,0,255},1);inset(cv::Rect(0,0,dst.width,dst.height)).copyTo(v(dst));cv::rectangle(v,dst,{0,0,255},2);}}
 label(v,cv::format("[%d] %s",G.view,viewNames[G.view]),{10,v.rows-12});
 return v;}

static void onMouse(int ev,int x,int y,int,void*){
 G.mouse={x,y};
 if(ev==cv::EVENT_LBUTTONDOWN)G.dragLight=true;else if(ev==cv::EVENT_LBUTTONUP)G.dragLight=false;
 if(ev==cv::EVENT_RBUTTONDOWN)G.magnify=true;else if(ev==cv::EVENT_RBUTTONUP)G.magnify=false;
 if(G.dragLight&&(ev==cv::EVENT_LBUTTONDOWN||ev==cv::EVENT_MOUSEMOVE)&&(G.view==0||G.view==1)){
  double ix=x/G.ds,iy=y/G.ds;if(G.view==1&&ix>=G.scene->w)ix-=G.scene->w;
  G.p.light={std::clamp(ix,0.,G.scene->w-1.),std::clamp(iy,0.,G.scene->h-1.)};G.result=cv::Mat();}}

static void runGui(const fs::path&out){
 cv::namedWindow(G.win,cv::WINDOW_AUTOSIZE);cv::setMouseCallback(G.win,onMouse);
 const int dim=std::max(G.scene->w,G.scene->h);
 cv::createTrackbar("View",G.win,nullptr,7);cv::setTrackbarPos("View",G.win,G.view);
 cv::createTrackbar("Haze beta x100",G.win,nullptr,300);cv::setTrackbarPos("Haze beta x100",G.win,int(G.p.beta*100+0.5));
 cv::createTrackbar("Light %",G.win,nullptr,100);cv::setTrackbarPos("Light %",G.win,int(G.p.strength*100+0.5));
 cv::createTrackbar("Light height %",G.win,nullptr,100);cv::setTrackbarPos("Light height %",G.win,int(G.p.lz*100/dim+0.5));
 cv::createTrackbar("Light radius %",G.win,nullptr,200);cv::setTrackbarPos("Light radius %",G.win,int(G.p.radius*100/dim+0.5));
 std::cout<<"\nGUI: left-drag = move light (views 0/1), right-hold = 4x magnifier,\n"
            "     1-8 / View slider = switch view, h = hide light marker, s = save, q/Esc = quit\n";
 int saved=0;
 while(true){
  Params q=G.p;q.beta=cv::getTrackbarPos("Haze beta x100",G.win)/100.0;q.strength=cv::getTrackbarPos("Light %",G.win)/100.0;
  q.lz=cv::getTrackbarPos("Light height %",G.win)*dim/100.0;q.radius=std::max(1,cv::getTrackbarPos("Light radius %",G.win))*dim/100.0;
  G.view=std::clamp(cv::getTrackbarPos("View",G.win),0,7);
  if(G.result.empty()||q.beta!=G.p.beta||q.strength!=G.p.strength||q.lz!=G.p.lz||q.radius!=G.p.radius){G.p=q;G.result=render(*G.scene,G.p,true);}
  G.canvas=composeView();cv::imshow(G.win,G.canvas);
  int k=cv::waitKey(15);
  if(k==27||k=='q'||k=='Q')break;
  if(k>='1'&&k<='8')cv::setTrackbarPos("View",G.win,k-'1');
  if(k=='h'||k=='H')G.showMarker=!G.showMarker;
  if(k=='s'||k=='S'){saved++;auto stem=cv::format("gui_%02d_",saved);
   save(out/(stem+"result.png"),G.result);save(out/(stem+"view.png"),G.canvas);
   std::cout<<"saved "<<(out/(stem+"result.png")).u8string()<<"  (beta="<<G.p.beta<<" light=("<<G.p.light.x<<","<<G.p.light.y<<") strength="<<G.p.strength<<" height="<<G.p.lz<<" radius="<<G.p.radius<<")\n";}
  if(cv::getWindowProperty(G.win,cv::WND_PROP_VISIBLE)<1)break;}
 cv::destroyAllWindows();}

// ---------------------------------------------------------------- I/O
static cv::Mat load3(const fs::path&p){cv::Mat m=read(p.u8string());require(m.depth()==CV_8U,"only 8-bit images supported: "+p.u8string());
 if(m.channels()==1)cv::cvtColor(m,m,cv::COLOR_GRAY2BGR);else if(m.channels()==4)cv::cvtColor(m,m,cv::COLOR_BGRA2BGR);
 require(m.channels()==3,"unsupported channel count: "+p.u8string());return m;}

static fs::path pickFile(const wchar_t*title){
 static wchar_t buf[32768];buf[0]=0;OPENFILENAMEW o{};o.lStructSize=sizeof(o);
 o.lpstrFilter=L"Images (*.png;*.jpg;*.bmp;*.tif)\0*.png;*.jpg;*.jpeg;*.bmp;*.tif;*.tiff\0All files\0*.*\0";
 o.lpstrFile=buf;o.nMaxFile=32768;o.lpstrTitle=title;o.Flags=OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR;
 return GetOpenFileNameW(&o)?fs::path(buf):fs::path();}

static cv::Mat boundaryOverlay(const cv::Mat&fused,const cv::Mat&fg){
 cv::Mat o=fused.clone(),tint(fused.size(),CV_8UC3,cv::Scalar(255,80,0));cv::Mat bgv=255-fg;
 cv::Mat mixed;cv::addWeighted(fused,0.6,tint,0.4,0,mixed);mixed.copyTo(o,bgv);
 std::vector<std::vector<cv::Point>>cs;cv::findContours(fg.clone(),cs,cv::RETR_LIST,cv::CHAIN_APPROX_NONE);
 cv::drawContours(o,cs,-1,{0,255,0},2,cv::LINE_AA);return o;}

} // namespace studio

int wmain(int argc,wchar_t**argv){using namespace studio;try{
 std::vector<fs::path>pos;fs::path out;bool gui=true;
 for(int i=1;i<argc;i++){std::wstring s=argv[i];
  if(s==L"--help"||s==L"-h"){std::cout<<"Usage: mfif_studio [A B [F]] [--out DIR] [--nogui]\n  no arguments: choose files in dialogs\n";return 0;}
  if(s==L"--nogui")gui=false;else if(s==L"--out"&&i+1<argc)out=argv[++i];else pos.push_back(s);}
 if(pos.empty()){auto a=pickFile(L"Select image A (near focus)");if(a.empty())return 1;auto b=pickFile(L"Select image B (far focus)");if(b.empty())return 1;
  pos={a,b};auto f=pickFile(L"Select ground truth F (Cancel to skip)");if(!f.empty())pos.push_back(f);}
 require(pos.size()==2||pos.size()==3,"need A and B (and optionally F)");
 fs::path pa=fs::absolute(pos[0]),pb=fs::absolute(pos[1]),pf;
 if(pos.size()==3)pf=fs::absolute(pos[2]);
 else{auto st=pa.stem().wstring();if(st.size()>2&&(st.substr(st.size()-2)==L"_A"||st.substr(st.size()-2)==L"_a")){auto c=pa.parent_path()/(st.substr(0,st.size()-2)+L"_F"+pa.extension().wstring());if(fs::exists(c)){pf=c;std::cout<<"GT auto-detected: "<<pf.u8string()<<"\n";}}}
 if(out.empty())out=pa.parent_path()/L"mfif_out";out=fs::absolute(out);fs::create_directories(out);

 wchar_t exe[32768];DWORD count=GetModuleFileNameW(nullptr,exe,32768);require(count>0&&count<32768,"executable path");
 auto root=fs::path(exe).parent_path().parent_path();cv::setNumThreads(1);

 cv::Mat a=load3(pa),b=load3(pb);require(a.size()==b.size(),"A/B dimensions differ");require(a.rows>=8&&a.cols>=8,"minimum size 8x8");
 std::cout<<"Input "<<a.cols<<"x"<<a.rows<<"\n";

 auto t0=Clock::now();Fusion f=fuse(a,b,root);double tFuse=secondsSince(t0);
 std::cout<<"[1/4] fusion done        "<<tFuse<<" s\n";
 t0=Clock::now();Masks M=makeMasks(f);double tMask=secondsSince(t0);
 std::cout<<"[2/4] masks done         "<<tMask<<" s  (foreground = "<<(M.aIsFg?"A":"B")<<"-focused region, "<<100.0*cv::countNonZero(M.fg)/M.fg.total()<<"% of frame)\n";

 Metrics met;
 if(!pf.empty()){cv::Mat gt=load3(pf);require(gt.size()==a.size(),"GT size differs from A/B");
  cv::Mat F=unit(f.fused8),T=unit(gt);met.has=true;met.psnr=psnr(F,T);met.msssim=oeval::ms(F,T);met.psnrA=psnr(unit(a),T);met.psnrB=psnr(unit(b),T);
  std::cout<<"[3/4] metrics vs GT      PSNR "<<met.psnr<<" dB   MS-SSIM "<<met.msssim<<"   (A alone "<<met.psnrA<<" dB, B alone "<<met.psnrB<<" dB)\n";}
 else std::cout<<"[3/4] metrics skipped (no GT)\n";

 t0=Clock::now();Scene scene=buildScene(f.fused8,M.fg);
 Params p;const int dim=std::max(scene.w,scene.h);p.beta=1.2;p.strength=0.6;p.lz=0.4*dim;p.radius=0.5*dim;
 auto at=[&](double fx,double fy){Params q=p;q.light={fx*(scene.w-1),fy*(scene.h-1)};return q;};
 cv::Mat haze=render(scene,p,false),lightL=render(scene,at(0.15,0.3),true),lightR=render(scene,at(0.85,0.3),true);
 std::cout<<"[4/4] haze + light done  "<<secondsSince(t0)<<" s\n";

 cv::Mat fg=M.fg,bgm=255-M.fg,fgImg=cv::Mat::zeros(f.fused8.size(),CV_8UC3),bgImg=fgImg.clone();f.fused8.copyTo(fgImg,fg);f.fused8.copyTo(bgImg,bgm);
 cv::Mat to8low,to8high;f.low.convertTo(to8low,CV_8U,255,0.5);f.high.convertTo(to8high,CV_8U,255,0.5);
 cv::Mat overlay=boundaryOverlay(f.fused8,fg);
 save(out/"fused.png",f.fused8);save(out/"foreground_mask.png",fg);save(out/"background_mask.png",bgm);
 save(out/"foreground.png",fgImg);save(out/"background.png",bgImg);save(out/"mask_boundary.png",overlay);
 save(out/"decision_low.png",to8low);save(out/"decision_high.png",to8high);
 save(out/"haze.png",haze);save(out/"haze_light_left.png",lightL);save(out/"haze_light_right.png",lightR);
 {std::ofstream r(out/"metrics.txt");r<<"input\t"<<a.cols<<"x"<<a.rows<<"\nA\t"<<pa.u8string()<<"\nB\t"<<pb.u8string()<<"\n";
  if(met.has)r<<"GT\t"<<pf.u8string()<<"\nPSNR_fused_dB\t"<<met.psnr<<"\nMS-SSIM_fused\t"<<met.msssim<<"\nPSNR_A_alone_dB\t"<<met.psnrA<<"\nPSNR_B_alone_dB\t"<<met.psnrB<<"\n";
  r<<"fusion_seconds\t"<<tFuse<<"\nmask_seconds\t"<<tMask<<"\nforeground_source\t"<<(M.aIsFg?"A":"B")<<"\ndecision_split\t"<<M.split<<"\n";}
 std::cout<<"Outputs in "<<out.u8string()<<"\n";

 if(gui){G.scene=&scene;G.p=at(0.25,0.25);G.fused=f.fused8;G.a=a;G.b=b;G.fg=fg;G.overlay=overlay;G.met=met;
  G.ds=std::min({1.0,1500.0/(2.0*scene.w),900.0/scene.h});runGui(out);}
 return 0;
}catch(const std::exception&e){std::cerr<<"ERROR: "<<e.what()<<"\n";return 2;}}
