'use strict';
const $ = id => document.getElementById(id);
const each = (selector, fn) => document.querySelectorAll(selector).forEach(fn);
const icons = {
  activity:'<path d="M2 12h5l3-9 4 18 3-9h5"/>',
  folder:'<path d="M3 7v-1.5A1.5 1.5 0 0 1 4.5 4H10l2 2h7.5A1.5 1.5 0 0 1 21 7.5v11a1.5 1.5 0 0 1-1.5 1.5h-15A1.5 1.5 0 0 1 3 18.5ZM3 9h18"/>',
  cpu:'<rect x="5" y="5" width="14" height="14" rx="2"/><path d="M9 2v3m6-3v3M9 19v3m6-3v3M2 9h3m-3 6h3m14-6h3m-3 6h3M9 9h6v6H9z"/>',
  info:'<circle cx="12" cy="12" r="9"/><path d="M12 11v5m0-9v.5"/>',
  waves:'<path d="M2 10v4m4-8v12m4-15v18m4-12v6m4-9v12m4-8v4"/>',
  down:'<path d="m6 9 6 6 6-6"/>',
  pause:'<path fill="currentColor" stroke="none" d="M5.5 4h4v16h-4zm9 0h4v16h-4z"/>',
  record:'<circle cx="12" cy="12" r="9.2"/><circle cx="12" cy="12" r="4.5" stroke="none" fill="currentColor"/>',
  expand:'<path d="M4 9V4h5m6 0h5v5m0 6v5h-5m-6 0H4v-5"/>',
  bolt:'<path d="M14 2 4 14h7l-1 8 10-12h-7z"/>',
  clock:'<circle cx="12" cy="12" r="9"/><path d="M12 7v5l3 2"/>',
  signal:'<path stroke-width="2.4" d="M4 19v-3m5 3v-7m5 7V8m5 11V4"/>',
  arrow:'<path d="M3 12h18m-7-7 7 7-7 7"/>',
  play:'<path d="m7 4 13 8-13 8z" fill="currentColor"/>',
  download:'<path d="M12 3v12m-5-5 5 5 5-5M4 15v5h16v-5"/>',
  trash:'<path d="M3 6h18M9 3h6M6 6l1 15h10l1-15m-8 4v7m4-7v7"/>',
  close:'<path d="m5 5 14 14M5 19 19 5"/>'
};
function icon(node,name) {
  node.innerHTML = '<svg aria-hidden="true" viewBox="0 0 24 24">'+icons[name]+'</svg>';
}
each('[data-icon]', node=>icon(node,node.dataset.icon));
const names = ['Sense microphone','PCM input','Forest chorus','1 kHz tone','Frequency sweep','Motor & impact'];
const rate = 16000, hop = 512, bins = 512, width = 375, bytesPerFrame = 656;
const cutoff = 100; // spectral byte zero = -100 dBFS
const clamp = (n,lo=0,hi=1)=>Math.min(hi,Math.max(lo,n));
const signed = n => n.toFixed(1).replace('-', '−');
const hz = n=>Math.round(n).toLocaleString('en-US');
const clock = n=>[Math.floor(n/3600),Math.floor(n/60)%60,n%60].map(x=>(''+x).padStart(2,'0')).join(':');
const small = ()=>window.innerWidth < 611;
let statusData, connected=false, paused=false, clipsPage=false, generation=0;
let after=0, latest, trace, peakTrace, rms=-100, peak=-100, overload=0;
let historyColumns=[], pointer=null, drawing=false;
const sheet = document.createElement('canvas');
sheet.width=width;
sheet.height=bins;
const paint = sheet.getContext('2d',{alpha:false});
const colorStops = ['100e2e','292077','7322bb','c43496','fc6456','ffb234','fff4ad']
  .map(x=>x.match(/../g).map(c=>parseInt(c,16)));
const colors = Array.from({length:101},(_,i)=>{
  const pos=clamp((i-10)/80)*(colorStops.length-1), a=Math.floor(pos), b=Math.ceil(pos);
  return colorStops[a].map((v,j)=>Math.round(v+(colorStops[b][j]-v)*(pos-a)));
});
function resetGraph() {
  generation++;
  after=0; latest=trace=peakTrace=undefined;
  rms=peak=-100; overload=0;
  historyColumns=[];
  paint.fillStyle='#100e2e';
  paint.fillRect(0,0,width,bins);
  render();
}
function frames(data) {
  if(data.byteLength<12) throw Error('Missing frame header');
  const [first,n,newest]=new Uint32Array(data,0,3);
  if(data.byteLength!==12+bytesPerFrame*n || n>width) throw Error('Invalid frame count');
  if(!n) return false;
  if(first !== (after+1)>>>0 && latest) resetGraph();
  const columns=paint.createImageData(n,bins);
  for(let i=0;i<n;i++) {
    const offset=12+i*bytesPerFrame;
    const [level,top,freq] = new Float32Array(data,offset,3);
    const spectrum = new Uint8Array(data,offset+16,bins);
    const scope = new Int8Array(data,offset+16+bins,128);
    if(new Uint32Array(data,offset+12,1)[0]) overload=24;
    else overload=Math.max(0,overload-1);
    if(!latest) rms=level;
    rms = rms*.74+level*.26;
    peak = Math.max(top,peak-.72);
    latest = {freq,scope};
    // Keep a compact copy rather than retaining a whole HTTP batch per column.
    historyColumns.push(spectrum.slice());
    if (historyColumns.length>width) historyColumns.shift();
    if (!trace) trace=Float32Array.from(spectrum);
    if ($('hold').checked && !peakTrace) peakTrace=trace.slice();
    for(let k=0;k<bins;k++) {
      const v=spectrum[k];
      const index=((bins-1-k)*n+i)*4;
      const rgb=colors[v];
      columns.data[index]=rgb[0];
      columns.data[index+1]=rgb[1];
      columns.data[index+2]=rgb[2];
      columns.data[index+3]=255;
      trace[k]=Math.max(v,trace[k]*.77+v*.23);
      if(peakTrace) peakTrace[k]=Math.max(peakTrace[k],v);
    }
  }
  paint.drawImage(sheet,n,0,width-n,bins,0,0,width-n,bins);
  paint.putImageData(columns,width-n,0);
  after=(first+n-1)>>>0;
  render();
  return after!==newest;
}

function canvas2d(el) {
  const dpr=Math.min(2,window.devicePixelRatio||1);
  const w=el.clientWidth,h=el.clientHeight;
  if(!w||!h) return;
  if(el.width!==Math.round(w*dpr)||el.height!==Math.round(h*dpr)) {
    el.width=Math.round(w*dpr); el.height=Math.round(h*dpr);
  }
  const ctx=el.getContext('2d');
  ctx.setTransform(dpr,0,0,dpr,0,0);
  ctx.clearRect(0,0,w,h);
  return {ctx,w,h};
}

function graph(el, waterfall) {
  const target=canvas2d(el);
  if(!target) return;
  const {ctx:c,w,h}=target;
  const left=small()?38:49, top=8, right=w-(waterfall?3:(small()?15:17)), bottom=h-25;
  const W=right-left,H=bottom-top;
  if(W<=0||H<=0)return;
  const span=Number($('span').value), columns=Math.round(span*rate/hop);
  const timeSteps = W<440?3:6;
  const countX=waterfall?timeSteps:(W<500?4:8);
  const countY=waterfall?(H<300?4:8):5;
  c.font=(small()?'10':'11')+'px Inter, sans-serif';
  c.textBaseline='middle';
  c.lineWidth=1;
  c.fillStyle='#9699a6';
  if(waterfall) {
    c.save();
    c.beginPath(); c.roundRect(left,top,W,H,5); c.clip();
    c.drawImage(sheet,width-columns,0,columns,bins,left,top,W,H);
    c.restore();
  }
  c.strokeStyle=waterfall?'rgba(255,255,255,.10)':'#2a2c34';
  c.beginPath();
  c.textAlign='right';
  for(let i=0;i<=countY;i++) {
    const y=top+H*i/countY;
    let label=waterfall?(8-8*i/countY)+(i===countY?' Hz':' kHz'):(i?'−'+(i*20):'0 dB');
    c.fillText(label,left-(small()?7:11),y);
    if(!waterfall || i && i<countY) {
      c.moveTo(left,Math.floor(y)+.5);c.lineTo(right,Math.floor(y)+.5);
    }
  }
  for(let i=0;i<=countX;i++) {
    const x=left+W*i/countX;
    const v=i/countX;
    c.textAlign=waterfall&&!i?'left':waterfall&&i===countX?'right':'center';
    const label=waterfall?(i===countX?(paused?'0 s':'Now'):'−'+Number((span*(1-v)).toFixed(1))+' s'):
      (i===0?'0 Hz':(8*v)+' kHz');
    c.fillText(label,x,h-6);
    if(!waterfall || i && i<countX) {
      c.moveTo(Math.floor(x)+.5,top); c.lineTo(Math.floor(x)+.5,bottom);
    }
  }
  c.stroke();
  if(!waterfall && trace) {
    const line=(values,held)=>{
      c.beginPath();
      let max=1;
      for(let i=0;i<bins;i++) {
        const x=left+W*i/bins, y=bottom-values[i]*H/100;
        if(i && values[i]>values[max]) max=i;
        if(!i)c.moveTo(x,y);else c.lineTo(x,y);
      }
      c.lineJoin='round';
      c.strokeStyle=held?'#bb9f6d':'#ffd34e'; c.lineWidth=held?1:1.55;
      c.stroke();
      if(held) return;
      c.lineTo(right,bottom);c.lineTo(left,bottom);c.closePath();
      const g=c.createLinearGradient(0,top,0,bottom);
      g.addColorStop(0,'#ffcf427a');g.addColorStop(1,'#ffba3704');
      c.fillStyle=g;c.fill();
      if(values[max]>18) {
        const x=left+W*max/bins,y=bottom-values[max]*H/100;
        c.beginPath();c.arc(x,y,6.5,0,Math.PI*2);c.fillStyle='#ffda5138';c.fill();
        c.beginPath();c.arc(x,y,3,0,Math.PI*2);c.fillStyle='#ffe280';c.fill();
      }
    };
    if(peakTrace) line(peakTrace,true);
    line(trace,false);
  }
  const tip=el.nextElementSibling;
  tip.hidden=true;
  if(!pointer||pointer.el!==el||!latest) return;
  const x=pointer.x, y=pointer.y, frac=(x-left)/W;
  if(frac<0||frac>1||y<top||y>bottom) return;
  const k=clamp(Math.round(bins*(waterfall?1-(y-top)/H:frac)),0,bins-1);
  const back=Math.round((columns-1)*(1-frac));
  const values=waterfall?historyColumns[historyColumns.length-1-back]:trace;
  if(!values)return;
  const db=Math.round(values[k])-cutoff;
  c.strokeStyle='#ffffffe0';c.lineWidth=1;c.setLineDash([3,3]);
  c.beginPath();c.moveTo(x,top);c.lineTo(x,bottom);
  if(waterfall){c.moveTo(left,y);c.lineTo(right,y)}
  c.stroke();c.setLineDash([]);
  tip.hidden=false;
  tip.textContent=(waterfall?'−'+(back*hop/rate).toFixed(2)+' s  ·  ':'')+hz(k*rate/1024)+' Hz\n'+db+' dBFS';
  tip.style.left=clamp(x+12,0,w-tip.offsetWidth)+'px';
  tip.style.top=clamp(y-tip.offsetHeight-8,0,h-tip.offsetHeight)+'px';
}

function signal() {
  $('rms').textContent=latest?signed(rms):'—';
  $('peak').textContent=latest?signed(peak):'—';
  $('frequency').textContent=latest?.freq?hz(latest.freq):'—';
  $('clipping').hidden=!overload;
  document.querySelector('.meter div').style.left=clamp(1+rms/60)*100+'%';
  document.querySelector('.meter b').style.left=clamp(1+peak/60,0,.99)*100+'%';
  const target=canvas2d($('scope'));
  if(!target||!latest) return;
  const {ctx:c,w,h}=target;
  c.lineWidth=1.3;c.strokeStyle='#f6ca50';
  c.beginPath();
  for(let i=0;i<128;i++)c.lineTo(w*i/127,h*(.5-latest.scope[i]/270));
  c.stroke();
}

function render() {
  if(drawing)return;
  drawing=true;
  requestAnimationFrame(()=>{
    drawing=false;
    if(clipsPage) return;
    graph($('spectrogram'),true);
    graph($('spectrum'),false);
    signal();
  });
}
let toastTimer, writing=0, changes=0, editing=false, lastClip=0, lastFrame=0;
function toast(text, link=false) {
  clearTimeout(toastTimer);
  const t=$('toast');
  t.textContent=text;
  if(link&&!clipsPage) {
    const a=document.createElement('a');a.href='#clips';a.textContent='View clips';
    a.onclick=()=>t.hidden=true;
    t.append(a);
  }
  t.hidden=false;
  toastTimer=setTimeout(()=>t.hidden=true,3600);
}
function badge(){
  const b=$('state');
  b.className='badge'+(connected?(paused?' frozen':' live'):'');
  b.lastChild.textContent=connected?(paused?'Paused':'Live'):(statusData?'Offline':'Connecting');
  $('connection').hidden=!statusData||connected;
  $('connection').textContent='Connection lost. Reconnecting to the audio source…';
  if (connected && !paused && !clipsPage && lastFrame && Date.now()-lastFrame>3200) {
    b.className='badge'; b.lastChild.textContent='No signal';
    $('connection').hidden=false;
    $('connection').textContent='Waiting for audio. Check the microphone or PCM input.';
  }
}
function slider() {
  const n=Number($('threshold').value);
  $('thresholdValue').textContent='−'+(-n)+' dBFS';
  $('threshold').style.setProperty('--pos',(n+60)/57*100+'%');
  $('threshold').setAttribute('aria-valuetext',n+' dBFS');
}
function showStatus(s) {
  const changed=statusData && (s.source!==statusData.source || s.errors!==statusData.errors || s.seconds<statusData.seconds);
  if(changed) {resetGraph(); lastFrame=Date.now()}
  if(!statusData)lastFrame=Date.now();
  if(s.clips.length && s.clips[0].id>lastClip && statusData)
    toast(s.clips[0].auto?'Auto capture saved':'Six-second clip saved',true);
  if(statusData && s.seconds<statusData.seconds) clearLibrary();
  lastClip=s.clips[0]?.id||0;
  statusData=s;
  connected=true; badge();
  $('device').textContent=['XIAO ESP32S3 Sense','PCM stream'][s.source]||'Simulator';
  $('sourceWrap').hidden=s.source<2;
  if(s.source>=2)$('source').value=s.source;
  $('count').textContent=s.clips.length;
  $('count').classList.toggle('hasClips',s.clips.length>0);
  $('capacity').textContent=s.clips.length+' / 8';
  $('elapsed').textContent=clock(s.seconds);
  $('arm').checked=s.armed;
  $('autoSet').disabled=!!s.pending||s.buffered<48128;
  if(!editing){$('threshold').value=s.threshold;slider()}
  $('triggerHint').textContent=s.pending?'Recording the two seconds after the trigger…':
    s.waiting?'Waiting for half a second of quiet before rearming.':
    s.armed && s.buffered<64000?'Filling four seconds of pre-trigger audio…':
    s.armed?'Armed. A peak above the threshold will save a six-second clip.':
    'Save a clip when the signal peak crosses the threshold.';
  each('.save',b=>{
    b.disabled=s.buffered<96000;
    b.lastElementChild.textContent=b.disabled?'Ready in '+Math.ceil(6-s.buffered/rate)+' s':paused&&!clipsPage?'Save live clip':'Save clip';
  });
  $('description').textContent=[
    'The XIAO hosts this dashboard on its own Wi-Fi network. Tap BOOT to save a clip. Hold for 1.2 seconds and release to toggle auto capture.',
    'The Linux analyzer reads a live 16 kHz mono PCM stream. Saved audio stays in memory until the process exits.'
  ][s.source]||'The C++ simulator sends synthetic audio through the same analyzer and recorder as the XIAO ESP32S3 Sense. It never uses your microphone.';
  $('input').textContent=names[s.source];
  $('fill').textContent=(s.buffered/rate).toFixed(1)+' / 6 s';
  $('errors').textContent=s.errors;
  if(clipsPage)library();
}
async function request(path,opts={}) {
  const abort = new AbortController();
  const timer=setTimeout(()=>abort.abort(),7000);
  try {
    const r=await fetch('./api/'+path,{cache:'no-store',signal:abort.signal,...opts});
    if(!r.ok)throw Error((await r.text()).slice(0,100)||'Request failed');
    return path.startsWith('frames')||path.startsWith('clip?')?await r.arrayBuffer():await r.json();
  } finally {clearTimeout(timer)}
}
let queue=Promise.resolve();
function command(body) {
  changes++;
  writing++;
  queue=queue.then(async()=>{
    try {
      showStatus(await request('control',{method:'POST',headers:{'X-Wavefield':'1'},body}));
      if(body==='auto-set')toast('Threshold set to '+statusData.threshold+' dBFS using the last 3 seconds');
    }
    catch(e){toast(e.message);if(statusData)showStatus(statusData)}
    finally {writing--;changes++}
  });
  return queue;
}
async function pollStatus() {
  const old=changes;
  try {
    if(!writing) {
      const s=await request('status');
      if(old===changes)showStatus(s);
    }
  } catch {
    connected=false;badge();
    $('connection').hidden=false;
  }
  setTimeout(pollStatus,900);
}
async function pollFrames(){
  let delay=92;
  if(paused||clipsPage||document.hidden||!statusData) delay=180;
  else {
    const token=generation;
    try {
      const data=await request('frames?after='+after);
      if(token===generation&&!paused&&!clipsPage){
        if(data.byteLength>12)lastFrame=Date.now();
        if(frames(data))delay=0;
      }
    } catch {delay=650}
  }
  setTimeout(pollFrames,delay);
}

const clips=new Map();
let playing=null, removeId, loading=false;
function stopClip(item) {
  if(!item?.audio)return;
  item.audio.pause();
  item.audio.currentTime=0;
  if(playing===item)playing=null;
  updateProgress(item);
}
function discard(item) {
  stopClip(item);
  if(item.url) URL.revokeObjectURL(item.url);
  item.row.remove();
  clips.delete(item.id);
}
function clearLibrary(){for(const item of clips.values())discard(item)}
function download(item) {
  const link=document.createElement('a');
  link.href=item.url;
  link.download='wavefield-'+item.id+'.wav';
  link.click();
}
function drawClip(item){
  const target=canvas2d(item.row.querySelector('canvas'));
  if(!target||!item.samples) return;
  const {ctx:c,w,h}=target, data=item.samples;
  const count=Math.ceil(w/3), step=data.length/count;
  if(!item.levels||item.levels.length!==count) {
    item.levels=new Float32Array(count);
    let high=1;
    for(let i=0;i<data.length;i++) {
      const index=Math.min(count-1,Math.floor(i/step));
      item.levels[index]=Math.max(item.levels[index],Math.abs(data[i]));
      high=Math.max(high,item.levels[index]);
    }
    for(let i=0;i<count;i++)item.levels[i]/=high;
  }
  for(let i=0;i<count;i++) {
    const bar=Math.max(2,item.levels[i]*(h-5));
    c.fillStyle=i/count<item.audio.currentTime/6?'#ffd34e':'#8d8f9b';
    c.fillRect(i*3,(h-bar)/2,2,bar);
  }
  if(item.auto) {
    c.fillStyle='#ffd34e';c.fillRect(w*2/3,0,1,h);
  }
}
function updateProgress(item){
  item.seek.value=item.audio.currentTime;
  item.row.querySelector('.duration').textContent='0:0'+Math.ceil(6-item.audio.currentTime);
  drawClip(item);
}
async function loadClips() {
  if(loading||!statusData)return;
  loading=true;
  try {
    // One download at a time keeps the board's HTTP task responsive.
    while(clipsPage) {
      const item=statusData.clips.map(c=>clips.get(c.id)).find(x=>x&&!x.audio&&!x.error);
      if(!item)break;
      try {
        const data=await request('clip?id='+item.id);
        if(!clips.has(item.id)||item!==clips.get(item.id))continue;
        if(data.byteLength!==192044)throw Error('Incomplete WAV');
        item.samples=new Int16Array(data,44);
        item.url=URL.createObjectURL(new Blob([data],{type:'audio/wav'}));
        const a=item.audio=new Audio(item.url);
        item.play.disabled=item.download.disabled=item.seek.disabled=false;
        item.play.onclick=async()=>{
          if(!a.paused)return a.pause();
          if(playing && playing!==item)stopClip(playing);
          playing=item;
          try {await a.play()}catch{toast('Playback is unavailable. Download the WAV to listen.')}
        };
        a.onplay=()=>{icon(item.play.firstChild,'pause');item.play.setAttribute('aria-label','Pause clip')};
        a.onpause=()=>{icon(item.play.firstChild,'play');item.play.setAttribute('aria-label','Play clip')};
        a.onended=()=>stopClip(item);
        a.ontimeupdate=()=>updateProgress(item);
        item.seek.oninput=()=>{a.currentTime=Number(item.seek.value);drawClip(item)};
        item.download.onclick=()=>download(item);
        drawClip(item);
      } catch{
        item.error=true;
        if(clips.has(item.id))toast('Could not load a clip. Reopen Clips to retry.');
      }
    }
  } finally {loading=false}
}
function library(){
  const list=statusData.clips;
  for (const item of clips.values()) if(!list.some(c=>c.id===item.id))discard(item);
  $('empty').hidden=!!list.length;
  for (const clip of list.slice().reverse()) {
    if(clips.has(clip.id))continue;
    const row=$('clipTemplate').content.firstElementChild.cloneNode(true);
    const item={...clip,row,play:row.querySelector('.play'),download:row.querySelector('.download'),seek:row.querySelector('input')};
    clips.set(clip.id,item);
    row.querySelectorAll('i').forEach(node=>icon(node,node.dataset.icon));
    row.querySelector('h2').textContent='Clip '+(''+clip.id).padStart(2,'0');
    const tag=document.createElement('span');
    tag.textContent=clip.auto?'Auto':'Manual';
    row.querySelector('h2').append(tag);
    row.querySelector('p').textContent=names[clip.source]+' · '+clock(clip.end);
    row.querySelector('.remove').onclick=()=>{
      removeId=clip.id;
      $('confirm').querySelector('h2').textContent='Delete clip '+clip.id+'?';
      $('confirm').showModal();
    };
    item.play.disabled=item.download.disabled=item.seek.disabled=true;
    $('library').prepend(row);
  }
  loadClips();
}
function route() {
  clipsPage=location.hash==='#clips';
  $('monitor').hidden=clipsPage;
  $('clips').hidden=!clipsPage;
  $('tabClips').toggleAttribute('aria-current',clipsPage);
  $('tabMonitor').toggleAttribute('aria-current',!clipsPage);
  $(clipsPage?'tabClips':'tabMonitor').setAttribute('aria-current','page');
  if(clipsPage){
    if(statusData)library();
    for(const c of clips.values()){c.error=false;drawClip(c)}
    loadClips();
  } else {
    stopClip(playing);
    lastFrame=Date.now();
    render();
  }
  window.scrollTo(0,0);
}
function pauseDisplay() {
  paused=!paused;
  lastFrame=Date.now();
  icon($('pause').firstChild,paused?'play':'pause');
  $('pause').lastElementChild.textContent=paused?'Resume':'Pause';
  $('pause').title=paused?'Resume live display':'Freeze the display. Audio capture continues.';
  $('pause').setAttribute('aria-label',paused?'Resume':'Pause');
  if(statusData)showStatus(statusData);
  render();
}
function expand(){
  const full=$('waterfall').classList.toggle('enlarged');
  icon($('expand').firstChild,full?'close':'expand');
  $('expand').title=full?'Close expanded view':'Expand spectrogram';
  $('expand').setAttribute('aria-label',$('expand').title);
  pointer=null;
  render();
}
$('pause').onclick=pauseDisplay;
$('expand').onclick=expand;
$('hold').onchange=()=>{peakTrace=$('hold').checked&&trace?trace.slice():null;render()};
$('span').onchange=render;
$('source').onchange=()=>{
  if(paused)pauseDisplay();
  command('source='+$('source').value);
};
each('.save',button=>button.onclick=()=>command('save'));
function trigger() {
  editing=false;
  command('trigger='+Number($('arm').checked)+','+$('threshold').value);
}
$('threshold').oninput=()=>{editing=true;slider()};
$('threshold').onchange=trigger;
$('arm').onchange=trigger;
$('autoSet').onclick=()=>command('auto-set');
$('about').onclick=()=>$('info').showModal();
$('delete').onclick=()=>{$('confirm').close();command('delete='+removeId)};
each('.close',b=>b.onclick=()=>b.closest('dialog').close());
each('.plot canvas',el=>{
  el.onpointermove=e=>{pointer={el,x:e.offsetX,y:e.offsetY};render()};
  el.onpointerleave=()=>{pointer=null;render()};
});
window.addEventListener('keydown',e=>{
  if(document.querySelector('dialog[open]'))return;
  if(e.key==='Escape'&&$('waterfall').classList.contains('enlarged'))expand();
  if(e.code==='Space'&&!clipsPage&&e.target===document.body){e.preventDefault();pauseDisplay()}
});
window.addEventListener('resize',()=>{
  render();
  for(const item of clips.values())drawClip(item);
});
document.addEventListener('visibilitychange',()=>{if(!document.hidden)lastFrame=Date.now()});
window.addEventListener('hashchange',route);
document.fonts.ready.then(render);
resetGraph();
route();
pollStatus();
pollFrames();
