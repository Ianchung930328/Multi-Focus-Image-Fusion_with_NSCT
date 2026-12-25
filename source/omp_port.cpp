/* Error-bounded OMP2 numerical port. Algorithm and stopping rules follow
 * Ron Rubinstein, OMPBox v10, private/ompcore.c in the immutable author repo.
 * MATLAB memory/output APIs are replaced by a C ABI. See references.md.
 */
#include <cmath>
#include <algorithm>
#include <cstring>
#include "x_profile.hpp"
#include <omp.h>
static int x_threads=1; extern "C" void omp_set_threads(int n){x_threads=n;}
extern "C" __declspec(dllexport) int omp_batch_pre(
 const double* D,const double* G,const double* X,int count,int n,int m,
 double eps,const double* pre,double* reconstructed,double* l1,double* residual,int* natoms){
 if(n>64 || m>256 || n<=0 || m<=0)return -1;
 xprof::Scope timer("OMP_total");xprof::add("OMP_signals",0,count);
 #pragma omp parallel for schedule(static) num_threads(x_threads) if(x_threads>1)
 for(int sig=0;sig<count;sig++){xprof::Sample sample(sig);
  const double* x=X+sig*n; double dtx[256],alpha[256],L[4096]={0},c[64]={0},v[64],tmp[256];
  int ind[64];bool used[256]={false};double norm=0,prev=0;int k=0;
  for(int j=0;j<n;j++)norm+=x[j]*x[j];
  for(int atom=0;atom<m;atom++){double z=0;if(pre)z=pre[sig*m+atom];else for(int j=0;j<n;j++)z+=D[atom*n+j]*x[j];dtx[atom]=alpha[atom]=z;}
  sample.mark("OMP_initial_correlation_sample1024");while(norm>eps*eps && k<n){
   int pos=0;double best=std::abs(alpha[0]);
   for(int j=1;j<m;j++){double z=std::abs(alpha[j]);if(z>best){best=z;pos=j;}}
   if(used[pos] || alpha[pos]*alpha[pos]<1e-14)break;
   used[pos]=true;ind[k]=pos;
   if(k==0)L[0]=1;
   else{
    double ss=0;
    for(int i=0;i<k;i++){double z=G[ind[i]*m+pos];for(int j=0;j<i;j++)z-=L[i*64+j]*v[j];v[i]=z/L[i*64+i];ss+=v[i]*v[i];L[k*64+i]=v[i];}
    if(1-ss<=1e-14)break;
    L[k*64+k]=std::sqrt(1-ss);
   }
   k++;
   for(int i=0;i<k;i++){double z=dtx[ind[i]];for(int j=0;j<i;j++)z-=L[i*64+j]*v[j];v[i]=z/L[i*64+i];}
   for(int i=k-1;i>=0;i--){double z=v[i];for(int j=i+1;j<k;j++)z-=L[j*64+i]*c[j];c[i]=z/L[i*64+i];}
   // Same column-order accumulation as OMPBox mat_vec; contiguous SIMD loop.
   std::fill(tmp,tmp+m,0.0);
   for(int i=0;i<k;i++){const double* g=G+ind[i]*m;double z=c[i];for(int j=0;j<m;j++)tmp[j]+=g[j]*z;}
   for(int j=0;j<m;j++)alpha[j]=dtx[j]-tmp[j];
   double delta=0;for(int i=0;i<k;i++)delta+=c[i]*tmp[ind[i]];
   norm=norm-delta+prev;prev=delta;
  }
  sample.mark("OMP_iteration_sample1024");double* y=reconstructed+sig*n;std::fill(y,y+n,0.0);double score=0;
  // MEX sparse output sorts coefficients before D*w; preserve that summation order.
  for(int i=0;i<k;i++)for(int j=i+1;j<k;j++)if(ind[j]<ind[i]){std::swap(ind[i],ind[j]);std::swap(c[i],c[j]);}
  for(int i=0;i<k;i++){score+=std::abs(c[i]);for(int j=0;j<n;j++)y[j]+=D[ind[i]*n+j]*c[i];}
  double err=0;for(int j=0;j<n;j++)err+=(x[j]-y[j])*(x[j]-y[j]);
  l1[sig]=score;residual[sig]=std::sqrt(err);natoms[sig]=k;sample.mark("OMP_reconstruction_sample1024");
 }
 return 0;
}
extern "C" __declspec(dllexport) int omp_batch(const double*D,const double*G,const double*X,int count,int n,int m,double eps,double*Y,double*l1,double*res,int*atoms){return omp_batch_pre(D,G,X,count,n,m,eps,nullptr,Y,l1,res,atoms);}
