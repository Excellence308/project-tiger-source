// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
import assert from "node:assert/strict";
import { it } from "node:test";
import { fnv1 } from "../tools/strike-gen/h.mjs";
import { drive } from "../tools/mission-player.mjs";

function encounter(profile, seconds=8) {
  const history=[];
  const row=(kind,i,state)=>({kind,item:{bundle:"a",typeIndex:i},state});
  const placed=()=>[{type:"phase",index:0},{type:"rows",changes:[
    row("squad",1,{placedAt:0,wave:0}),row("squad",2,{placedAt:0,wave:0}),
    row("object",3,{interactable:{disabled:false}}),row("playerTrigger",4,{enabled:true,armedAt:0})
  ]}];
  let t=0,dead=new Set(), used=false;
  const sess={tickHz:10,runtime:{debugSnapshot:()=>({threads:[{name:"fight",state:"waiting",waitingOn:"fight gate"}]})},
    handle(m) {
      if(m.type==="tick") t=m.now;
      else history.push({...m,t});
      if(m.type==="start") return placed();
      if(m.type==="hard_wipe"){dead.clear();used=false;return placed();}
      if(m.type==="interactable") used=true;
      if(m.type==="squad_alive"){if(m.count===0)dead.add(m.type_index);else dead.delete(m.type_index);}
      if(m.type==="tick"&&used&&dead.size===2) return [{type:"activity_complete"}];
      return [];
    }};
  return {result:drive(sess,profile,seconds,{bundles:[{bundle:"a",rows:[{typeId:29,typeIndex:4}]}]}),history};
}
it("the two deaths clear the fight by two seconds, in reversed order only on request",()=>{
  for(const [p,order] of [["fast",[1,2]],["reverse",[2,1]]]){
    const {result,history}=encounter(p);assert.equal(result.outcome,"complete");
    assert.equal(result.monitorHook,false);assert.equal(result.ticks,20);assert.equal(result.completedWithPending,0);
    assert.deepEqual(history.filter(m=>m.type==="squad_alive"&&m.count===0).map(m=>m.type_index),order);
  }
});
it("a slow party does not kill early, and silence is not an inferred kill",()=>{
  assert.equal(encounter("slow",599).result.outcome,"budget-ended");
  assert.equal(encounter("slow",601).result.ticks,6000);
  const {history,result}=encounter("unreported");
  assert.equal(result.outcome,"budget-ended");
  assert.deepEqual(result.waits,["fight"]);
  assert.equal(history.some(m=>m.type==="squad_alive"&&m.type_index===1),false);
});
it("the inverted input really sends zero before any positive report",()=>{
  assert.deepEqual(encounter("zero-first").history.filter(m=>m.type==="squad_alive"&&m.type_index===1).map(m=>m.count),[0,1,0]);
});
it("a console may be used late or never; early walking predates the first tick",()=>{
  assert.equal(encounter("console-late",61).result.ticks,600);
  assert.equal(encounter("console-never").result.injected.interactable,undefined);
  assert.equal(encounter("early-walk").history.find(m=>m.type==="trigger").t,0);
});
it("extra players join or leave and a wipe restarts with new input, not stale deaths",()=>{
  for(const [p,types] of [["join",["player_joined","player_spawned"]],["leave",["player_joined","player_spawned","player_left"]]])
    assert.deepEqual(encounter(p).history.filter(m=>m.key==="1").map(m=>m.type),types);
  const {result,history}=encounter("wipe");
  assert.equal(result.injected.hard_wipe,1);assert.equal(result.placements,4);
  assert.equal(result.outcome,"complete");assert.equal(result.ticks,21);
  assert.equal(history.filter(m=>m.type==="squad_alive"&&m.count===0).length,2);
});

it("uses a real script VM for the synthetic cinematic's first wait", async (t)=>{
  const {findBullshcript,loadBullshcript}=await import("../src/bullshcript.mjs");
  if(!findBullshcript()) return t.skip("no built BullShcript checkout");
  const {ScriptSet}=await import("../src/scripts.mjs");
  const {ActivitySession}=await import("../src/session.mjs");
  const {IncidentTable}=await import("../src/incidents.mjs");
  const {SYNTHETIC_FILES}=await import("./synthetic.mjs");
  const bs=await loadBullshcript(), scripts=new ScriptSet(bs.api,SYNTHETIC_FILES);
  const s=await ActivitySession.create({activity:"test_cine",bs,scripts,phaseIndex:0,incidents:new IncidentTable(),emit:()=>{}});
  assert.equal(s.loaded().compile_errors.length,0);
  const result=drive(s,"fast",30);
  assert.ok(result.injected.cinematic_finished>0);
  assert.equal(result.outcome,"complete-without-placements");
});

it("drops stale reports for disarmed, rearmed and replaced rows",()=>{
  const row=(kind,typeIndex,state)=>({kind,item:{bundle:1,typeIndex},state});
  let now=0; const reports=[];
  const sess={tickHz:10,runtime:{debugSnapshot:()=>({threads:[]})},handle(m){
    let cs=[];
    if(m.type==="start") cs=[row("object",1,{interactable:{disabled:false}}),row("object",4,{interactable:{disabled:false}}),
      row("playerTrigger",5,{enabled:true,armedAt:0}),row("cinematic",6,{playing:{startedAt:0}}),
      row("playerTrigger",2,{enabled:true,armedAt:0}),row("squad",3,{placedAt:0,wave:0})];
    else if(m.type==="tick"){
      now=m.now;
      if(now===3)cs=[row("object",1,{interactable:{disabled:true}}),row("object",4,{interactable:{disabled:true}}),
        row("playerTrigger",2,{enabled:false,armedAt:0}),row("playerTrigger",5,{enabled:false,armedAt:0}),row("cinematic",6,{playing:null})];
      if(now===4)cs=[row("object",1,{interactable:{disabled:false}}),row("playerTrigger",2,{enabled:true,armedAt:4})];
      if(now===10)cs=[row("squad",3,{placedAt:10,wave:1})];
    } else if(["trigger","interactable","squad_alive","cinematic_finished"].includes(m.type))reports.push([now+1,m.type,m.type_index,m.count]);
    return cs.length?[{type:"rows",changes:cs}]:[];
  }};
  drive(sess,"console-late",65,[]);
  assert.deepEqual(reports,[[1,"squad_alive",3,1],[11,"squad_alive",3,1],[14,"trigger",2,undefined],
    [30,"squad_alive",3,0],[604,"interactable",1,undefined]]);
});

it("a walk reaches the bound monitor through client counts; an early visit is not repeated after the objective",async t=>{
  const {findBullshcript,loadBullshcript}=await import("../src/bullshcript.mjs");
  if(!findBullshcript())return t.skip("no built BullShcript checkout");
  const {ScriptSet}=await import("../src/scripts.mjs");
  const {ActivitySession}=await import("../src/session.mjs");
  const {IncidentTable}=await import("../src/incidents.mjs");
  const {SYNTHETIC_FILES}=await import("./synthetic.mjs");
  const files=SYNTHETIC_FILES.map(f=>!f.path.endsWith("test_cine_mission1.esp")?f:{...f,
    text:"player_monitor arrival\n\nscript init(): pass\nscript complete(): pass\nscript main():\n    sleep(3)\n    sleep_until(arrival.test_any_inside())\n"});
  const bs=await loadBullshcript(), scripts=new ScriptSet(bs.api,files);
  const make=()=>ActivitySession.create({activity:"test_cine",bs,scripts,phaseIndex:0,incidents:new IncidentTable(),emit:()=>{}});
  let target;const fast=drive(await make(),"fast",30,[],{onMonitor:ref=>{target=ref;}});
  assert.deepEqual([fast.outcome,fast.monitorReads],["complete-without-placements",1]);assert.ok(fast.injected.player_monitor>=1);
  const early=drive(await make(),"early-walk",30,[],{earlyMonitor:target});
  assert.equal(early.monitorHook,true);assert.equal(early.monitorRevisitsUnsupported,1);
  assert.equal(early.earlyMonitorTested,true);assert.equal(early.injected.player_monitor,2);
  assert.equal(early.outcome,"budget-ended","left before the non-latching condition was polled");
});

it("a completed phase does not prove that every requested profile ran",()=>{
  const sess={tickHz:10,handle(m){
    if(m.type==="start")return [{type:"rows",changes:[{kind:"squad",item:{bundle:7,typeIndex:1},state:{placedAt:0,wave:0}}]}];
    if(m.type==="tick"&&m.now===30)return [{type:"activity_complete"}];
    return [];
  }};
  for(const p of ["reverse","console-never","console-late","early-walk","slow"]){
    const r=drive(sess,p,5,[]); assert.equal(r.outcome,"complete-without-profile-condition",p);
    assert.equal(r.profileExercised,false,p);
  }
  assert.equal(drive(sess,"fast",5,[]).outcome,"complete");
});

it("duplicate row updates are not new placements and transports receive no feedback",()=>{
  const row=i=>({kind:"squad",item:{bundle:7,typeIndex:i},state:{placedAt:0,wave:0}});
  const history=[];
  const sess={tickHz:10,handle(m){
    history.push(m);
    if(m.type==="start")return [{type:"rows",changes:[row(1),row(2)]}];
    if(m.type==="tick"&&m.now===3)return [{type:"rows",changes:[row(1),row(2)]}];
    if(m.type==="tick"&&m.now===30)return [{type:"activity_complete"}];
    return [];
  }};
  const r=drive(sess,"fast",5,[{bundle:7,rows:[
    {typeId:1,typeIndex:1,name:"example_skiff",memberNames:[fnv1("skiff")],importIdent:1},
    {typeId:1,typeIndex:2,name:"example_guard",memberNames:[fnv1("guard")],importIdent:2}]}]);
  assert.deepEqual([r.outcome,r.placements,r.repeatPlacements,r.completedWithPending],["complete",2,0,0]);
  assert.deepEqual(history.filter(m=>m.type.startsWith("squad_")).map(m=>[m.type,m.type_index,m.count]),
    [["squad_alive",2,1],["squad_alive",2,0],["squad_tally",2,undefined]]);
});

it("a wipe cancels even unguarded future monitor reports",()=>{
  class BoundInstance { invoke(){return false;} }
  const mon=new BoundInstance(); mon.types={PlayerMonitor:9}; mon.row={typeId:9,bundle:7,typeIndex:42};
  const history=[];
  const sess={bs:{BoundInstance},tickHz:10,handle(m){
    history.push(m);
    if(m.type==="tick"&&m.now===1)mon.invoke({method:"test_any_inside"});
    if(m.type==="tick"&&m.now===2)return [{type:"rows",changes:[{kind:"squad",item:{bundle:7,typeIndex:1},state:{placedAt:2,wave:0}}]}];
    if(m.type==="tick"&&m.now===30)return [{type:"activity_complete"}];
    return [];
  }};
  const r=drive(sess,"wipe",5,[]);
  assert.deepEqual([r.monitorReads,r.injected.hard_wipe,r.outcome],[1,1,"complete"]);
  assert.deepEqual(history.filter(m=>m.type==="player_monitor"),[]);
});

it("CLI fails on a missing export, unreadable content, and a rejected driver run",async t=>{
  const {findBullshcript}=await import("../src/bullshcript.mjs");
  if(!findBullshcript())return t.skip("no built BullShcript checkout");
  const {spawnSync}=await import("node:child_process");
  const {fileURLToPath}=await import("node:url");
  const {tmpdir}=await import("node:os");
  const {join}=await import("node:path");
  const {mkdtempSync,writeFileSync,rmSync}=await import("node:fs");
  const dir=mkdtempSync(join(tmpdir(),"mission-player-test-"));
  try {
    const world="act_cosmo_m0_5_hangar", file=join(dir,world+".json");
    const run=seconds=>spawnSync(process.execPath,[fileURLToPath(new URL("../tools/mission-player.mjs",import.meta.url)),
      "--world",world,"--profile","fast","--seconds",String(seconds)],{env:{...process.env,D1_BUNDLES_DIR:dir},encoding:"utf8",timeout:10000});
    let r=run(1);assert.equal(r.status,1);assert.equal(JSON.parse(r.stdout).outcome,"no-content");
    writeFileSync(file,"{");r=run(1);assert.equal(r.status,1);assert.equal(JSON.parse(r.stdout).outcome,"driver-or-load-error");
    writeFileSync(file,JSON.stringify({bundles:[]}));r=run(0);assert.equal(r.status,1);assert.equal(JSON.parse(r.stdout).outcome,"driver-or-load-error");
    assert.equal(JSON.parse(r.stdout).profile,"fast");
  } finally {rmSync(dir,{recursive:true,force:true});}
});
