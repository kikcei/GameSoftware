"use strict";
const $ = id => document.getElementById(id);
const labels = {
  CALM:"평온", GRIEF:"슬픔", RESOLVE:"결의", GATHERER:"채집가", RESTLESS:"분주함", WANDERER:"방랑자", WATCHFUL:"관찰자",
  unclassified:"미분류", pirate:"해적 마을", benevolent:"선량한 마을", hostile:"적대적", neutral:"중립",
  unknown:"정보 없음", calm:"평온", grieving:"슬픔", resolute:"결의", threatened:"위협받는 중", fearful:"공포", celebrating:"축제",
  unverified:"미확인 소문", confirmed:"확정 사건", dismissed:"기각됨", camp:"캠프", settlement:"정착지", region:"임시 구역", external:"외부 기록",
  session_started:"관측 시작", player_respawned:"플레이어 회복", mob_defeated:"몹 처치", boss_awakened:"보스 등장", boss_defeated:"보스 처치",
  farming_lesson:"파밍 학습 완료", mood_changed:"기분 변경", crystal_gathered:"수정 채집", herb_gathered:"약초 채집",
  living_world:"야생·순찰대 변화", convoy_ambush:"호송 습격", cargo_scattered:"보급 화물 분리", cargo_recovery:"화물 회수·수습", convoy_road_repair:"물자길 정비", resources_regrown:"자원 재생", camp_rest_completed:"안전 휴식", tonic_used:"영약 사용", camp_travel:"거점 이동", boss_victory:"토벌 기록", npc_conversation:"NPC 간 대화", npc_bond_reconciled:"NPC 관계 중재",
  rpg_action:"성장·제작·의뢰", quest_completed:"의뢰 결과", quest_accepted:"의뢰 수락", quest_updated:"의뢰 진행", quest_ready:"의뢰 목표 달성", shop_trade:"상점 거래", npc_dialogue:"주민 대화", npc_relationship:"주민 관계 변화", skill_cast:"스킬 사용", skill_learned:"스킬 습득·강화", murder_rumor:"살인 소문", murder:"살인 사건",
  at_home:"집에서 휴식", to_square:"광장으로 이동", socializing:"교류 중", returning_home:"귀가 중", delivering_letter:"편지 배달 중", courier_return:"배달 후 귀환", migrating:"이사 중",
  resident:"주민", courier:"우편 배달부", letter_sent:"편지 발송", letter_delivered:"편지 도착", traveler_news:"여행자 소식 전달", village_news:"마을 소식", village_rumor:"마을 소문", migration_started:"이사 출발", migration_arrived:"이사 완료"
};
const label = value => labels[value] || value || "—";
const num = value => typeof value === "number" && Number.isFinite(value) ? value : 0;
const pos = (x,y) => `(${num(x).toFixed(1)}, ${num(y).toFixed(1)})`;
const node = (tag,text,className) => { const el=document.createElement(tag); if(text!==undefined)el.textContent=text; if(className)el.className=className; return el; };
let state = null, npcPage = 0, eventPage = 0, bondPage = 0, wholeWorld = false;
const NPC_PAGE = 50, EVENT_PAGE = 30, BOND_PAGE = 20;

function badge(text, status="") { return node("span",text,`badge ${status}`); }
function setConnection(text, cls) { $("connection").textContent=text; $("connection").className=`badge ${cls}`; }
function pages(filtered, page, size, prefix) {
  const count=Math.max(1,Math.ceil(filtered.length/size));
  page=Math.max(0,Math.min(page,count-1));
  $(`${prefix}-page`).textContent=`${page+1} / ${count}`;
  $(`${prefix}-prev`).disabled=page===0;
  $(`${prefix}-next`).disabled=page>=count-1;
  return {page,rows:filtered.slice(page*size,(page+1)*size)};
}
function npcTable() {
  if(!state)return;
  const search=$("npc-search").value.trim().toLowerCase(), village=$("npc-village").value, status=$("npc-state").value;
  const matching=state.npcs.filter(n=>(!village||n.villageId===village)&&(!status||n.state===status)&&
    (!search||`${n.id} ${n.name||""} ${n.homeId||""} ${label(n.mood)} ${label(n.trait)} ${n.mood} ${n.trait}`.toLowerCase().includes(search)));
  const result=pages(matching,npcPage,NPC_PAGE,"npc");npcPage=result.page;
  $("npc-result").textContent=`${matching.length.toLocaleString()} / ${state.npcs.length.toLocaleString()}명`;
  const fragment=document.createDocumentFragment(), villageNames=new Map(state.villages.map(v=>[v.id,v.name]));
  for(const n of result.rows) {
    const row=node("tr");
    const identity=node("td",n.name||n.id);identity.append(node("small",`${n.id} · ${label(n.role)}`));row.append(identity);
    const statusCell=node("td");statusCell.append(badge(n.talkingToPlayer?"플레이어와 대화":label(n.state),n.talkingToPlayer||n.state==="to_square"||n.state==="migrating"?"live":""));row.append(statusCell);
    row.append(node("td",`${label(n.mood)} / ${label(n.trait)}`));
    const residence=node("td",villageNames.get(n.villageId)||n.villageId||"마을 밖");
    if(n.destinationVillageId)residence.append(node("small",`목적지: ${villageNames.get(n.destinationVillageId)||n.destinationVillageId}`));row.append(residence);
    const home=node("td",n.homeId||"—");if(n.homeId)home.append(node("small",pos(n.homeX,n.homeY)));row.append(home);
    const position=node("td",pos(n.x,n.y));position.append(node("small",`청크 ${n.chunkX}, ${n.chunkY} · 경로 ${n.waypoint}`));row.append(position);
    const knowledge=node("td",`소식을 아는 마을 ${num(n.knownVillages)} / 7`);
    if(typeof n.playerRelation==="number")knowledge.append(node("small",`플레이어 관계 ${num(n.playerRelation)} · ${n.playerStanding||"보통"}`));row.append(knowledge);
    fragment.append(row);
  }
  if(!result.rows.length){const row=node("tr"),cell=node("td","표시할 NPC가 없습니다.","empty");cell.colSpan=7;row.append(cell);fragment.append(row);}
  $("npcs").replaceChildren(fragment);
}
function eventList() {
  if(!state)return;
  const search=$("event-search").value.trim().toLowerCase(),status=$("event-status").value,type=$("event-type").value;
  const matching=state.events.filter(e=>(!status||e.status===status)&&(!type||e.type===type)&&
    (!search||`${e.message} ${label(e.type)} ${e.villageId||""}`.toLowerCase().includes(search)));
  const result=pages(matching,eventPage,EVENT_PAGE,"event");eventPage=result.page;
  const fragment=document.createDocumentFragment();
  for(const e of result.rows){
    const card=node("article",undefined,`event-card ${["confirmed","unverified","dismissed"].includes(e.status)?e.status:"unverified"}`);
    const meta=node("div",undefined,"event-meta");
    const timestamp=new Date(num(e.timestampMs));
    meta.append(node("span",`${label(e.status)} · ${e.source==="game"?"게임 관측":"JSON 수신"}`),node("time",timestamp.toLocaleString("ko-KR")));
    card.append(meta,node("h3",label(e.type)),node("p",e.message),node("small",[e.villageId,e.subjectId].filter(Boolean).join(" · ")));
    fragment.append(card);
  }
  if(!result.rows.length)fragment.append(node("p","해당 사건이 없습니다.","empty"));
  $("events").replaceChildren(fragment);
}
function bondTable() {
  if (!state) return;
  const bonds = state.npcBonds || [];
  const result = pages(bonds, bondPage, BOND_PAGE, "bond");
  bondPage = result.page;
  const names = new Map(state.npcs.map(n => [n.id, n.name || n.id]));
  const fragment = document.createDocumentFragment();
  for (const bond of result.rows) {
    const affinity = num(bond.affinity);
    const row = node("tr");
    row.append(node("td", names.get(bond.firstId) || bond.firstId),
      node("td", names.get(bond.secondId) || bond.secondId),
      node("td", `${affinity <= -5 ? "갈등" : affinity >= 6 ? "협력" : "알아가는 사이"} · ${affinity}`),
      node("td", `${num(bond.meetings)}회`), node("td", bond.reconciled ? "완료" : "—"));
    fragment.append(row);
  }
  if (!result.rows.length) {
    const row = node("tr"), cell = node("td", "기록된 관계가 없습니다. 이전 빌드는 관계 정보가 없을 수 있습니다.", "empty");
    cell.colSpan = 5; row.append(cell); fragment.append(row);
  }
  $("bond-summary").textContent = `${bonds.length}쌍 · 협력 ${bonds.filter(b => num(b.affinity) >= 6).length} · 갈등 ${bonds.filter(b => num(b.affinity) <= -5).length}`;
  $("bonds").replaceChildren(fragment);
}
function worldStatus() {
  const world = state.world, fragment = document.createDocumentFragment();
  const patrolRows = document.createDocumentFragment();
  if (!world) {
    $("world-clock").textContent = "이전 빌드 · 확장 월드 상태 미제공";
    $("world-save").textContent = "최신 게임 빌드에서 야생·재앙·운송 상태를 관측할 수 있습니다.";
    fragment.append(node("p", "기존 NPC·사건 관측은 계속 사용할 수 있습니다.", "empty"));
  } else {
    const seconds = value => `${Math.ceil(Math.max(0, num(value)))}초`;
    const village = id => state.villages.find(v => v.id === `village/${id}`)?.name || `마을 ${id + 1}`;
    $("world-clock").textContent = `세계 ${seconds(world.elapsedSeconds)} · ${world.stageTwo ? "연금원" : "오픈월드"} · 재생 대기 ${num(state.resourceRegrowth?.activeCooldowns)}곳`;
    const card = (title, detail, warning = false) => {
      const article = node("article", undefined, "world-card");
      article.append(badge(title, warning ? "warn" : "live"), node("p", detail));
      fragment.append(article);
    };
    card(`야생 ${num(world.generation)}세대`, `누적 사망 ${(world.deaths || []).map(num).reduce((a, b) => a + b, 0)} · 체력 기준 ×${num(world.toughness).toFixed(2)} / 공격 기준 ×${num(world.strength).toFixed(2)}`);
    for (const raid of world.raids || []) {
      const name = raid.kind === "calamity" ? "재앙 마왕" : "배회 지배자";
      card(`${name} · ${raid.active ? "출현" : "대기"}`,
        raid.active ? `지역 (${raid.regionX}, ${raid.regionY}) · 남은 체력 ${Math.round(num(raid.healthFraction) * 100)}% · 퇴각까지 ${seconds(raid.remainingSeconds)}` :
          `다음 출현 가능까지 ${seconds(raid.nextInSeconds)} · 종료 ${num(raid.cycle)}회 · 안전한 생성 지점이 있어야 출현`, raid.active);
    }
    const logistics = world.logistics || {};
    const duties = ["대기", "실물 호위", "도착 보고", "복귀", "출발 예약"];
    card("보급 운송", `${logistics.escortVillage >= 0 ? village(logistics.escortVillage) : "호위 배정 없음"} · ${duties[logistics.escortDuty] || "대기"} · 실제 운송 ${(state.shipments || []).length}건${logistics.repairing ? " · 도로 정비 중" : ""}`);
    card("호송 현장", logistics.ambushSlot >= 0 ? `습격자 ${num(logistics.enemies)}명 · 대기 ${seconds(logistics.ambushRemaining)}` : "진행 중인 습격 없음", logistics.ambushSlot >= 0);
    card("화물 수습", logistics.recoverySlot >= 0 ? `미인계 ${num(logistics.separated)}개 · 직접 운반 ${num(logistics.carried)} / 순찰대 운반 ${num(logistics.crewCarried)} · 제한 ${seconds(logistics.recoveryRemaining)}${logistics.crewWorking ? " · 순찰대 수습 중" : logistics.supportRequested ? " · 지원 요청됨" : ""}` : "미인계 현장 없음", logistics.recoverySlot >= 0);
    $("world-save").textContent = `${world.saveWritable ? "저장 가능" : "저장 잠김"} · ${world.saveStatus || "상태 미제공"} · 세계 변화는 게임 실행 중 진행하며 전체 일시정지에서는 멈춥니다.`;
    for (const patrol of world.patrols || []) {
      const row = node("tr");
      const activity = !patrol.active ? "현장 비활성" : patrol.recovering ? "화물 수습" : patrol.returning ? "복귀" : patrol.escorting ? "호송 배정" : "경계·순찰";
      row.append(node("td", village(patrol.village)), node("td", activity),
        node("td", `Lv.${num(patrol.level)} · 무기 +${num(patrol.weapon)} · 사냥 ${num(patrol.kills)}`),
        node("td", patrol.active ? `${Math.ceil(num(patrol.health))} / ${Math.ceil(num(patrol.maxHealth))}` : "—"),
        node("td", patrol.active ? pos(patrol.x, patrol.y) : "—"));
      patrolRows.append(row);
    }
  }
  if (!patrolRows.childNodes.length) {
    const row = node("tr"), cell = node("td", "순찰대 상태 미제공", "empty");
    cell.colSpan = 5; row.append(cell); patrolRows.append(row);
  }
  $("world-status").replaceChildren(fragment);
  $("patrols").replaceChildren(patrolRows);
}
function villages() {
  const opened=new Set([...$("villages").querySelectorAll("details[open]")].map(el=>el.dataset.villageId));
  const fragment=document.createDocumentFragment();
  for(const v of state.villages){
    const card=node("article",undefined,"village-card"),top=node("div");
    top.append(node("strong",v.name||v.id),badge(label(v.classification),v.classification==="pirate"||v.classification==="hostile"?"warn":""));
    card.append(top,node("p",`${label(v.atmosphere)} · NPC ${num(v.npcCount)} · 몹 ${num(v.mobCount)}`));
    card.append(node("small",`${label(v.kind)} · ${v.id} · ${v.loaded?"로드됨":"로드되지 않음"} · 성향 ${v.classificationSource==="json_message"?"JSON 지정":"미지정"}`,"details"));
    if(typeof v.residentCount==="number"){
      card.append(node("small",`주민 ${v.residentCount}명 · 입주 예약 ${num(v.incoming)} · 전출 중 ${num(v.departing)} · 주택 ${num(v.houses)}채`,"details"));
      card.append(node("small",`현지 소식 수치: 안전 ${num(v.safety)} / 상업 ${num(v.trade)} / 주술 ${num(v.arcane)}`,"details"));
      const news=(state.villageNews||[]).filter(n=>n.knownByVillageId===v.id);
      card.append(node("small",`게시판에 소식이 전해진 마을 ${news.length} / 7`,"details"));
      const details=node("details"),summary=node("summary","주택 소유자 · 전해진 소식");details.dataset.villageId=v.id;details.open=opened.has(v.id);details.append(summary);
      for(const report of news){const origin=state.villages.find(village=>village.id===report.originVillageId);details.append(node("small",`${origin?.name||report.originVillageId}: ${report.headline} · #${report.version}`,"details"));}
      const names=new Map(state.npcs.map(n=>[n.id,n.name||n.id]));
      const homes=(state.homes||[]).filter(h=>h.villageId===v.id);
      for(const home of homes.slice(0,80))details.append(node("small",`${home.id}: ${home.ownerId?(names.get(home.ownerId)||home.ownerId):home.reservedBy?`입주 예약: ${names.get(home.reservedBy)||home.reservedBy}`:"빈집"}`,"details"));
      if(homes.length>80)details.append(node("small",`전체 ${homes.length}채 중 80채 표시 · 개별 NPC 주소는 표에서 조회`,"details"));
      card.append(details);
    }
    fragment.append(card);
  }
  $("villages").replaceChildren(fragment);
  $("village-summary").textContent=`${state.counts.villages}개 마을`;
  const select=$("npc-village"),previous=select.value,ids=state.villages.map(v=>v.id).join("|");
  if(select.dataset.ids!==ids){
    select.replaceChildren(node("option","전체 마을 / 구역"));select.firstChild.value="";
    for(const v of state.villages){const option=node("option",v.name||v.id);option.value=v.id;select.append(option);}
    select.value=previous;select.dataset.ids=ids;
  } else {
    state.villages.forEach((v,i)=>{select.options[i+1].textContent=v.name||v.id;});
  }
}
function communication() {
  const stats=state.communication||{}, names=new Map(state.villages.map(v=>[v.id,v.name]));
  $("communication-summary").textContent=`발송 ${num(stats.lettersSent)} · 도착 ${num(stats.lettersDelivered)} · 소식 교류 ${num(stats.conversations)} · 이사 완료 ${num(stats.migrations)}`;
  const fragment=document.createDocumentFragment();
  for(const letter of state.letters||[]){
    const card=node("article",undefined,"event-card");
    card.append(node("strong",`${names.get(letter.fromVillageId)||letter.fromVillageId} → ${names.get(letter.toVillageId)||letter.toVillageId}`),
      node("p",`${letter.courierId} · ${letter.returning?"귀환 중 소식 운반":"편지 배달 중"} · ${pos(letter.x,letter.y)}`),
      node("small",`봉인된 소식 버전: ${(letter.reportVersions||[]).join(", ")} · 도착 전 목적지 게시판에는 반영되지 않음`));
    fragment.append(card);
  }
  if(!fragment.childNodes.length)fragment.append(node("p","현재 이동 중인 편지가 없습니다.","empty"));
  $("letters").replaceChildren(fragment);
}
function drawMap() {
  if(!state)return;
  const canvas=$("world-map"),ctx=canvas.getContext("2d"),w=canvas.width,h=canvas.height;
  ctx.clearRect(0,0,w,h);
  const px=num(state.player.x),py=num(state.player.y);
  let left=px-48,top=py-48,spanX=96,spanY=96;
  if(wholeWorld){
    const points=state.villages.filter(v=>v.kind==="settlement"&&Number.isFinite(v.x)&&Number.isFinite(v.y));
    const homes=state.homes||[];
    const xs=points.map(v=>v.x),ys=points.map(v=>v.y);xs.push(px);ys.push(py);
    let minX=Math.min(...xs),maxX=Math.max(...xs),minY=Math.min(...ys),maxY=Math.max(...ys);
    for(const home of homes){minX=Math.min(minX,home.x);maxX=Math.max(maxX,home.x);minY=Math.min(minY,home.y);maxY=Math.max(maxY,home.y);}
    left=minX-32;top=minY-32;
    spanX=Math.max(96,maxX+32-left);spanY=Math.max(96,maxY+32-top);
    const scale=Math.max(spanX/w,spanY/h);
    left-=(scale*w-spanX)/2;top-=(scale*h-spanY)/2;spanX=scale*w;spanY=scale*h;
  }
  const project=(x,y)=>[(x-left)/spanX*w,(y-top)/spanY*h];
  const visible=(x,y)=>x>=left&&x<=left+spanX&&y>=top&&y<=top+spanY;
  const grid=16*Math.max(1,Math.ceil(Math.max(spanX,spanY)/1280));
  ctx.strokeStyle="#263b2e";ctx.lineWidth=1;
  for(let x=Math.ceil(left/grid)*grid;x<left+spanX;x+=grid){const [a]=project(x,0);ctx.beginPath();ctx.moveTo(a,0);ctx.lineTo(a,h);ctx.stroke();}
  for(let y=Math.ceil(top/grid)*grid;y<top+spanY;y+=grid){const [,b]=project(0,y);ctx.beginPath();ctx.moveTo(0,b);ctx.lineTo(w,b);ctx.stroke();}
  const dot=(x,y,color,r)=>{if(!visible(x,y))return;const [a,b]=project(x,y);ctx.fillStyle=color;ctx.beginPath();ctx.arc(a,b,r,0,2*Math.PI);ctx.fill();};
  for(const v of state.villages){
    if(v.kind!=="camp"&&v.kind!=="settlement")continue;
    const x=Number.isFinite(v.x)?v.x:v.chunkX*16+8,y=Number.isFinite(v.y)?v.y:v.chunkY*16+8;
    if(Number.isFinite(v.radius)){
      const [a,b]=project(x-v.radius,y-v.radius),[c,d]=project(x+v.radius,y+v.radius);
      ctx.fillStyle="#8093bb18";ctx.fillRect(a,b,c-a,d-b);ctx.strokeStyle="#7889af";ctx.strokeRect(a,b,c-a,d-b);
    }
    dot(x,y,"#a1a8d9",5);
    if(wholeWorld&&visible(x,y)){const [a,b]=project(x,y);ctx.fillStyle="#d1d6e2";ctx.font="12px Malgun Gothic, sans-serif";ctx.fillText(v.name||v.id,a-24,b-24);}
  }
  for(const home of state.homes||[]){
    if(!visible(home.x,home.y))continue;
    const [a,b]=project(home.x,home.y),size=wholeWorld?2:6;
    ctx.fillStyle=home.ownerId?"#8baa93":home.reservedBy?"#dbc18b":"#54675c";ctx.fillRect(a-size/2,b-size/2,size,size);
  }
  for(const n of state.npcs)dot(num(n.x),num(n.y),n.state==="migrating"?"#e2ba69":"#87bea3",wholeWorld?2:4);
  for(const letter of state.letters||[])dot(num(letter.x),num(letter.y),"#f0d69a",wholeWorld?4:6);
  for(const m of state.mobs)dot(num(m.x),num(m.y),"#e48b79",m.boss?7:4);
  for(const patrol of state.world?.patrols || [])if(patrol.active)dot(num(patrol.x),num(patrol.y),"#8cc5e3",5);
  dot(px,py,"#dbc18b",8);
}
$("map-mode").addEventListener("click",()=>{
  wholeWorld=!wholeWorld;
  $("map-mode").textContent=wholeWorld?"플레이어 주변 보기":"일곱 마을 전체 보기";
  drawMap();
});
function render(data) {
  if(!data.available){setConnection("게임 데이터 대기","warn");$("notice").textContent="게임을 실행하거나 서버의 --snapshot 경로를 확인하세요. 아직 상태 파일이 없습니다.";return;}
  state=data;
  setConnection(data.stale?"갱신 중단 / 이전 상태":"실시간 수신",data.stale?"warn":"live");
  $("updated").textContent=`${new Date(data.timestampMs).toLocaleTimeString("ko-KR")} · ${Math.floor(num(data.ageMs)/1000)}초 전`;
  $("notice").textContent=data.stale?"5초 이상 갱신되지 않았습니다. 게임이 종료되었거나 게시가 지연되었습니다. 마지막 관측 상태를 표시합니다.":
    "편지·NPC 교류로 소식을 전하며 성향에 따라 이사합니다. 외부 JSON 주석은 모니터에만 적용됩니다.";
  $("npc-count").textContent=num(data.counts.npcs).toLocaleString();$("mob-count").textContent=num(data.counts.mobs).toLocaleString();
  $("village-count").textContent=num(data.counts.villages).toLocaleString();$("area-count").textContent=`전체 관측 구역 ${data.villages.length.toLocaleString()}개`;
  $("event-count").textContent=data.events.length.toLocaleString();$("rumor-count").textContent=`미확인 소문 ${data.events.filter(e=>e.status==="unverified").length}건`;
  $("boss-state").textContent=data.combat.bossDefeated?"초기 보스 토벌 완료 · 월드 교전은 계속":data.combat.bossAwakened?"초기 보스 해금":"초기 보스 미해금";
  $("player-position").textContent=`플레이어 ${pos(data.player.x,data.player.y)}${data.skills?` · 마력 ${Math.floor(num(data.skills.mana))}/100`:""}`;$("session").textContent=`세션 ${data.sessionId} · #${data.sequence}`;
  const types = $("event-type"), known = new Set([...types.options].map(option => option.value));
  const observed = new Set(data.events.map(event => event.type));
  for (const option of [...types.options]) {
    if (option.dataset.observed && !observed.has(option.value) && types.value !== option.value) {
      known.delete(option.value); option.remove();
    }
  }
  for (const event of data.events) {
    if (!known.has(event.type)) {
      const option = node("option", label(event.type)); option.value = event.type;
      option.dataset.observed = "true";
      types.append(option); known.add(event.type);
    }
  }
  villages();npcTable();eventList();communication();bondTable();worldStatus();drawMap();
}
async function poll() {
  try {
    const response=await fetch("/api/state",{cache:"no-store",signal:AbortSignal.timeout(8000)});
    if(!response.ok)throw new Error(`HTTP ${response.status}`);
    render(await response.json());
  } catch(error) {setConnection("서버 연결 끊김","error");$("notice").textContent=`로컬 서버 연결을 확인하세요. ${error.message}`;}
  setTimeout(poll,1000);
}
for(const id of ["npc-search","npc-village","npc-state"])$(id).addEventListener("input",()=>{npcPage=0;npcTable();});
for(const id of ["event-search","event-status","event-type"])$(id).addEventListener("input",()=>{eventPage=0;eventList();});
$("npc-prev").addEventListener("click",()=>{npcPage--;npcTable();});$("npc-next").addEventListener("click",()=>{npcPage++;npcTable();});
$("event-prev").addEventListener("click",()=>{eventPage--;eventList();});$("event-next").addEventListener("click",()=>{eventPage++;eventList();});
$("bond-prev").addEventListener("click",()=>{bondPage--;bondTable();});$("bond-next").addEventListener("click",()=>{bondPage++;bondTable();});
function example(kind){
  const data=kind==="event"?{kind:"event",data:{type:"murder_rumor",message:"동쪽 길에서 살인이 있었다는 소문이 돌고 있다.",villageId:"village/0",status:"unverified"}}:
    {kind:"village",data:{villageId:"village/0",classification:"benevolent",name:"잿빛 마을",atmosphere:"calm"}};
  $("message-json").value=JSON.stringify(data,null,2);
}
$("event-example").addEventListener("click",()=>example("event"));$("village-example").addEventListener("click",()=>example("village"));example("event");
$("message-form").addEventListener("submit",async event=>{
  event.preventDefault();const button=event.currentTarget.querySelector("button[type=submit]");button.disabled=true;
  try {
    const message=JSON.parse($("message-json").value);
    const response=await fetch("/api/messages",{method:"POST",headers:{"Content-Type":"application/json"},body:JSON.stringify(message),signal:AbortSignal.timeout(10000)});
    const result=await response.json();if(!response.ok)throw new Error(result.error||`HTTP ${response.status}`);
    $("message-result").textContent=`수신 완료 · ${result.id||result.sequence}`;
  }catch(error){$("message-result").textContent=`수신 실패 · ${error.message}`;}finally{button.disabled=false;}
});
poll();
