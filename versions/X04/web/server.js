'use strict';
// Loopback UI host only. All fusion and mask generation run in the unchanged C++ executable.
const http=require('http'),fs=require('fs'),path=require('path'),crypto=require('crypto'),os=require('os');
const {spawn}=require('child_process');
const ROOT=path.resolve(__dirname,'..'),ENGINE=path.join(ROOT,'bin','mfif_studio.exe');
const args=process.argv.slice(2),pi=args.indexOf('--port'),port=pi<0?8765:Number(args[pi+1]);
if(!Number.isInteger(port)||port<1||port>65535)throw Error('Invalid --port');
const allowed=new Set(['--open','--port']);for(let i=0;i<args.length;i++){if(!allowed.has(args[i]))throw Error('Unknown argument: '+args[i]);if(args[i]==='--port')i++;}
const origin=`http://127.0.0.1:${port}`,MAX_BODY=52*1024*1024;
let active=false;
const identity=()=>({protocol:'cpp-x04-v1',method:'C_G_W111_X04',package_root:ROOT,executable:ENGINE,sha256:crypto.createHash('sha256').update(fs.readFileSync(ENGINE)).digest('hex')});
function send(res,status,data,type='application/json; charset=utf-8'){const bytes=Buffer.isBuffer(data)?data:Buffer.from(typeof data==='string'?data:JSON.stringify(data));res.writeHead(status,{'Content-Type':type,'Content-Length':bytes.length,'Cache-Control':'no-store','X-Content-Type-Options':'nosniff'});res.end(bytes);}
function png(encoded){
 if(typeof encoded!=='string'||!encoded.length||!/^[A-Za-z0-9+/]*={0,2}$/.test(encoded))throw Error('無效的 PNG 資料');
 const data=Buffer.from(encoded,'base64');
 if(data.length<33||data.subarray(0,16).toString('hex')!=='89504e470d0a1a0a0000000d49484452')throw Error('請使用 PNG 影像');
 const w=data.readUInt32BE(16),h=data.readUInt32BE(20);
 if(w<8||h<8||w*h>4194304||data[24]!==8)throw Error('影像需為至少8×8、最多4,194,304像素的8位元PNG');
 return {data,w,h};
}
async function fuse(request){
 const a=png(request.a),b=png(request.b);if(a.w!==b.w||a.h!==b.h)throw Error('A/B尺寸不同');
 const dir=fs.mkdtempSync(path.join(os.tmpdir(),'mfif-web-'));
 try{
  const near=path.join(dir,'near.png'),far=path.join(dir,'far.png');fs.writeFileSync(near,a.data);fs.writeFileSync(far,b.data);
  await new Promise((resolve,reject)=>{
   const child=spawn(ENGINE,[near,far,'--out',dir,'--nogui'],{cwd:ROOT,windowsHide:true});
   let stderr='',timedOut=false;
   child.stdout.resume();child.stderr.on('data',d=>{stderr=(stderr+d.toString()).slice(-8192);});
   const timer=setTimeout(()=>{timedOut=true;child.kill();},300000);
   child.once('error',e=>{clearTimeout(timer);reject(e);});
   child.once('close',code=>{clearTimeout(timer);if(timedOut)return reject(Error('C++ 重建逾時'));if(code!==0){console.error(stderr);return reject(Error('C++ 融合失敗，請查看服務紀錄'));}resolve();});
  });
  const result={engine:identity()};for(const [key,file] of [['fused','fused.png'],['fg','foreground_mask.png'],['bg','background_mask.png']])result[key]='data:image/png;base64,'+fs.readFileSync(path.join(dir,file)).toString('base64');
  return result;
 }finally{
  // Only remove the unique temporary directory created above, never user inputs or package files.
  const resolved=path.resolve(dir),parent=path.resolve(os.tmpdir());
  if(path.dirname(resolved)===parent&&path.basename(resolved).startsWith('mfif-web-'))fs.rmSync(resolved,{recursive:true,force:true});
 }
}
const server=http.createServer(async(req,res)=>{
 if(req.method==='GET'&&req.url==='/api/status')return send(res,200,{application:'mfif-studio',...identity()});
 if(req.method==='GET'&&req.url==='/')return send(res,200,fs.readFileSync(path.join(__dirname,'index.html')),'text/html; charset=utf-8');
 if(req.method==='GET'&&req.url==='/native_masks.js')return send(res,200,fs.readFileSync(path.join(__dirname,'native_masks.js')),'text/javascript; charset=utf-8');
 if(req.method!=='POST'||req.url!=='/api/fuse')return send(res,404,{error:'Not found'});
 if(req.headers.host!==`127.0.0.1:${port}`||(req.headers.origin&&req.headers.origin!==origin))return send(res,403,{error:'請使用本機網站'});
 if(!(req.headers['content-type']||'').startsWith('application/json'))return send(res,415,{error:'需要 JSON 請求'});
 const length=Number(req.headers['content-length']);if(!Number.isFinite(length)||length<=0||length>MAX_BODY)return send(res,413,{error:'影像請求過大或為空'});
 if(active)return send(res,409,{error:'已有影像正在重建，請稍候'});
 active=true;
 try{const chunks=[];let size=0;for await(const chunk of req){size+=chunk.length;if(size>MAX_BODY)throw Error('影像請求過大');chunks.push(chunk);}const request=JSON.parse(Buffer.concat(chunks).toString());if(!request||typeof request!=='object')throw Error('無效請求');if(Object.keys(request).some(k=>k!=='a'&&k!=='b'))throw Error('融合僅接受 A/B');send(res,200,await fuse(request));}
 catch(e){console.error(e.message);if(!res.headersSent)send(res,400,{error:e.message});}
 finally{active=false;}
});
server.on('error',e=>{console.error(e.message);process.exitCode=1;});
server.listen(port,'127.0.0.1',()=>{console.log(`MFIF Studio: ${origin}/\nC++ backend: ${ENGINE}`);if(args.includes('--open'))spawn('explorer.exe',[origin+'/'],{windowsHide:true});});
