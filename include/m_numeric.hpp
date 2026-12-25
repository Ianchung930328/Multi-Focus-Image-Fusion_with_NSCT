#pragma once
#include <opencv2/opencv.hpp>
#include <filesystem>
#include <fstream>
#include <chrono>
#include <numeric>
#include <random>
#include <iomanip>
#include <map>
#include <algorithm>
#include <iostream>
namespace mexp {
namespace fs=std::filesystem;
using Clock=std::chrono::steady_clock;
inline double elapsed(Clock::time_point t){return std::chrono::duration<double,std::milli>(Clock::now()-t).count();}
inline fs::path path(const std::string&s){return fs::u8path(s);}
inline cv::Mat read(const std::string&s,int flag=cv::IMREAD_UNCHANGED){std::ifstream f(path(s),std::ios::binary);if(!f)throw std::runtime_error("read "+s);std::vector<uchar>b((std::istreambuf_iterator<char>(f)),{});cv::Mat x=cv::imdecode(b,flag);if(x.empty())throw std::runtime_error("decode "+s);return x;}
inline void save(const fs::path&p,const cv::Mat&m){fs::create_directories(p.parent_path());std::vector<uchar>b;if(!cv::imencode(".png",m,b))throw std::runtime_error("PNG encode");std::ofstream f(p,std::ios::binary);f.write((char*)b.data(),b.size());if(!f)throw std::runtime_error("PNG write");}
inline cv::Mat rgb(const cv::Mat&x){cv::Mat z;if(x.channels()==1)cv::cvtColor(x,z,cv::COLOR_GRAY2BGR);else if(x.channels()==3)z=x;else throw std::runtime_error("unsupported channels");if(z.depth()!=CV_8U)throw std::runtime_error("not uint8");return z;}
inline cv::Mat normalized(const cv::Mat&x){cv::Mat z;rgb(x).convertTo(z,CV_64F,1./255);return z;}
inline cv::Mat gray(const cv::Mat&x){cv::Mat z(x.size(),CV_64F);auto a=normalized(x);for(int y=0;y<x.rows;y++){auto p=a.ptr<cv::Vec3d>(y);auto q=z.ptr<double>(y);for(int i=0;i<x.cols;i++)q[i]=p[i][2]*.298936021293775+p[i][1]*.587043074451121+p[i][0]*.114020904255103;}return z;}
inline cv::Mat box(const cv::Mat&x,int w=7,int border=cv::BORDER_REFLECT_101){cv::Mat z;cv::boxFilter(x,z,-1,{w,w},{-1,-1},true,border);return z;}
inline cv::Mat gaussian(const cv::Mat&x,double s){if(s==0)return x.clone();cv::Mat z;int k=2*int(std::ceil(3*s))+1;cv::GaussianBlur(x,z,{k,k},s,s,cv::BORDER_REFLECT_101);return z;}
struct Fields {cv::Mat e0,eab,eba,sab,sba,p,pr,r,v,mask,valid,ambiguous,low,saturated;std::map<std::string,double> time;double invariant_error=0;};
inline Fields brde(const cv::Mat&a8,const cv::Mat&b8){
 auto start=Clock::now();Fields f;auto t=Clock::now();auto a=gray(a8),b=gray(b8);f.time["luminance_ms"]=elapsed(t);
 t=Clock::now();cv::Mat d=a-b;f.e0=box(d.mul(d));f.eab=f.e0.clone();f.eba=f.e0.clone();f.sab=cv::Mat::zeros(a.size(),CV_64F);f.sba=f.sab.clone();f.time["local_error_ms"]=elapsed(t);double gt=0,lt=0;
 for(double s:{.5,1.,2.,3.,4.}){t=Clock::now();auto ga=gaussian(a,s),gb=gaussian(b,s);gt+=elapsed(t);t=Clock::now();cv::Mat da=ga-b,db=gb-a;auto ea=box(da.mul(da)),eb=box(db.mul(db));for(int y=0;y<a.rows;y++)for(int x=0;x<a.cols;x++){double q=ea.at<double>(y,x),r=eb.at<double>(y,x);if(q<f.eab.at<double>(y,x)){f.eab.at<double>(y,x)=q;f.sab.at<double>(y,x)=s;}if(r<f.eba.at<double>(y,x)){f.eba.at<double>(y,x)=r;f.sba.at<double>(y,x)=s;}}lt+=elapsed(t);}
 f.time["gaussian_scales_ms"]=gt;f.time["local_error_ms"]+=lt;t=Clock::now();auto ma=box(a),mb=box(b);cv::Mat va=box(a.mul(a))-ma.mul(ma),vb=box(b.mul(b))-mb.mul(mb);cv::max(va,vb,f.v);cv::max(f.v,0.,f.v);
 f.p=cv::Mat(a.size(),CV_64F);f.pr=f.p.clone();f.r=f.p.clone();f.mask=cv::Mat(a.size(),CV_8U);f.valid=f.mask.clone();f.ambiguous=f.mask.clone();f.low=f.mask.clone();f.saturated=f.mask.clone();
 for(int y=0;y<a.rows;y++)for(int x=0;x<a.cols;x++){double e0=f.e0.at<double>(y,x),ea=f.eab.at<double>(y,x),eb=f.eba.at<double>(y,x);double p=(eb-ea)/(e0+1e-12),r=std::min(ea,eb)/(e0+1e-12),s=p>=0?f.sab.at<double>(y,x):f.sba.at<double>(y,x);bool low=e0<=4./65025||f.v.at<double>(y,x)<=9./65025,amb=std::abs(p)<.2,sat=s==4;
  f.p.at<double>(y,x)=p;f.pr.at<double>(y,x)=(eb-ea)/(ea+eb+1e-12);f.r.at<double>(y,x)=r;f.mask.at<uchar>(y,x)=p>=0?255:0;f.low.at<uchar>(y,x)=low?255:0;f.ambiguous.at<uchar>(y,x)=amb?255:0;f.saturated.at<uchar>(y,x)=sat?255:0;f.valid.at<uchar>(y,x)=(!low&&!amb&&r<=.5&&s>0&&s<4)?255:0;
  f.invariant_error=std::max({f.invariant_error,-ea,-eb,ea-e0,eb-e0,std::abs(p)-1.});
 }
 f.time["preference_evidence_ms"]=elapsed(t);f.time["brde_ms"]=elapsed(start);if(!cv::checkRange(f.p)||f.invariant_error>1e-12)throw std::runtime_error("BRDE invariant failed");return f;
}
inline cv::Mat gated(const Fields&f,const cv::Mat&mf,cv::Mat&gate){gate=(mf!=f.mask)&f.valid;cv::Mat out=mf.clone();f.mask.copyTo(out,gate);return out;}
inline cv::Mat hard(const cv::Mat&a,const cv::Mat&b,const cv::Mat&mask){if(a.size()!=b.size()||a.type()!=b.type()||a.size()!=mask.size())throw std::runtime_error("shape/type mismatch");cv::Mat z=b.clone();a.copyTo(z,mask);return z;}
inline double avg(const cv::Mat&x,const cv::Mat&m=cv::Mat()){if(!m.empty()&&cv::countNonZero(m)==0)return NAN;return cv::mean(x,m)[0];}
inline cv::Mat err(const cv::Mat&x8,const cv::Mat&f8){auto x=normalized(x8),f=normalized(f8);cv::Mat z(x.size(),CV_64F);for(int y=0;y<x.rows;y++){auto a=x.ptr<cv::Vec3d>(y),b=f.ptr<cv::Vec3d>(y);auto q=z.ptr<double>(y);for(int i=0;i<x.cols;i++){auto d=a[i]-b[i];q[i]=d.dot(d)/3;}}return z;}
inline double psnr(double mse){return mse>0?-10*std::log10(mse):INFINITY;}
inline cv::Mat down(const cv::Mat&a){cv::Mat z(a.rows/2,a.cols/2,CV_64F);for(int y=0;y<z.rows;y++)for(int x=0;x<z.cols;x++)z.at<double>(y,x)=(a.at<double>(2*y,2*x)+a.at<double>(2*y+1,2*x)+a.at<double>(2*y,2*x+1)+a.at<double>(2*y+1,2*x+1))*.25;return z;}
inline double msssim(const cv::Mat&u8,const cv::Mat&v8){if(std::min(u8.rows,u8.cols)<176)return NAN;std::vector<cv::Mat>a,b;cv::split(normalized(u8),a);cv::split(normalized(v8),b);double result=0;double ws[]={.0448,.2856,.3001,.2363,.1333};auto k=cv::getGaussianKernel(11,1.5,CV_64F);
 for(int ch=0;ch<3;ch++){auto x=a[ch],y=b[ch];double product=1;for(int s=0;s<5;s++){auto blur=[&](const cv::Mat&t){cv::Mat z;cv::sepFilter2D(t,z,-1,k,k,{-1,-1},0,cv::BORDER_CONSTANT);return z(cv::Rect(5,5,z.cols-10,z.rows-10)).clone();};auto mx=blur(x),my=blur(y);cv::Mat vx=blur(x.mul(x))-mx.mul(mx),vy=blur(y.mul(y))-my.mul(my),co=blur(x.mul(y))-mx.mul(my);cv::Mat cs=(2*co+.0009)/(vx+vy+.0009),lum=(2*mx.mul(my)+.0001)/(mx.mul(mx)+my.mul(my)+.0001);double factor=s==4?cv::mean(lum.mul(cs))[0]:cv::mean(cs)[0];product*=std::pow(std::max(factor,0.),ws[s]);if(s<4){x=down(x);y=down(y);}}result+=product/3;}return result;}
inline double roissim(const cv::Mat&u8,const cv::Mat&v8,cv::Rect rc){if(rc.width<7||rc.height<7)return NAN;std::vector<cv::Mat>a,b;cv::split(normalized(u8)(rc),a);cv::split(normalized(v8)(rc),b);double sum=0;for(int c=0;c<3;c++){auto x=a[c],y=b[c],mx=box(x,7,cv::BORDER_REFLECT),my=box(y,7,cv::BORDER_REFLECT);cv::Mat vx=(box(x.mul(x),7,cv::BORDER_REFLECT)-mx.mul(mx))*(49./48),vy=(box(y.mul(y),7,cv::BORDER_REFLECT)-my.mul(my))*(49./48),co=(box(x.mul(y),7,cv::BORDER_REFLECT)-mx.mul(my))*(49./48);cv::Mat z=((2*mx.mul(my)+.0001).mul(2*co+.0009))/((mx.mul(mx)+my.mul(my)+.0001).mul(vx+vy+.0009));sum+=cv::mean(z(cv::Rect(3,3,z.cols-6,z.rows-6)))[0]/3;}return sum;}
// SciPy ndimage uniform_filter: axis0 then axis1, running sum with half-sample reflect.
inline cv::Mat scipybox(const cv::Mat&x,int w){cv::Mat a=x.clone();for(int axis=0;axis<2;axis++){cv::Mat z(x.size(),CV_64F);int length=axis?x.cols:x.rows,lines=axis?x.rows:x.cols;for(int line=0;line<lines;line++){auto at=[&](int i){i=cv::borderInterpolate(i,length,cv::BORDER_REFLECT);return axis?a.at<double>(line,i):a.at<double>(i,line);};double sum=0;for(int j=-w/2;j<=w/2;j++)sum+=at(j);for(int i=0;i<length;i++){if(i)sum+=at(i+w/2)-at(i-w/2-1);if(axis)z.at<double>(line,i)=sum/w;else z.at<double>(i,line)=sum/w;}}a=z;}return a;}
inline cv::Mat laplace_scipy(const cv::Mat&x){cv::Mat z(x.size(),CV_64F);for(int y=0;y<x.rows;y++)for(int c=0;c<x.cols;c++){int y0=cv::borderInterpolate(y-1,x.rows,cv::BORDER_REFLECT),y1=cv::borderInterpolate(y+1,x.rows,cv::BORDER_REFLECT),x0=cv::borderInterpolate(c-1,x.cols,cv::BORDER_REFLECT),x1=cv::borderInterpolate(c+1,x.cols,cv::BORDER_REFLECT);double center=x.at<double>(y,c);double v=x.at<double>(y0,c)-2*center+x.at<double>(y1,c);double h=x.at<double>(y,x0)-2*center+x.at<double>(y,x1);z.at<double>(y,c)=v+h;}return z;}
inline cv::Mat boundary_ab(const cv::Mat&a,const cv::Mat&b){auto ga=gray(a),gb=gray(b);auto qa=scipybox(cv::abs(laplace_scipy(ga)),15),qb=scipybox(cv::abs(laplace_scipy(gb)),15);cv::Mat cmp;cv::compare(qa,qb,cmp,cv::CMP_GE);cmp.convertTo(cmp,CV_64F,1./255);auto mix=scipybox(cmp,7);return (mix>.1)&(mix<.9);}
inline void npy(const fs::path&p,const cv::Mat&x){if(x.type()!=CV_64F)throw std::runtime_error("NPY double only");fs::create_directories(p.parent_path());std::string h="{'descr': '<f8', 'fortran_order': False, 'shape': ("+std::to_string(x.rows)+", "+std::to_string(x.cols)+"), }";h+=std::string((16-(10+h.size()+1)%16)%16,' ');h+='\n';std::ofstream f(p,std::ios::binary);f.write("\x93NUMPY\x01\x00",8);uint16_t n=(uint16_t)h.size();f.write((char*)&n,2);f.write(h.data(),h.size());for(int y=0;y<x.rows;y++)f.write((char*)x.ptr(y),x.cols*8);}
inline void cache(const fs::path&p,const Fields&f){std::ofstream o(p,std::ios::binary);int rows=f.p.rows,cols=f.p.cols;o.write((char*)&rows,4);o.write((char*)&cols,4);for(auto x:{f.p,f.r,f.e0,f.v,f.sab,f.sba})for(int y=0;y<rows;y++)o.write((char*)x.ptr(y),cols*8);}
inline Fields uncache(const fs::path&p){std::ifstream o(p,std::ios::binary);int rows=0,cols=0;o.read((char*)&rows,4);o.read((char*)&cols,4);if(rows<=0||cols<=0)throw std::runtime_error("bad cache");Fields f;for(cv::Mat* x:{&f.p,&f.r,&f.e0,&f.v,&f.sab,&f.sba}){x->create(rows,cols,CV_64F);o.read((char*)x->data,(size_t)rows*cols*8);}if(!o)throw std::runtime_error("incomplete cache");return f;}
inline cv::Mat signedmap(const cv::Mat&x,double limit){cv::Mat z(x.size(),CV_8UC3);for(int y=0;y<x.rows;y++)for(int c=0;c<x.cols;c++){double v=std::clamp(x.at<double>(y,c)/limit,-1.,1.);int a=int(255*(1-std::abs(v)));z.at<cv::Vec3b>(y,c)=v>=0?cv::Vec3b(a,255,a):cv::Vec3b(a,a,255);}return z;}
inline cv::Mat scalar(const cv::Mat&x,double limit){cv::Mat z;cv::min(cv::max(x/limit,0),1,z);z.convertTo(z,CV_8U,255);return z;}
inline std::string val(double x){if(!std::isfinite(x))return "";std::ostringstream s;s<<std::setprecision(17)<<x;return s.str();}
inline std::string quote(const std::string&s){std::string z="\"";for(char c:s){if(c=='"')z+='"';z+=c;}return z+'"';}
struct Csv {std::ofstream f;Csv(const fs::path&p,const std::string&header):f(p,std::ios::app){if(fs::file_size(p)==0)f<<header<<"\n";f<<std::setprecision(17);}void row(const std::vector<std::string>&x){for(size_t i=0;i<x.size();i++){if(i)f<<',';f<<quote(x[i]);}f<<'\n';f.flush();}};
inline std::string str(const cv::FileNode&n,const char*k){return n[k].empty()?"":(std::string)n[k];}
inline cv::FileStorage json(const fs::path&p){std::ifstream stream(p,std::ios::binary);std::string content((std::istreambuf_iterator<char>(stream)),{});if(content.size()>=3&&(unsigned char)content[0]==239&&(unsigned char)content[1]==187&&(unsigned char)content[2]==191)content.erase(0,3);cv::FileStorage f(content,cv::FileStorage::READ|cv::FileStorage::MEMORY|cv::FileStorage::FORMAT_JSON);if(!f.isOpened())throw std::runtime_error("JSON open "+p.string());return f;}
inline cv::Mat boolmask(const std::string&p){auto x=read(p,cv::IMREAD_GRAYSCALE);return x>0;}
}
