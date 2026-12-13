#pragma once
#include <string>

namespace Core11::Cast {
inline std::string remotePage() {
    std::string page=R"HTML(<!doctype html>
<html lang="zh-CN"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>WoPlay · 远程功能</title><style>
*{box-sizing:border-box}body{margin:0;background:#101116;color:#f5f5f7;font:16px -apple-system,BlinkMacSystemFont,"Segoe UI",sans-serif}
main{width:min(94vw,960px);margin:4vh auto}.stage{padding:12px;display:flex;flex-direction:column;align-items:center}
header{display:flex;align-items:center;justify-content:space-between;gap:12px;width:100%;flex-wrap:wrap}
h1{font-size:clamp(20px,4vw,28px);margin:0;letter-spacing:-.03em}.controls{display:flex;gap:8px;flex-wrap:wrap;align-items:center}
button{border:0;border-radius:100px;padding:9px 14px;background:#30313a;color:white;font:inherit;cursor:pointer}
button[aria-pressed="true"],#join{background:#0071e3}button:disabled{opacity:.55}
#screen-menu{display:flex;gap:4px}.viewport{position:relative;flex:none;overflow:hidden;background:#050506;border-radius:16px;
 --ratio:1.333333;aspect-ratio:var(--ratio);width:min(100%,calc((100dvh - 155px)*var(--ratio)));margin:16px auto 0}
video{display:block;position:absolute;inset:0;width:100%;height:200%;object-fit:fill;image-rendering:pixelated}
.viewport[data-screen="bottom"] video{top:-100%}.viewport[data-screen="both"]{--ratio:.6666667}.viewport[data-screen="both"] video{height:100%}
.stage:fullscreen,.stage.theater{background:#101116;justify-content:center;width:100%;height:100%;padding:14px}
.stage.theater{position:fixed;inset:0;z-index:10}.stage:fullscreen .viewport,.stage.theater .viewport{width:min(100%,calc((100dvh - 140px)*var(--ratio)))}
p{color:#c3c5cf;margin:14px 0;width:100%}[hidden]{display:none!important}
</style><body ><main><section class="stage">
<header><h1 id="title">WoPlay 远程画面</h1><div class="controls">
<div id="screen-menu" aria-label="显示屏幕"><button type="button" data-screen="top" aria-pressed="true">上屏</button><button type="button" data-screen="bottom" aria-pressed="false">下屏</button><button type="button" data-screen="both" aria-pressed="false">双屏</button></div>
<button id="full" type="button">全屏</button><button id="join" type="button">连接</button></div></header>
<div class="viewport" data-screen="top"><video autoplay muted playsinline></video></div>
<p id="status" role="status">准备连接</p></section></main>
<script>
const screen=document.querySelector('video'), viewport=document.querySelector('.viewport');
const stage=document.querySelector('.stage'), statusLine=document.querySelector('#status'), join=document.querySelector('#join'), full=document.querySelector('#full');
const choices=[...document.querySelectorAll('#screen-menu button')];
let peer, viewerId, chosen='top';
const labels={top:'上屏',bottom:'下屏',both:'双屏'};
function showScreen(next){
  chosen=next;viewport.dataset.screen=next;
  choices.forEach(button=>button.setAttribute('aria-pressed',String(button.dataset.screen===next)));
  if(!screen.paused)statusLine.textContent='正在接收'+labels[next];
}
choices.forEach(button=>button.onclick=()=>showScreen(button.dataset.screen));
function fullLabel(){full.textContent=document.fullscreenElement||stage.classList.contains('theater')?'退出全屏':'全屏';}
document.addEventListener('fullscreenchange',fullLabel);
document.addEventListener('keydown',event=>{if(event.key==='Escape'){stage.classList.remove('theater');fullLabel();}});
full.onclick=async()=>{
  if(document.fullscreenElement){await document.exitFullscreen();return;}
  if(stage.classList.contains('theater'))stage.classList.remove('theater');
  else try{if(!stage.requestFullscreen)throw Error();await stage.requestFullscreen();}catch{stage.classList.add('theater');}
  fullLabel();
};
async function request(path,options={}){
  const result=await fetch(location.pathname+path,{method:'POST',...options,headers:{'X-WoPlay-Viewer':viewerId,...options.headers}});
  if(!result.ok)throw Error(result.status===409?'已有设备连接，请断开后重试':'连接失败，请确认远程模式仍开启');
  return result.text();
}
function disconnect(message){
  const old=peer;peer=null;old?.close();
  screen.srcObject=null;join.disabled=false;join.textContent='连接';statusLine.textContent=message;
}
function leave(message){if(peer)request('/leave',{keepalive:true}).catch(()=>{});disconnect(message);}
async function connect(){
  join.disabled=true;statusLine.textContent='正在连接…';
  try{
    const current=peer=new RTCPeerConnection({iceServers:[]});
    viewerId=Array.from(crypto.getRandomValues(new Uint8Array(12)),x=>x.toString(16).padStart(2,'0')).join('');
    current.ontrack=({track})=>{screen.srcObject=new MediaStream([track]);screen.play().catch(()=>{});};
    current.onconnectionstatechange=()=>{
      if(current!==peer)return;
      if(current.connectionState==='connected'){
        if(screen.paused)statusLine.textContent='已连接，等待游戏画面…';
        join.textContent='断开';join.disabled=false;
      }
      if(['failed','disconnected','closed'].includes(current.connectionState))leave('连接已断开');
    };
    screen.onplaying=()=>{statusLine.textContent='正在接收'+labels[chosen];};
    await current.setRemoteDescription({type:'offer',sdp:await request('/offer')});
    await current.setLocalDescription(await current.createAnswer());
    await new Promise(resolve=>{
      if(current.iceGatheringState==='complete')return resolve();
      current.addEventListener('icegatheringstatechange',()=>{if(current.iceGatheringState==='complete')resolve();});
      setTimeout(resolve,1800);
    });
    await request('/answer',{headers:{'X-WoPlay-SDP':encodeURIComponent(current.localDescription.sdp)}});
    setTimeout(()=>{if(current===peer&&current.connectionState!=='connected')leave('连接超时，请重试');},10000);
  }catch(error){leave(error.name==='NotAllowedError'?'麦克风权限未开启':error.message);}
}
join.onclick=()=>peer?leave('已断开'):connect();
addEventListener('pagehide',()=>leave('已断开'));
</script></body></html>)HTML";
#ifdef WOPLAY_CAST_3DS
    // The 320px lower screen is centered in a 400px stream.
    page.insert(page.find("</style>"),R"CSS(
.viewport{--ratio:1.666667}
.viewport[data-screen="both"]{--ratio:.833333}
.viewport[data-screen="bottom"]{--ratio:1.333333}
.viewport[data-screen="bottom"] video{width:125%;left:-12.5%}
)CSS");
#endif
    return page;
}
}
