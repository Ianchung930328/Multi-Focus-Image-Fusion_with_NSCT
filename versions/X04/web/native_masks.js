/* Native mask adapter. Fusion and masks are produced by C++ X04. */
(function(root,factory){
 if(typeof module!=='undefined'&&module.exports)module.exports=factory;
 else root.NativeMasks=factory(root.MF);
})(globalThis,function(MF){
 'use strict';
 const DEFAULT_MODE='M0';
 function validate(an){
  const n=an.w*an.h;
  for(const key of ['alpha','mask','raw','dfd'])if(an[key]?.length!==n)throw Error('Mask array shape: '+key);
  for(let i=0;i<n;i++){
   if(!Number.isFinite(an.alpha[i])||an.alpha[i]<0||an.alpha[i]>1)throw Error('Invalid alpha');
   if(!Number.isFinite(an.dfd[i])||an.dfd[i]<0||an.dfd[i]>1)throw Error('Invalid relative depth');
   if(an.mask[i]!==Number(an.alpha[i]>=.5))throw Error('Mask threshold mismatch');
   if(![0,1,2].includes(an.raw[i]))throw Error('Invalid mask');
  }
 }
 function analyze(inputs,mode=DEFAULT_MODE,options={}){
  if(mode!=='M0')throw Error('Only native masks are supported');
  const {A,B,F,nativeFg}=inputs,W=A.w,H=A.h;
  if(![B,F].every(p=>p.w===W&&p.h===H)||nativeFg?.length!==W*H)throw Error('Native mask unavailable or size mismatch');
  const max=options.analysisMax||720,ka=Math.min(1,max/Math.max(W,H)),aw=Math.max(2,Math.round(W*ka)),ah=Math.max(2,Math.round(H*ka));
  const planeAt=options.planesAt;
  if(typeof planeAt!=='function')throw Error('Missing image sampler');
  const a0=MF.analyze(planeAt(A,aw,ah),planeAt(B,aw,ah),null,{swap:false});
  let an=ka<1?MF.upscaleAnalysis(a0,F,{correctAxes:false}):{...a0};
  an={...an,alpha:Float32Array.from(an.alpha),mask:Uint8Array.from(an.mask),raw:Uint8Array.from(an.raw),dfd:Float32Array.from(an.dfd)};
  let fore=0,ab=0;
  for(let i=0;i<W*H;i++){an.alpha[i]=an.mask[i]=an.raw[i]=nativeFg[i]?1:0;fore+=an.mask[i];ab+=(A.sr[i]-B.sr[i])**2+(A.sg[i]-B.sg[i])**2+(A.sb[i]-B.sb[i])**2;}
  an.depth_policy='legacy_pre_override_dfd';validate(an);
  const renderable=fore>0&&fore<W*H&&ab/(3*W*H)>1e-12;
  return {mode,an,renderable,warning:renderable?'':'遮罩不可可靠判定；全焦圖保留，依遮罩的霧與光源已停用。'};
 }
 function images(an){
  validate(an);const n=an.w*an.h,fg=new Uint8ClampedArray(n*4),bg=new Uint8ClampedArray(n*4),alpha=new Uint8ClampedArray(n*4);
  for(let i=0;i<n;i++)for(let c=0;c<4;c++){const j=4*i+c;if(c===3)fg[j]=bg[j]=alpha[j]=255;else{fg[j]=255*an.mask[i];bg[j]=255-fg[j];alpha[j]=Math.round(255*an.alpha[i]);}}
  return {fg,bg,alpha};
 }
 return {DEFAULT_MODE,analyze,images,validate};
});
