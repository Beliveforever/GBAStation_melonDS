#pragma once
#include <string>

namespace Core11::Cast {
inline std::string microphonePage(const std::string& fingerprint) {
    std::string html=R"HTML(<!doctype html>
<html lang="zh-CN">
<head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<meta name="color-scheme" content="light"><title>WoPlay · 远程麦克风</title>
<style>
*{box-sizing:border-box}
:root{color:#1d1d1f;background:#f5f5f7;font:16px -apple-system,BlinkMacSystemFont,"Segoe UI",sans-serif}
body{margin:0}main{width:min(100% - 32px,620px);margin:44px auto}
h1{font-size:clamp(30px,7vw,46px);letter-spacing:-.055em;margin:6px 0 10px}
h2{font-size:22px;letter-spacing:-.025em;margin:0}p{line-height:1.55;margin:0;color:#51515a}
.brand{font-weight:700;color:#005fbe}
section{background:#fff;border:1px solid #e5e5ea;border-radius:26px;padding:clamp(16px,5vw,28px);margin:22px 0;box-shadow:0 8px 26px #19193208}
.bar{display:flex;align-items:center;justify-content:space-between;gap:10px;flex-wrap:wrap}
button{font:inherit;font-weight:600;cursor:pointer;color:#005fbe;background:#edf4ff;border:0;border-radius:99px;padding:10px 15px;min-height:44px}
button:focus-visible{outline:3px solid #0074de;outline-offset:2px}button:disabled{opacity:.45;cursor:default}
#start{background:#0066cc;color:#fff}#stop{background:#ffeceb;color:#a51b17}
#status{overflow-wrap:anywhere;min-height:25px}
.level{display:flex;gap:5px;align-items:center;height:70px;margin:16px 0 5px}
.level i{flex:1;background:#e9eef5;border-radius:10px;height:var(--height);transition:background .1s}
.level i.on{background:#0071e3}.level i.on:nth-last-child(-n+4){background:#007959}
.meter-label{font-size:14px;color:#5f5f68;font-variant-numeric:tabular-nums}
.actions{display:flex;gap:8px;flex-wrap:wrap;margin-top:18px}.help{font-size:14px;margin-top:16px}
ol{list-style:none;padding:0;margin:10px 0 0}
li{display:flex;align-items:center;justify-content:space-between;gap:12px;border-top:1px solid #e7e7ed;padding:12px 0}
li small{display:block;color:#5f5f68;margin-top:4px}li strong{overflow-wrap:anywhere}
.clip-actions{display:flex;gap:7px;flex-wrap:wrap;justify-content:flex-end;flex-shrink:0}
.clip-actions button{font-size:14px;padding:8px 12px}
#empty{margin:12px 0 0}#history-note{font-size:14px;margin-top:12px}
[hidden]{display:none!important}@media(max-width:430px){main{margin:25px auto}li{align-items:flex-start}.clip-actions{max-width:155px}}
@media(prefers-reduced-motion:reduce){.level i{transition:none}}
#setup h2{margin-bottom:10px}#setup p,details{font-size:15px}
#setup .digest{padding:12px;background:#f5f5f7;border-radius:14px;margin:14px 0}
.digest small{color:#575760}.digest code{display:block;font:14px/1.55 ui-monospace,monospace;overflow-wrap:anywhere}
#download{display:block;text-align:center;background:#0066cc;color:#fff;text-decoration:none;font-weight:600;padding:13px;border-radius:24px}
summary{font-weight:600;cursor:pointer;padding:14px 0;color:#005fbe}details{border-bottom:1px solid #eee}details p{padding-bottom:14px}
#setup .next{margin-top:15px;color:#303039}#status{font-size:15px}
</style></head>
<body><main>
<header><span class="brand">WoPlay</span><h1>远程麦克风</h1><p>将语音发送到游戏的麦克风。</p></header>
<section id="setup" hidden>
<h2>首次设置</h2>
<p>在可信 Wi-Fi 下下载证书。安装前，请将证书详情中的 SHA-256 指纹与游戏菜单逐位核对。不一致或无法核对时，请勿信任。</p>
<div class="digest"><small>本机证书 · SHA-256</small><code id="fingerprint"></code></div>
<a id="download" href="#">下载 WoPlay 证书</a>
<details><summary>iPhone 安装步骤</summary><p>用 Safari 下载，在「设置 → 通用 → VPN 与设备管理」中查看并安装描述文件。再到「通用 → 关于本机 → 证书信任设置」，只开启刚核对过的 WoPlay Mic 证书。</p></details>
<details><summary>安卓手机安装步骤</summary><p>在系统设置中搜索「安装证书」，选「CA 证书」并打开下载的 .crt 文件。不同品牌的入口可能略有差异。</p></details>
<p class="next">完成后，在游戏菜单切到「实时说话」，重新扫码并允许麦克风。若出现证书警告，请停止连接。</p>
<p class="help">信任会影响整部手机。游戏设备的 IP 改变或证书过期后需重新设置，请移除不用的旧证书。仅发送录音可跳过安装。</p>
</section>
<section aria-labelledby="live-title">
<div class="bar"><h2 id="live-title">语音输入</h2><p id="status" role="status">等待发送</p></div>
<div class="level" id="level" role="meter" aria-label="输入音量" aria-valuemin="0" aria-valuemax="100" aria-valuenow="0"></div>
<div class="bar meter-label"><span id="volume">静音</span><time id="elapsed">0:00 / 0:30</time></div>
<div class="actions"><button id="start">开始说话</button><button id="stop" disabled>停止</button><button id="disconnect" hidden>断开连接</button></div>
<p id="live-help" class="help">说话时会实时发送。停止后，录音会保存在此浏览器的历史中。</p>
</section>
<section aria-labelledby="history-title">
<div class="bar"><h2 id="history-title">历史语音</h2><button id="import">导入语音</button></div>
<input id="file" type="file" accept="audio/*,.ogg,.opus,.m4a,.webm" hidden>
<p id="empty">暂无语音。开始说话或导入一段录音。</p>
<ol id="history"></ol><p id="history-note">此浏览器保留最近 12 段，每段最多 30 秒。</p>
</section>
</main><script>
'use strict';
const $=id=>document.getElementById(id);
const maxSeconds=30, maxClips=12, maxBytes=8*1024*1024;
const fingerprint='@MIC_SHA256@';
const liveAvailable=!!(window.isSecureContext && navigator.mediaDevices?.getUserMedia);
if(fingerprint){
  $('setup').hidden=false;
  $('fingerprint').textContent=fingerprint.match(/.{4}/g).join(' ');
  $('download').href=location.pathname+'/WoPlay-Mic.crt';
  $('live-title').textContent='发送录音';
  $('start').hidden=true;
}
let clips=[], graph, connection, activity, importing=false;
const bars=Array.from({length:24},(_,i)=>{
  const bar=document.createElement('i');
  bar.style.setProperty('--height',Math.round(14+48*Math.sin(Math.PI*(i+1)/25))+'px');
  $('level').append(bar);
  return bar;
});
function time(seconds){return Math.floor(seconds/60)+':'+String(Math.floor(seconds%60)).padStart(2,'0');}
function status(text){$('status').textContent=text;}
function controls(){
  $('start').disabled=!!activity||!liveAvailable;
  $('stop').disabled=!activity;
  $('import').disabled=!!activity||importing;
  $('disconnect').hidden=!connection;
  document.querySelectorAll('[data-send]').forEach(button=>button.disabled=!!activity);
}
if(!liveAvailable){
  $('live-help').textContent=fingerprint?'可直接导入或重发下方的录音。':location.protocol==='https:'?
    '当前浏览器未开放麦克风，请使用系统浏览器并检查证书信任设置。':'实时服务未启动，仍可导入并发送录音。';
}else if(!window.MediaRecorder){
  $('live-help').textContent='可实时发送。此浏览器不支持保存录音历史。';
}
function meter(value,elapsed,duration){
  bars.forEach((bar,i)=>bar.classList.toggle('on',value>i/bars.length));
  const percent=Math.round(value*100);
  $('level').setAttribute('aria-valuenow',percent);
  $('volume').textContent=percent?'音量 '+percent+'%':'静音';
  $('elapsed').textContent=time(elapsed)+' / '+time(duration);
}
function audioGraph(){
  if(!graph){
    const Context=window.AudioContext||window.webkitAudioContext;
    if(!Context)throw Error('此浏览器不支持语音发送');
    const context=new Context();
    const analyser=context.createAnalyser();
    analyser.fftSize=512;
    const destination=context.createMediaStreamDestination();
    analyser.connect(destination);
    graph={context,analyser,destination};
  }
  return graph;
}
async function signal(session,path,headers={},keepalive=false){
  const result=await fetch(location.pathname+path,{
    method:'POST',headers:{'X-WoPlay-Viewer':session.id,...headers},
    keepalive,signal:keepalive?undefined:session.abort.signal
  });
  if(!result.ok)throw Error(result.status===409?'已有设备连接，请先断开':'无法连接，请确认游戏仍开启远程麦克风');
  return result.text();
}
function closeConnection(){
  const session=connection;
  if(session){
    connection=null;
    signal(session,'/leave',{},true).catch(()=>{});
    session.abort.abort();
    session.peer.close();
  }
  controls();
}
function assertActive(task){if(activity!==task)throw new DOMException('Stopped','AbortError');}
function waitFor(peer,event,ready,abort,timeout){
  if(ready())return Promise.resolve();
  return new Promise((resolve,reject)=>{
    const cleanup=()=>{clearTimeout(timer);peer.removeEventListener(event,changed);abort.removeEventListener('abort',cancel);};
    const cancel=()=>{cleanup();reject(new DOMException('Stopped','AbortError'));};
    const changed=()=>{if(ready()){cleanup();resolve();}};
    const timer=setTimeout(()=>{cleanup();reject(Error('连接超时，请重试'));},timeout);
    peer.addEventListener(event,changed);
    abort.addEventListener('abort',cancel,{once:true});
    if(abort.aborted)cancel();
  });
}
async function connect(task){
  if(connection?.peer.connectionState==='connected')return;
  closeConnection();
  const peer=new RTCPeerConnection({iceServers:[]});
  const id=Array.from(crypto.getRandomValues(new Uint8Array(12)),byte=>byte.toString(16).padStart(2,'0')).join('');
  const session=connection={id,peer,abort:new AbortController()};
  controls();
  const timeout=setTimeout(()=>session.abort.abort(),12000);
  try{
    await peer.setRemoteDescription({type:'offer',sdp:await signal(session,'/offer')});
    const audio=peer.getTransceivers().find(item=>item.receiver.track.kind==='audio');
    if(!audio)throw Error('请选择游戏里的远程麦克风模式');
    audio.direction='sendonly';
    await audio.sender.replaceTrack(audioGraph().destination.stream.getAudioTracks()[0]);
    await peer.setLocalDescription(await peer.createAnswer());
    await waitFor(peer,'icegatheringstatechange',()=>peer.iceGatheringState==='complete',session.abort.signal,2500);
    await signal(session,'/answer',{'X-WoPlay-SDP':encodeURIComponent(peer.localDescription.sdp)});
    await waitFor(peer,'connectionstatechange',()=>peer.connectionState==='connected',session.abort.signal,8000);
    assertActive(task);
    peer.onconnectionstatechange=()=>{
      if(connection===session&&['failed','closed','disconnected'].includes(peer.connectionState)){
        stop('连接已断开');
        closeConnection();
      }
    };
  }catch(error){
    if(connection===session)closeConnection();
    if(error.name==='AbortError'&&activity===task)throw Error('连接超时，请重试');
    throw error;
  }finally{clearTimeout(timeout);}
}
function stop(message='已停止发送'){
  const current=activity;
  if(!current){status(message);return;}
  activity=null;
  clearTimeout(current.timer);
  cancelAnimationFrame(current.animation);
  if(current.recorder?.state==='recording')current.recorder.stop();
  current.source?.disconnect();
  if(current.playing)current.source.stop();
  current.stream?.getTracks().forEach(track=>track.stop());
  if(connection?.peer.connectionState!=='connected')closeConnection();
  meter(0,0,maxSeconds);
  status(message);
  controls();
}
function animate(task,duration){
  const data=new Float32Array(graph.analyser.fftSize);
  const update=()=>{
    if(activity!==task)return;
    graph.analyser.getFloatTimeDomainData(data);
    const rms=Math.sqrt(data.reduce((sum,value)=>sum+value*value,0)/data.length);
    const level=Math.min(1,Math.max(0,(20*Math.log10(rms)+55)/52));
    meter(level,Math.min(duration,graph.context.currentTime-task.started),duration);
    task.animation=requestAnimationFrame(update);
  };
  update();
}
let database;
function openHistory(){
  return database??=new Promise((resolve,reject)=>{
    const request=indexedDB.open('woplay-voice-history',1);
    request.onupgradeneeded=()=>request.result.createObjectStore('clips',{keyPath:'id'});
    request.onsuccess=()=>resolve(request.result);
    request.onerror=()=>reject(request.error);
  });
}
async function historyTransaction(mode,operation){
  const db=await openHistory();
  return new Promise((resolve,reject)=>{
    const tx=db.transaction('clips',mode);
    const request=operation(tx.objectStore('clips'));
    tx.oncomplete=()=>resolve(request?.result);
    tx.onabort=tx.onerror=()=>reject(tx.error);
  });
}
function historyError(){$('history-note').textContent='本次语音仍可重发。浏览器无法将历史保存到本机。';}
function renderHistory(){
  $('history').replaceChildren();
  $('empty').hidden=clips.length!==0;
  for(const clip of clips){
    const row=document.createElement('li');
    const info=document.createElement('div');
    const title=document.createElement('strong');
    title.textContent=clip.label;
    const details=document.createElement('small');
    details.textContent=new Date(clip.created).toLocaleString()+' · '+time(clip.length);
    info.append(title,details);
    const buttons=document.createElement('div');buttons.className='clip-actions';
    const send=document.createElement('button');send.textContent='发送';send.dataset.send='';
    send.setAttribute('aria-label','发送 '+clip.label);send.onclick=()=>replay(clip);
    const remove=document.createElement('button');remove.textContent='删除';
    remove.setAttribute('aria-label','删除 '+clip.label);
    remove.onclick=async()=>{
      clips=clips.filter(item=>item.id!==clip.id);
      renderHistory();
      try{await historyTransaction('readwrite',store=>store.delete(clip.id));}catch{historyError();}
    };
    buttons.append(send,remove);row.append(info,buttons);$('history').append(row);
  }
  controls();
}
async function saveClip(blob,length,label){
  if(!blob.size)return;
  const created=Date.now();
  const id=created+'-'+crypto.getRandomValues(new Uint32Array(1))[0];
  const clip={id,created,blob,length,label};
  const discarded=clips.slice(maxClips-1);
  clips=[clip,...clips.slice(0,maxClips-1)];
  renderHistory();
  try{await historyTransaction('readwrite',store=>{
    for(const old of discarded)store.delete(old.id);
    return store.put(clip);
  });}catch{historyError();}
}
function fail(task,error){
  if(activity!==task)return;
  stop(error.name==='NotAllowedError'?'请允许浏览器使用麦克风':error.message||'语音操作失败');
}
async function startLive(){
  if(activity||!liveAvailable)return;
  const task=activity={};controls();status('等待麦克风授权…');
  try{
    const {context,analyser}=audioGraph();
    await context.resume();
    const stream=await navigator.mediaDevices.getUserMedia({audio:{channelCount:1,echoCancellation:false},video:false});
    if(activity!==task){stream.getTracks().forEach(track=>track.stop());return;}
    task.stream=stream;
    const input=context.createMediaStreamSource(stream);
    task.source=input;
    stream.getAudioTracks()[0].onended=()=>{if(activity===task)stop('麦克风已关闭');};
    status('正在连接…');
    await connect(task);assertActive(task);
    input.connect(analyser);
    task.started=context.currentTime;
    task.recordedAt=performance.now()/1000;
    try{
      const recorder=task.recorder=new MediaRecorder(stream);
      const parts=[];
      recorder.ondataavailable=event=>{if(event.data.size)parts.push(event.data);};
      recorder.onstop=()=>{
        const duration=Math.min(maxSeconds,performance.now()/1000-task.recordedAt);
        saveClip(new Blob(parts,{type:recorder.mimeType}),duration,'麦克风录音');
      };
      recorder.onerror=()=>{$('live-help').textContent='本次语音无法保存到历史。';};
      recorder.start();
    }catch{$('live-help').textContent='本次语音仅实时发送，不保存录音。';}
    task.timer=setTimeout(()=>stop('已达 30 秒，停止发送'),maxSeconds*1000);
    status('正在发送麦克风');
    animate(task,maxSeconds);
  }catch(error){fail(task,error);}
}
async function replay(clip){
  if(activity)return;
  const task=activity={};controls();status('正在准备语音…');
  try{
    const {context,analyser}=audioGraph();
    await context.resume();
    const buffer=await context.decodeAudioData(await clip.blob.arrayBuffer());
    assertActive(task);
    status('正在连接…');
    await connect(task);assertActive(task);
    const source=task.source=context.createBufferSource();
    source.buffer=buffer;
    source.connect(analyser);
    source.onended=()=>{task.playing=false;if(activity===task)stop('语音发送完成');};
    task.started=context.currentTime;
    source.start(0,0,Math.min(buffer.duration,maxSeconds));
    task.playing=true;
    status('正在发送历史语音');
    animate(task,Math.min(buffer.duration,maxSeconds));
  }catch(error){fail(task,error);}
}
$('file').onchange=async()=>{
  const file=$('file').files[0];$('file').value='';
  if(!file||importing)return;
  if(file.size>maxBytes){status('请导入小于 8 MB 的语音');return;}
  importing=true;controls();
  try{
    const audio=await audioGraph().context.decodeAudioData(await file.arrayBuffer());
    if(audio.duration>maxSeconds){status('请导入 30 秒以内的语音');return;}
    await saveClip(file,audio.duration,file.name);
    status('已导入 · 点「发送」传给游戏');
  }catch{status('无法读取此音频，请选用常见音频格式');}
  finally{importing=false;controls();}
};
$('import').onclick=()=>$('file').click();
$('start').onclick=startLive;
$('stop').onclick=()=>stop();
$('disconnect').onclick=()=>{stop('已断开连接');closeConnection();};
addEventListener('pagehide',()=>{stop();closeConnection();});
historyTransaction('readonly',store=>store.getAll()).then(saved=>{
  const active=new Set(clips.map(clip=>clip.id));
  clips=[...clips,...saved.filter(clip=>!active.has(clip.id))].sort((a,b)=>b.created-a.created).slice(0,maxClips);
  renderHistory();
}).catch(historyError);
controls();
</script></body></html>)HTML";
    const std::string marker="@MIC_SHA256@";
    html.replace(html.find(marker),marker.size(),fingerprint);
    return html;
}
}
