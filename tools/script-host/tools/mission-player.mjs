// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
// Offline synthetic client, NOT the lab assist or gameplay. Reads only first-party scripts.
// node tools/script-host/tools/mission-player.mjs [--world W] [--profile P] [--seconds N]
// D1_BUNDLES_DIR supplies local exports. One JSON line per run. Timeouts are observations,
// not proof of a broken mission. Profiles express our test timings, not retail timings.
import { dirname, join, resolve } from "node:path";
import { fileURLToPath, pathToFileURL } from "node:url";
import { worldsIn } from "./replay-generated.mjs";
import { loadBullshcript } from "../src/bullshcript.mjs";
import { IncidentTable } from "../src/incidents.mjs";
import { ScriptSet, synthesiseLifetimeBinders } from "../src/scripts.mjs";
import { ActivitySession, bundlesPathFor, readBundlesFile } from "../src/session.mjs";

import { transportTest } from "./strike-gen/carry.mjs";

export const profiles = ["fast", "slow", "reverse", "unreported", "zero-first", "console-late", "console-never", "early-walk", "join", "leave", "wipe"];
const ROOT = resolve(dirname(fileURLToPath(import.meta.url)), "../../../ps4/scripts/56578");

// Input is driven strictly by emitted rows, never by forcibly releasing the VM's waits.
// A placement epoch is distinct from an ordinary update to the same row.
export function drive(session, profile, seconds, bundles, options={}) {
  // Observe which bound row the VM actually reads, not the spelling of its variable.
  // The getter still executes normally; only a later synthetic client report changes state.
  const proto=session.bs?.BoundInstance?.prototype, prior=proto?.invoke;
  const monitorReads=new Map();
  if(prior) proto.invoke=function(invocation) {
    const value=prior.call(this,invocation);
    const row=this.row;
    if(row && row.typeId===this.types.PlayerMonitor &&
        ["test_any_inside","was_entered","get_count","any_objects_are_inside"].includes(invocation.method))
      monitorReads.set(row.bundle+":"+row.typeIndex,{bundle:row.bundle,type_index:row.typeIndex});
    return value;
  };
  try { return driveInner(session,profile,seconds,bundles,options,monitorReads,Boolean(prior)); }
  finally { if(prior) proto.invoke=prior; }
}

function driveInner(session, profile, seconds, bundles, options, monitorReads, monitorHook) {
  if (!profiles.includes(profile) || !Number.isFinite(seconds) || seconds <= 0) throw Error("invalid profile or time budget");
  const pendingByRow=new Map(),triggerEpoch=new Map(), walked=new Set(), departed=new Set(), repolled=new Set();
  const hz = session.tickHz, events = new Map(), seen = new Set(), pending = new Set(), wipes = new Set();
  const tally = new Set(), triggers = [], placedRows = new Set(), generation = new Map();
  const transports=new Set(), isTransport=transportTest();
  let serial=0;
  const renew=(key)=>{ const token=++serial; generation.set(key,token); return [key,token]; };
  for (const tag of bundles?.bundles ?? (Array.isArray(bundles) ? bundles : [])) for (const r of tag.rows) {
    if (r.typeId === 1 && isTransport(r)) transports.add(tag.bundle + ":" + r.typeIndex);
    if (r.typeId === 1 && r.importIdent !== undefined) tally.add(tag.bundle + ":" + r.typeIndex);
    if (r.typeId === 29) triggers.push({bundle:tag.bundle, type_index:r.typeIndex});
  }
  let tick = 0, phase = -1, omitted = false, inverted = false, partyChanged = false;
  const result = {profile, outcome:"budget-ended", ticks:0, placements:0, duplicatePhases:0, repeatPlacements:0, phasesWithPending:0, completedWithPending:0, injected:{}, monitorReads:0, monitorHook, monitorRevisitsUnsupported:0, earlyMonitorTested:false, profileExercised:false, waits:[]};
  const schedule = (delay, msg, key, guard) => {
    const at = tick + Math.max(1, Math.round(delay * hz));
    const list = events.get(at) ?? []; list.push({msg,key,guard}); events.set(at,list);
  };
  function observe(out) {
    for (const m of out) {
      if (m.type === "phase") { if (phase === m.index) result.duplicatePhases++; else if (pending.size) result.phasesWithPending++; phase = m.index; }
      if (m.type === "activity_complete") { result.outcome = "complete"; result.completedWithPending = pending.size; }
      if (m.type === "ended" && result.outcome === "budget-ended") result.outcome = "ended-without-complete";
      if (m.type !== "rows") continue;
      for (const c of m.changes) {
        const {bundle,typeIndex:type_index} = c.item, row = bundle + ":" + type_index;
        const ref = {bundle,type_index}, s = c.state;
        const squad = "s:"+row;
        if(c.kind==="squad" && s.placed===false) { generation.delete(squad); pending.delete(pendingByRow.get(row)); continue; }
        if (c.kind === "squad" && s.placedAt !== undefined) {
          const epoch = "s:" + row + ":" + s.placedAt + ":" + s.wave;
          if (seen.has(epoch)) continue;
          seen.add(epoch); result.placements++;
          // Queued feedback from an earlier incarnation must never target its replacement.
          const prior=pendingByRow.get(row); if(prior) pending.delete(prior);
          const guard=renew(squad);
          if (placedRows.has(row)) result.repeatPlacements++; else placedRows.add(row);
          if (transports.has(row)) continue; // Like clientReporter: no synthetic alive, death or tally.
          pending.add(epoch); pendingByRow.set(row,epoch);
          if (profile === "unreported" && !omitted) { omitted = true; result.profileExercised=true; continue; }
          if (profile === "wipe" && !wipes.has(phase + ":" + row)) {
            wipes.add(phase + ":" + row); schedule(0.1,{type:"hard_wipe"});
          }
          if ((profile === "join" || profile === "leave") && !partyChanged) {
            partyChanged = true;
            schedule(1, {type:profile === "join" ? "player_joined" : "player_left",key:"1"});
            if (profile === "join") schedule(1.1,{type:"player_spawned",key:"1"});
          }
          const zeroFirst = profile === "zero-first" && !inverted;
          if (zeroFirst) { inverted = true; schedule(0.1,{type:"squad_alive",...ref,count:0},undefined,guard); }
          schedule(zeroFirst ? 0.2 : 0.1,{type:"squad_alive",...ref,count:1},undefined,guard);
          const after = profile === "slow" ? 600 : 2;
          schedule(after,{type:"squad_alive",...ref,count:0},epoch,guard);
          if (tally.has(row)) schedule(after,{type:"squad_tally",...ref,tally:s.roster ?? [s.bodies ?? 1]},epoch,guard);
        } else {
          let key, delay, msg, stream;
          if(c.kind==="cinematic" && !s.playing) { generation.delete("c:"+row); continue; }
          if(c.kind==="playerTrigger" && s.enabled===false) { generation.delete("t:"+row); seen.delete(triggerEpoch.get(row)); triggerEpoch.delete(row); continue; }
          if(c.kind==="object" && (s.present===false || s.interactable?.disabled===true)) { generation.delete("i:"+row); seen.delete("i:"+row); continue; }
          if (c.kind === "playerTrigger" && s.enabled) {
            stream="t:"+row; key = stream + ":" + s.armedAt; triggerEpoch.set(row,key); delay=1; msg={type:"trigger",...ref};
          } else if (c.kind === "object" && s.interactable && s.interactable.disabled !== true) {
            stream="i:"+row; key=stream; delay=profile === "console-late" ? 60 : 0.1; msg={type:"interactable",...ref,used:true,used_stamp:tick+1};
            if (profile === "console-never") { result.profileExercised=true; continue; }
          } else if (c.kind === "cinematic" && s.playing) {
            stream="c:"+row; key=stream+":"+s.playing.startedAt; delay=2; msg={type:"cinematic_finished",...ref};
          } else continue;
          if (!seen.has(key)) { seen.add(key); schedule(delay,msg,undefined,renew(stream)); }
        }
      }
    }
  }
  function input(msg) {
    result.injected[msg.type]=(result.injected[msg.type]??0)+1;
    observe(session.handle(msg));
  }
  input({type:"start"}); input({type:"player_spawned",key:"0"});
  if (profile === "leave") { input({type:"player_joined",key:"1"}); input({type:"player_spawned",key:"1"}); }
  if (profile === "early-walk") {
    if(options.earlyMonitor) {
      const ref=options.earlyMonitor;
      walked.add(ref.bundle+":"+ref.type_index);
      input({type:"player_monitor",...ref,count:1});
      schedule(0.1,{type:"player_monitor",...ref,count:0});
      result.earlyMonitorTested=true; result.profileExercised=true;
    } else if(triggers.length) input({type:"trigger",...triggers[0]});
  }
  for (tick=1; tick<=seconds*hz && result.outcome==="budget-ended"; tick++) {
    let due=events.get(tick)??[]; events.delete(tick);
    if (profile==="reverse") {
      // Reverse the order of simultaneous squad deaths, not alive/tally order for one squad.
      const bySquad=new Map();
      for (const e of due) if (e.key) (bySquad.get(e.key)??bySquad.set(e.key,[]).get(e.key)).push(e);
      due=[...due.filter(e=>!e.key),...[...bySquad.values()].reverse().flat()];
    }
    const deathsThisTick=new Set();
    for (const {msg,key,guard} of due) {
      if(guard && generation.get(guard[0])!==guard[1]) continue;
      if (msg.type==="squad_alive" && msg.count===0) {
        if(key) deathsThisTick.add(key);
        if((key && (profile==="fast" || profile==="slow")) ||
           (profile==="reverse" && deathsThisTick.size>1) || (profile==="zero-first" && !key)) result.profileExercised=true;
      }
      if((profile==="console-late" && msg.type==="interactable") ||
         (profile==="join" && msg.type==="player_joined") || (profile==="leave" && msg.type==="player_left")) result.profileExercised=true;
      if (msg.type==="hard_wipe") { result.profileExercised=true; events.clear(); seen.clear(); pending.clear(); walked.clear(); departed.clear(); repolled.clear(); monitorReads.clear(); generation.clear(); triggerEpoch.clear(); pendingByRow.clear(); input(msg); break; }
      if (key) pending.delete(key);
      if(msg.type==="player_monitor" && msg.count===0) departed.add(msg.bundle+":"+msg.type_index);
      input(msg);
      if (result.outcome!=="budget-ended") break;
    }
    if (result.outcome==="budget-ended") observe(session.handle({type:"tick",now:tick}));
    for(const [key,ref] of monitorReads) {
      if(walked.has(key)) {
        if(departed.has(key) && !repolled.has(key)) { repolled.add(key); result.monitorRevisitsUnsupported++; }
        continue;
      }
      walked.add(key); result.monitorReads++; options.onMonitor?.(ref);
      // One synthetic visit; not a position, route, pressure-plate solution or proof of arrival.
      schedule(1,{type:"player_monitor",...ref,count:1});
      schedule(2,{type:"player_monitor",...ref,count:0});
    }
    monitorReads.clear();
    result.ticks=tick;
  }
  if (result.outcome==="budget-ended") result.waits=session.runtime.debugSnapshot().threads
    .filter(t=>t.state!=="dead"&&t.waitingOn).map(t=>t.name).slice(0,8);
  if (result.outcome==="complete") {
    if (result.placements===0) result.outcome="complete-without-placements";
    else if (!result.profileExercised) result.outcome="complete-without-profile-condition";
  }
  return result;
}

export async function main(argv) {
  const opt=(k,d)=>argv.includes(k)?argv[argv.indexOf(k)+1]:d;
  const only=opt("--world"), p=opt("--profile"), seconds=Number(opt("--seconds",3600));
  if (!process.env.D1_BUNDLES_DIR) throw Error("D1_BUNDLES_DIR required: no silent fallback to stand-ins");
  if (p&&!profiles.includes(p)) throw Error("unknown profile");
  const worlds=worldsIn(ROOT).filter(w=>!only||w===only);
  if (!worlds.length) throw Error("no matching script world");
  const bs=await loadBullshcript(), incidents=IncidentTable.load();
  let hasContent=false, failed=false;
  for (const world of worlds) {
    const path=bundlesPathFor(world,{D1_BUNDLES_DIR:process.env.D1_BUNDLES_DIR});
    if (!path) { console.log(JSON.stringify({world,outcome:"no-content"})); continue; }
    let bundles,scripts;
    try {
      bundles=readBundlesFile(path);
      ({scripts}=synthesiseLifetimeBinders(ScriptSet.fromDir(bs.api,join(ROOT,world)),bundles));
      hasContent=true;
    } catch(e) { failed=true; console.log(JSON.stringify({world,outcome:"driver-or-load-error",error:e.message})); continue; }
    for (const profile of p?[p]:profiles) {
      try {
        const makeSession=()=>ActivitySession.create({activity:world,bs,bundles,emit:()=>{},incidents,phaseIndex:0,scripts});
        const session=await makeSession();
        if (session.loaded().compile_errors.length) throw Error("script compile error");
        let earlyMonitor;
        if(profile==="early-walk") {
          // Pick a real first monitored arrival from an independent baseline, not a same-named row.
          drive(await makeSession(),"fast",seconds,bundles,{onMonitor:ref=>{earlyMonitor??=ref;}});
        }
        console.log(JSON.stringify({world,...drive(session,profile,seconds,bundles,{earlyMonitor})}));
      } catch (e) {failed=true; console.log(JSON.stringify({world,profile,outcome:"driver-or-load-error",error:e.message}));}
    }
  }
  return failed || !hasContent ? 1 : 0;
}
if (process.argv[1]&&import.meta.url===pathToFileURL(resolve(process.argv[1])).href) process.exitCode=await main(process.argv.slice(2));
