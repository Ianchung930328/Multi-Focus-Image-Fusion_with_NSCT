#pragma once
#include "m_numeric.hpp"
namespace nt {
using Row=std::map<std::string,std::string>;
inline std::vector<std::string>parse(const std::string&s){std::vector<std::string>v;std::string x;bool quoted=false;for(size_t i=0;i<s.size();i++){char c=s[i];if(c=='"'){if(quoted&&i+1<s.size()&&s[i+1]=='"'){x+='"';i++;}else quoted=!quoted;}else if(c==','&&!quoted){v.push_back(x);x.clear();}else if(c!='\r')x+=c;}v.push_back(x);return v;}
inline std::vector<Row>read(const std::filesystem::path&p){std::ifstream f(p);std::string line;if(!std::getline(f,line))return {};if(line.size()>3&&(uchar)line[0]==239)line=line.substr(3);auto headers=parse(line);std::vector<Row>out;while(std::getline(f,line)){auto a=parse(line);Row r;for(size_t i=0;i<headers.size()&&i<a.size();i++)r[headers[i]]=a[i];out.push_back(r);}return out;}
inline double num(const Row&r,const std::string&k){auto i=r.find(k);if(i==r.end()||i->second.empty())return NAN;return std::stod(i->second);}
inline std::string s(const Row&r,const std::string&k){auto i=r.find(k);return i==r.end()?"":i->second;}
inline double mean(const std::vector<double>&v){double sum=0;size_t n=0;for(double q:v)if(std::isfinite(q)){sum+=q;n++;}return n?sum/n:NAN;}
inline void write(const std::filesystem::path&p,const std::string&s){std::filesystem::create_directories(p.parent_path());std::ofstream f(p);f<<s;}
inline std::string f(double v,int precision=8){std::ostringstream s;s<<std::setprecision(precision)<<v;return s.str();}
inline void text(cv::Mat&im,const std::string&s,int x,int y,double scale=.6,cv::Scalar color=cv::Scalar(30,30,30)){cv::putText(im,s,{x,y},cv::FONT_HERSHEY_SIMPLEX,scale,color,1,cv::LINE_AA);}
}
