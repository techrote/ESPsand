"use strict";
const $ = (id) => document.getElementById(id);
let catalogue, session, state, busy = false, playing = true, recording = false, trace = null;
let accumulator = 0, lastTime = performance.now(), pointerDown = false;
const controls = {gravity_x:0, gravity_y:1, gravity_magnitude:1, gravity_confidence:1,
  shake:0, motion:0, tap:0, spin:0, combo:0, combo_event:0, touch:0,
  touch_position:.5, touch_strength:0, noise:0, noise_event:0};
const oneShots = ["shake", "motion", "tap", "combo", "combo_event", "noise", "noise_event"];
const title = (s) => s.replaceAll("_", " ").replace(/\b\w/g, c => c.toUpperCase());
function fail(error) { $("error").textContent = error.message || String(error); $("error").hidden = false; playing = false; $("play").textContent = "Play"; }
async function api(path, body) {
  if(window.ESPSAND_LOCAL) return await window.ESPSAND_LOCAL.request(path,body);
  const response = await fetch(path, body ? {method:"POST", headers:{"Content-Type":"application/json"}, body:JSON.stringify(body)} : {});
  const data = await response.json();
  if (!response.ok) throw new Error(data.error || `HTTP ${response.status}`);
  return data;
}
function matrix(canvas, pixels, glow=true) {
  const ctx=canvas.getContext("2d"), w=canvas.width, spacing=w/8, radius=spacing*.27;
  ctx.clearRect(0,0,w,w); ctx.fillStyle="#070c10"; ctx.fillRect(0,0,w,w);
  pixels.forEach((p,i)=>{const x=(i%8+.5)*spacing, y=(Math.floor(i/8)+.5)*spacing;
    ctx.fillStyle="#111c24";ctx.beginPath();ctx.arc(x,y,radius,0,Math.PI*2);ctx.fill();
    if (Math.max(...p) === 0) return;
    const colour=`rgb(${p.join(",")})`;
    if (glow) {const g=ctx.createRadialGradient(x,y,radius*.1,x,y,spacing*.7); g.addColorStop(0,`rgba(${p.join(",")},.8)`);g.addColorStop(1,`rgba(${p.join(",")},0)`);ctx.fillStyle=g;ctx.fillRect(x-spacing*.7,y-spacing*.7,spacing*1.4,spacing*1.4);}
    ctx.fillStyle=colour;ctx.beginPath();ctx.arc(x,y,radius,0,Math.PI*2);ctx.fill();
  });
}
function internal() {
  if(!state) return;
  const c=$("internal"), ctx=c.getContext("2d"), n=catalogue.world_width, size=c.width/n, mode=$("internal-mode").value;
  ctx.fillStyle="#081017";ctx.fillRect(0,0,c.width,c.height);
  state.cells.forEach((cell,i)=>{
    let rgb = state.internal_rgb?.[i] || state.diagnostic.material[Math.floor(i/n/2)*8+Math.floor(i%n/2)];
    if(mode==="temperature") rgb=state.internal_temperature[i];
    else if(mode==="mass") rgb=state.internal_mass[i];
    else if(["nutrient","moisture","activity"].includes(mode)){const v=state.ecology?.[mode]?.[i]||0;rgb=mode==="nutrient"?[v,Math.round(v*.65),25]:mode==="moisture"?[15,Math.round(v*.6),v]:[v,Math.round(v*.28),Math.round(v*.7)];}
    if(cell[0]===0 && (mode==="material" || mode==="mass")) rgb=[8,16,23];
    ctx.fillStyle=`rgb(${rgb.join(",")})`;ctx.fillRect((i%n)*size+1,Math.floor(i/n)*size+1,size-2,size-2);
    if(mode==="material" && (cell[3]||cell[4])) {const x=(i%n+.5)*size,y=(Math.floor(i/n)+.5)*size;ctx.strokeStyle="#ffffff55";ctx.beginPath();ctx.moveTo(x,y);ctx.lineTo(x+Math.sign(cell[3])*size*.25,y+Math.sign(cell[4])*size*.25);ctx.stroke();}
  });
  for(const agent of state.ecology?.organisms || []) {if(!agent.active)continue;ctx.strokeStyle=agent.dormant?"#8ba2ac":"#ffe9b3";ctx.lineWidth=2;ctx.beginPath();ctx.arc((agent.x_q8/256+.5)*size,(agent.y_q8/256+.5)*size,size*.3,0,Math.PI*2);ctx.stroke();}
}
function draw() {
  if(!state) return;
  matrix($("leds"),state.leds,$("glow").checked);
  const mode=$("compare").value;
  matrix($("comparison"),state[mode] || state.diagnostic[mode] || state.coverage,$("glow").checked);
  $("comparison-caption").textContent=mode==="raw_leds"?"Diagnostic only · limiter bypassed in this view":"Same state · separate rendering";
  $("tick").textContent=`tick ${state.tick.toLocaleString()}`;$("hash").textContent=state.hash;
  $("mean-us").textContent=state.stats.mean_step_us.toFixed(1);$("max-us").textContent=state.stats.max_step_us.toFixed(1);
  $("load").textContent=state.stats.frame_load.toLocaleString();$("population").textContent=state.stats.occupied;
  $("status").textContent=state.valid?`${playing?"Running":"Paused"} · ${catalogue.runtime || "native core"} · ${state.stats.limited?"load limited":"within budget"}`:"Invariant failure";
  $("status-light").style.background=state.valid?"var(--accent)":"#ff7777";
  $("materials").replaceChildren(...state.population.map((count,i)=>{if(!count||i===0)return null;const el=document.createElement("span");el.className="material-chip";el.textContent=catalogue.materials[i]?.name||`id ${i}`;const b=document.createElement("b");b.textContent=count;el.append(b);return el;}).filter(Boolean));
  $("diagnostics").textContent=JSON.stringify({hash:state.hash,valid:state.valid,seed:state.seed,...state.stats,
    dynamics_this_tick:state.dynamics,material_scene:state.material_scene,
    ecology:state.ecology?{carbon:state.ecology.carbon,minerals:state.ecology.minerals,
      season:state.ecology.season,organisms:state.ecology.organisms,events_this_tick:state.ecology.stats}:undefined},null,2);
  internal();
}
function drawTilt() {
  const c=$("tilt"),ctx=c.getContext("2d"),x=c.width/2,y=c.height/2,r=75;
  ctx.clearRect(0,0,c.width,c.height);ctx.strokeStyle="#29414c";ctx.lineWidth=1;
  ctx.beginPath();ctx.arc(x,y,r,0,Math.PI*2);ctx.moveTo(x-r,y);ctx.lineTo(x+r,y);ctx.moveTo(x,y-r);ctx.lineTo(x,y+r);ctx.stroke();
  const px=x+controls.gravity_x*r*controls.gravity_magnitude,py=y+controls.gravity_y*r*controls.gravity_magnitude;
  ctx.strokeStyle="#90dfb9";ctx.lineWidth=2;ctx.beginPath();ctx.moveTo(x,y);ctx.lineTo(px,py);ctx.stroke();ctx.fillStyle="#90dfb9";ctx.beginPath();ctx.arc(px,py,6,0,Math.PI*2);ctx.fill();
  $("gravity-label").textContent=`x ${controls.gravity_x.toFixed(2)} / y ${controls.gravity_y.toFixed(2)}`;
}
function tiltEvent(event) {const rect=$("tilt").getBoundingClientRect();let x=((event.clientX-rect.left)/rect.width*256-128)/75,y=((event.clientY-rect.top)/rect.height*192-96)/75;const length=Math.hypot(x,y);controls.gravity_magnitude=Math.min(1,length);if(length>0){x/=length;y/=length;}controls.gravity_x=x;controls.gravity_y=y;drawTilt();}
function inputFrame(){const f={...controls};if($("sensor-failure").checked){f.gravity_confidence=0;f.shake=f.motion=f.tap=f.spin=0;}oneShots.forEach(k=>controls[k]=0);return f;}
function playLabel(){ $("play").textContent=playing?"Pause":"Play"; }
async function advance(count, exact=false) {
  if(exact) while(busy) await new Promise(resolve=>setTimeout(resolve,5));
  if(recording) count=Math.min(count,36000-trace.frames.length);
  if(busy || !session || count<1) return;
  busy=true;
  try {
    const sequence=Array.from({length:count},()=>inputFrame());
    const result=await api("/api/step",{session,sequence});state=result.state;
    if(recording) {trace.frames.push(...sequence);trace.final_hash=state.hash;$("record-status").textContent=`Recording ${trace.frames.length} ticks · ${state.hash}`;if(trace.frames.length>=36000)stopRecording();}
    draw();
  } catch(e){fail(e);} finally {busy=false;}
}
function stopRecording(){recording=false;$("record").textContent="Record from reset";$("record").classList.remove("active");$("export").disabled=!trace?.frames.length;}
async function reset(scene=Number($("scene").value),seed=$("seed").value,keepTrace=false){
  while(busy) await new Promise(resolve=>setTimeout(resolve,5));busy=true;
  try {if(!keepTrace)stopRecording();state=(await api("/api/reset",{session,scene,seed})).state;$("scene").value=state.scene;$("seed").value=state.seed;accumulator=0;oneShots.forEach(k=>controls[k]=0);
    const meta=catalogue.scenes.find(s=>s.id===state.scene);$("world-title").textContent=meta.title || title(meta.name);$("world-description").textContent=meta.description || "A sparse, evolving world in the shared firmware core.";$("world-interaction").textContent=meta.interaction || "Tilt changes gravity. Shake and tap disturb the world; hold the edge control for a local intervention.";$("error").hidden=true;draw();return true;
  }catch(e){fail(e);return false;}finally{busy=false;}
}
$("play").onclick=()=>{playing=!playing;accumulator=0;playLabel();draw();};
$("step").onclick=()=>{playing=false;playLabel();advance(1,true);};$("step60").onclick=()=>{playing=false;playLabel();advance(60,true);};
$("reset").onclick=()=>reset();$("scene").onchange=()=>reset();$("seed").onchange=()=>reset();
$("next").onclick=()=>{if(!state)return;const index=catalogue.scenes.findIndex(s=>s.id===state.scene);reset(catalogue.scenes[(index+1)%catalogue.scenes.length].id,((BigInt(state.seed)+1n)&0xffffffffffffffffn).toString());};
$("shake").onclick=()=>{controls.shake=1;controls.motion=1;};$("tap").onclick=()=>controls.tap=1;$("combo").onclick=()=>{controls.combo=1;controls.combo_event=1;};
$("touch-position").oninput=e=>controls.touch_position=Number(e.target.value);
$("touch").onpointerdown=e=>{e.currentTarget.setPointerCapture(e.pointerId);controls.touch=1;controls.touch_strength=1;$("touch").classList.add("active");};
for(const event of ["pointerup","pointercancel","lostpointercapture"])$("touch").addEventListener(event,()=>{controls.touch=0;controls.touch_strength=0;$("touch").classList.remove("active");});
$("tilt").onpointerdown=e=>{pointerDown=true;e.currentTarget.setPointerCapture(e.pointerId);tiltEvent(e);};$("tilt").onpointermove=e=>{if(pointerDown)tiltEvent(e);};$("tilt").onpointerup=()=>pointerDown=false;$("tilt").onpointercancel=()=>pointerDown=false;
$("down").onclick=()=>{controls.gravity_x=0;controls.gravity_y=1;controls.gravity_magnitude=1;drawTilt();};$("flat").onclick=()=>{controls.gravity_x=0;controls.gravity_y=0;controls.gravity_magnitude=0;drawTilt();};
for(const id of ["compare","internal-mode","glow"])$(id).onchange=draw;
$("internal").onmousemove=e=>{if(!state)return;const r=e.currentTarget.getBoundingClientRect(),x=Math.min(15,Math.floor((e.clientX-r.left)/r.width*16)),y=Math.min(15,Math.floor((e.clientY-r.top)/r.height*16)),cell=state.cells[y*16+x];if(!cell)return;$("cell-info").textContent=`(${x}, ${y}) ${catalogue.materials[cell[0]]?.name} · mass ${cell[1]} · heat ${cell[2]} · motion ${cell[3]},${cell[4]} · aux ${cell[5]}`;};
document.addEventListener("keydown",e=>{if(["INPUT","SELECT","TEXTAREA"].includes(document.activeElement.tagName))return;const keys={s:"shake",t:"tap",p:"combo"," ":"play"};if(keys[e.key.toLowerCase()]){e.preventDefault();$(keys[e.key.toLowerCase()]).click();}const dirs={ArrowLeft:[-1,0],ArrowRight:[1,0],ArrowUp:[0,-1],ArrowDown:[0,1]};if(dirs[e.key]){e.preventDefault();[controls.gravity_x,controls.gravity_y]=dirs[e.key];controls.gravity_magnitude=1;drawTilt();}});
$("record").onclick=async()=>{if(recording){stopRecording();$("record-status").textContent=`Recorded ${trace.frames.length} ticks. Save to replay the same intervention.`;return;}if(await reset(undefined,undefined,true)){trace={schema:1,core_fingerprint:catalogue.core_fingerprint,scene:state.scene,seed:state.seed,frames:[],final_hash:state.hash};recording=true;$("record").textContent="Stop recording";$("record").classList.add("active");$("export").disabled=true;playing=true;playLabel();}};
$("export").onclick=()=>{if(!trace)return;const blob=new Blob([JSON.stringify(trace)],{type:"application/json"}),url=URL.createObjectURL(blob),a=document.createElement("a");a.href=url;a.download=`espsand-${catalogue.scenes.find(s=>s.id===trace.scene)?.name||trace.scene}-seed-${trace.seed}.json`;a.click();setTimeout(()=>URL.revokeObjectURL(url),1000);};
$("import").onchange=async e=>{const file=e.target.files[0];if(!file)return;try{if(file.size>20*1024*1024)throw new Error("Replay exceeds 20 MiB");const replay=JSON.parse(await file.text());if(replay.schema!==1||!Array.isArray(replay.frames)||replay.frames.length>36000)throw new Error("Unsupported or oversized replay");if(replay.core_fingerprint!==catalogue.core_fingerprint)throw new Error("Replay source fingerprint differs from this build; use the recorded source revision");playing=false;playLabel();stopRecording();while(busy)await new Promise(r=>setTimeout(r,20));if(!await reset(replay.scene,replay.seed,true))throw new Error("Replay scene or seed was rejected");busy=true;for(let i=0;i<replay.frames.length;i+=300){state=(await api("/api/step",{session,sequence:replay.frames.slice(i,i+300)})).state;draw();$("record-status").textContent=`Replaying ${Math.min(i+300,replay.frames.length)} / ${replay.frames.length} ticks…`;}trace=replay;$("export").disabled=false;if(state.hash!==replay.final_hash)throw new Error(`Replay mismatch: expected ${replay.final_hash}, got ${state.hash}`);$("record-status").textContent=`Verified · ${replay.frames.length} ticks · ${state.hash}`;}catch(error){fail(error);}finally{busy=false;e.target.value="";}};
window.addEventListener("pagehide",()=>{if(session&&!window.ESPSAND_LOCAL)navigator.sendBeacon("/api/close",JSON.stringify({session}));});
async function start(){catalogue=await api("/api/catalogue");catalogue.scenes.forEach(s=>{const option=document.createElement("option");option.value=s.id;option.textContent=s.title||title(s.name);$("scene").append(option);});$("memory").textContent=catalogue.model_bytes.toLocaleString();$("fingerprint").textContent=catalogue.core_fingerprint;const result=await api("/api/session",{scene:2,seed:"1"});session=result.session;state=result.state;await reset();drawTilt();setInterval(()=>{const now=performance.now(),dt=Math.min(.1,(now-lastTime)/1000);lastTime=now;if(!playing||busy)return;accumulator+=dt*60*Number($("speed").value);const count=Math.min(24,Math.floor(accumulator));if(count){accumulator-=count;advance(count);}},16);}
start().catch(fail);
