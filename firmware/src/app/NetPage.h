// =============================================================================
// NetPage.h — صفحه‌ی وب ربات (آپدیت ۴۵): لاگ زنده، فرمان‌ها، آپلود firmware، تنظیم Wi-Fi
// یک فایل HTML کامل، بدون هیچ چیز از اینترنت (در شبکه‌ی Ivy-setup هم کار می‌کند).
// =============================================================================
#pragma once

namespace app {
namespace net {

constexpr const char kPage[] = R"HTML(<!DOCTYPE html>
<html lang="fa" dir="rtl"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,viewport-fit=cover">
<meta name="theme-color" content="#0d0f12"><title>Ivy</title>
<style>
:root{--bg:#0d0f12;--card:#161a20;--line:#262c35;--text:#e6e9ee;--dim:#8a93a0;--acc:#7cc4ff;--ok:#6fd39a;--bad:#ff7b7b}
*{box-sizing:border-box}html,body{margin:0;background:var(--bg);color:var(--text);font:15px/1.5 system-ui,-apple-system,"Segoe UI",Tahoma,sans-serif}
header{position:sticky;top:0;z-index:2;background:var(--bg);padding:10px 12px 8px;border-bottom:1px solid var(--line);display:flex;align-items:center;gap:10px}
header b{font-size:18px}#dot{width:10px;height:10px;border-radius:50%;background:var(--dim);flex:none}
#st{color:var(--dim);font-size:12.5px;direction:ltr;text-align:left;flex:1;white-space:nowrap;overflow:hidden;text-overflow:ellipsis}
main{padding:10px 12px 90px;max-width:900px;margin:auto}
#log{background:#090b0e;border:1px solid var(--line);border-radius:12px;height:58vh;overflow:auto;margin:0;padding:10px;
 direction:ltr;text-align:left;font:12px/1.45 ui-monospace,Menlo,Consolas,monospace;white-space:pre-wrap;word-break:break-word}
.row{display:flex;gap:8px;margin-top:10px;flex-wrap:wrap}
button,input{font:inherit;color:var(--text);background:var(--card);border:1px solid var(--line);border-radius:10px;padding:9px 12px}
button{cursor:pointer}button:active{background:#202631}button.on{border-color:var(--acc);color:var(--acc)}
#cmd{flex:1;min-width:0;direction:ltr;text-align:left}
.chips button{padding:6px 10px;font-size:13px;direction:ltr}
details{background:var(--card);border:1px solid var(--line);border-radius:12px;margin-top:12px;padding:4px 12px}
summary{cursor:pointer;padding:8px 0;font-weight:600}details p{color:var(--dim);font-size:13px;margin:4px 0 10px}
details input{width:100%;direction:ltr;text-align:left;margin:4px 0}
#bar{height:8px;background:var(--line);border-radius:4px;overflow:hidden;margin:8px 0}#bar i{display:block;height:100%;width:0;background:var(--acc)}
#msg{font-size:13px;margin:6px 0 10px;min-height:1em}
#emo{background:var(--card);border:1px solid var(--line);border-radius:12px;padding:8px 12px;margin-bottom:10px;
 display:grid;grid-template-columns:auto 1fr 2.4em;gap:4px 10px;align-items:center;font-size:13px}
#emo .b{height:9px;background:var(--line);border-radius:5px;overflow:hidden;position:relative;direction:ltr}
#emo .b i{position:absolute;left:0;top:0;bottom:0;border-radius:5px;transition:width .6s}
#emo .b s{position:absolute;left:0;top:0;bottom:0;background:rgba(0,0,0,.45);border-right:1px solid #000}
#emo .n{color:var(--dim);direction:ltr;text-align:left;font-variant-numeric:tabular-nums}
</style></head><body>
<header><span id="dot"></span><b>Ivy</b><span id="st">…</span><a href="/cam" style="color:var(--acc);text-decoration:none;flex:none">دوربین</a></header>
<main>
<div id="emo"></div>
<pre id="log"></pre>
<div class="row"><input id="cmd" placeholder="STATUS" autocapitalize="none" autocomplete="off" spellcheck="false"><button id="send">بفرست</button></div>
<div class="row chips" id="chips"></div>
<div class="row"><button id="auto" class="on">دنبال کردن لاگ</button><button id="clear">پاک کردن صفحه</button><button id="save">ذخیره‌ی لاگ</button></div>
<details><summary>آپدیت با فایل <bdi dir="ltr">firmware.bin</bdi></summary>
<p>فایل <span dir="ltr">.pio/build/esp32s3/firmware.bin</span> را انتخاب کن. ربات بعد از نوشتن، خودش ری‌استارت می‌شود.</p>
<input type="file" id="fw" accept=".bin"><div id="bar"><i></i></div><div id="msg"></div>
<button id="up">آپلود</button></details>
<details><summary>Wi-Fi</summary>
<p>اسم و رمز Wi-Fi خانه. بعد از ذخیره به آن وصل می‌شود (آدرس جدیدش در لاگ می‌آید).</p>
<input id="ss" placeholder="Wi-Fi name" autocapitalize="none" autocomplete="off"><input id="pw" type="password" placeholder="password">
<div class="row" style="margin-bottom:10px"><button id="wsave">ذخیره و اتصال</button></div></details>
</main>
<script>
const $=s=>document.querySelector(s),log=$('#log');let next=0,auto=true,busy=false,hist=[],hi=0,text='';
const chips=['STATUS','EMO','VOICE','I2C','CAL=1','CAL=0','MEM','SOUNDS','SONG','WIFI','HELP','RESTART'];
// update 54: the feelings (the order of the robot's "emo" list)
const EMO=[['شادی','#ffd166'],['علاقه','#ff8fb1'],['دلخوری','#ff7b7b'],['ناراحتی','#7cc4ff'],['تنهایی','#a99cff'],['ترس','#c9d1d9'],['هیجان','#6fd39a']];
for(const [n,c] of EMO){const l=document.createElement('span');l.textContent=n;const b=document.createElement('div');b.className='b';
 b.innerHTML='<i style="background:'+c+';width:0"></i>';const v=document.createElement('span');v.className='n';v.textContent='–';$('#emo').append(l,b,v)}
function emo(a,scar){const bs=$('#emo').querySelectorAll('.b'),ns=$('#emo').querySelectorAll('.n');
 a.forEach((x,i)=>{bs[i].firstChild.style.width=x+'%';ns[i].textContent=x});
 const h=bs[2];let s=h.querySelector('s');if(scar>0){if(!s){s=document.createElement('s');h.append(s)}s.style.width=scar+'%';s.title='scar'}else if(s)s.remove()}
for(const c of chips){const b=document.createElement('button');b.textContent=c;b.onclick=()=>send(c);$('#chips').append(b)}
function add(t){if(!t)return;text+=t;if(text.length>1000000)text=text.slice(-800000);
 log.append(document.createTextNode(t));while(log.childNodes.length>1500)log.removeChild(log.firstChild);
 if(auto)log.scrollTop=log.scrollHeight}
async function poll(){if(busy||document.hidden)return;busy=true;
 try{const r=await fetch('/log?from='+next,{cache:'no-store'});if(r.ok){const n=r.headers.get('X-Next');add(await r.text());if(n)next=+n;dot(true)}else dot(false)}
 catch(e){dot(false)}busy=false}
function dot(ok){$('#dot').style.background=ok?'var(--ok)':'var(--bad)'}
async function status(){try{const j=await (await fetch('/status',{cache:'no-store'})).json();
 $('#st').textContent=j.net+'  '+j.ip+'  '+j.rssi+' dBm  RAM '+j.ram+' KB  up '+j.up;if(j.emo)emo(j.emo,j.scar||0)}catch(e){$('#st').textContent='offline'}}
async function send(c){c=c.trim();if(!c)return;if(hist[hist.length-1]!==c)hist.push(c);hi=hist.length;
 if(c.toUpperCase()==='RESTART'&&!confirm('Restart the robot?'))return;
 await fetch('/cmd',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:'c='+encodeURIComponent(c)});setTimeout(poll,150)}
$('#send').onclick=()=>{send($('#cmd').value);$('#cmd').value=''};
$('#cmd').onkeydown=e=>{if(e.key==='Enter'){$('#send').click()}
 else if(e.key==='ArrowUp'&&hi>0){$('#cmd').value=hist[--hi]}else if(e.key==='ArrowDown'&&hi<hist.length){hi++;$('#cmd').value=hist[hi]||''}};
$('#auto').onclick=()=>{auto=!auto;$('#auto').classList.toggle('on',auto);if(auto)log.scrollTop=log.scrollHeight};
log.onscroll=()=>{const end=log.scrollHeight-log.scrollTop-log.clientHeight<30;if(end!==auto){auto=end;$('#auto').classList.toggle('on',auto)}};
$('#clear').onclick=()=>{log.textContent=''};
$('#save').onclick=()=>{const a=document.createElement('a');a.href=URL.createObjectURL(new Blob([text],{type:'text/plain'}));
 a.download='ivy-'+new Date().toISOString().slice(0,19).replace(/[:T]/g,'-')+'.log';a.click()};
$('#up').onclick=()=>{const f=$('#fw').files[0];if(!f){$('#msg').textContent='اول فایل را انتخاب کن';return}
 const x=new XMLHttpRequest(),d=new FormData();d.append('fw',f,f.name);
 x.upload.onprogress=e=>{if(e.lengthComputable)$('#bar i').style.width=(100*e.loaded/e.total)+'%'};
 x.onload=()=>{$('#msg').style.color=x.status==200?'var(--ok)':'var(--bad)';$('#msg').textContent=x.responseText};
 x.onerror=()=>{$('#msg').style.color='var(--bad)';$('#msg').textContent='قطع شد'};
 $('#msg').style.color='var(--dim)';$('#msg').textContent='در حال آپلود…';x.open('POST','/update');x.send(d)};
$('#wsave').onclick=async()=>{const s=$('#ss').value.trim();if(!s)return;
 const r=await fetch('/wifi',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},
  body:'s='+encodeURIComponent(s)+'&p='+encodeURIComponent($('#pw').value)});alert(await r.text())};
document.addEventListener('visibilitychange',()=>{if(!document.hidden){poll();status()}});
poll();status();setInterval(poll,600);setInterval(status,2000);
</script></body></html>)HTML";

// Update 48: the camera view - what the robot sees (the grey picture it works with, 160x120),
// the cells it counts as "moving" (red), and where it thinks the person is (the ring).
constexpr const char kCamPage[] = R"HTML(<!DOCTYPE html>
<html lang="fa" dir="rtl"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,viewport-fit=cover">
<meta name="theme-color" content="#0d0f12"><title>Ivy - camera</title>
<style>
:root{--bg:#0d0f12;--card:#161a20;--line:#262c35;--text:#e6e9ee;--dim:#8a93a0;--acc:#7cc4ff;--ok:#6fd39a;--bad:#ff7b7b}
*{box-sizing:border-box}html,body{margin:0;background:var(--bg);color:var(--text);font:15px/1.5 system-ui,-apple-system,"Segoe UI",Tahoma,sans-serif}
header{position:sticky;top:0;background:var(--bg);padding:10px 12px 8px;border-bottom:1px solid var(--line);display:flex;align-items:center;gap:10px}
header b{font-size:18px;flex:1}a{color:var(--acc);text-decoration:none}
main{padding:12px;max-width:720px;margin:auto}
#wrap{position:relative;background:#000;border:1px solid var(--line);border-radius:12px;overflow:hidden}
canvas{display:block;width:100%;height:auto;image-rendering:pixelated}
#over{position:absolute;inset:0;display:flex;align-items:center;justify-content:center;text-align:center;padding:20px;
 color:var(--dim);background:rgba(13,15,18,.85)}
#info{direction:ltr;text-align:left;font:12.5px/1.6 ui-monospace,Menlo,Consolas,monospace;color:var(--dim);margin-top:8px;min-height:3.2em}
.row{display:flex;gap:8px;margin-top:10px;flex-wrap:wrap}
button{font:inherit;color:var(--text);background:var(--card);border:1px solid var(--line);border-radius:10px;padding:8px 12px;cursor:pointer}
button.on{border-color:var(--acc);color:var(--acc)}p{color:var(--dim);font-size:13px}
</style></head><body>
<header><b>Ivy &middot; دوربین</b><a href="/">برگشت به لاگ</a></header>
<main>
<div id="wrap"><canvas id="c" width="320" height="240"></canvas><div id="over">در حال گرفتن تصویر…</div></div>
<div id="info"></div>
<div class="row"><button id="mask" class="on">خانه‌های متحرک</button><button id="mir">آینه‌ای</button><button id="pause">توقف</button></div>
<p>تصویر دوربین ربات (۳۲۰×۲۴۰، سیاه‌وسفید؛ خودش با نسخه‌ی کوچک‌ترِ همین کار می‌کند). قرمز: جاهایی که حرکت دیده.
حلقه: جایی که فکر می‌کند شما هستید (سبز: از روی صورت، آبی: از روی حرکت). فقط وقتی این صفحه باز است ساخته می‌شود.
وقتی ربات خوابیده، دوربینش خاموش است.</p>
</main>
<script>
const $=s=>document.querySelector(s),cv=$('#c'),cx=cv.getContext('2d');
let showMask=true,mirror=false,paused=false,frames=0,fpsAt=performance.now(),fps=0,seq=0,busy=false;
$('#mask').onclick=()=>{showMask=!showMask;$('#mask').classList.toggle('on',showMask)};
$('#mir').onclick=()=>{mirror=!mirror;$('#mir').classList.toggle('on',mirror);cv.style.transform=mirror?'scaleX(-1)':''};
$('#pause').onclick=()=>{paused=!paused;$('#pause').classList.toggle('on',paused);$('#pause').textContent=paused?'ادامه':'توقف';if(!paused)loop()};
function over(t){const o=$('#over');o.style.display=t?'flex':'none';if(t)o.textContent=t}
async function draw(b){const v=new Uint8Array(b),H=16,M=40*30;
 if(v[0]!==73||v[1]!==86||v[2]!==89||v[3]!==50){over('پاسخ نامعتبر');return}
 seq=new DataView(b).getUint32(12,true);
 const f=v[4],tx=new Int8Array(b,5,1)[0]/127,ty=new Int8Array(b,6,1)[0]/127,bl=v[7],ch=v[8]/255,pk=v[9],rot=v[10];
 const bmp=await createImageBitmap(new Blob([v.subarray(H+M)],{type:'image/jpeg'}));
 cx.drawImage(bmp,0,0,320,240);if(bmp.close)bmp.close();
 if(showMask){cx.fillStyle='rgba(255,60,60,.38)';for(let y=0;y<30;y++)for(let x=0;x<40;x++)if(v[H+y*40+x])cx.fillRect(x*8,y*8,8,8)}
 if(f&1){const px=(tx+1)*160,py=(ty+1)*120;cx.strokeStyle=cx.fillStyle=(f&2)?'#6fd39a':'#7cc4ff';cx.lineWidth=2.5;
  cx.beginPath();cx.arc(px,py,16,0,7);cx.stroke();cx.beginPath();cx.arc(px,py,2.5,0,7);cx.fill()}
 frames++;const now=performance.now();if(now-fpsAt>1000){fps=frames*1000/(now-fpsAt);frames=0;fpsAt=now}
 const flags=[(f&4)?'camera moving':'',(f&8)?'ignored':'',(f&16)?'light changed':'',['','covered','hiding'][pk]||'',
  rot?('turned '+(rot==1?'90':'-90')):''].filter(Boolean).join(', ');
 $('#info').textContent='moving: '+(ch*100).toFixed(1)+'%  blobs: '+bl+'  person: '+((f&1)?(tx.toFixed(2)+', '+ty.toFixed(2)):'-')+
  '  '+fps.toFixed(1)+' fps  '+(b.byteLength/1024).toFixed(1)+' KB'+(flags?'\n'+flags:'');over('')}
async function loop(){if(paused||busy)return;busy=true;let wait=0;
 try{const r=await fetch('/cam.bin?after='+seq,{cache:'no-store'});
  if(r.status===200)await draw(await r.arrayBuffer());else if(r.status!==204){over(await r.text());wait=700}}
 catch(e){over('ربات در دسترس نیست');wait=1000}
 busy=false;if(document.hidden)wait=1000;setTimeout(loop,wait)}
document.addEventListener('visibilitychange',()=>{if(!document.hidden)loop()});
loop();
</script></body></html>)HTML";

}  // namespace net
}  // namespace app
