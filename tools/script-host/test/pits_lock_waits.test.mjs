// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
import assert from "node:assert/strict";
import { test } from "node:test";
import { fileURLToPath } from "node:url";
import { findBullshcript, loadBullshcript } from "../src/bullshcript.mjs";
import { IncidentTable } from "../src/incidents.mjs";
import { ScriptSet, synthesiseLifetimeBinders } from "../src/scripts.mjs";
import { ActivitySession, bundlesPathFor, readBundlesFile } from "../src/session.mjs";

const world = "moon_portal_2";
const folder = fileURLToPath(new URL("../../../ps4/scripts/56578/moon_portal_2/", import.meta.url));
const skip = !findBullshcript() ? "built compiler unavailable" : !bundlesPathFor(world) ? "world content export unavailable" : false;
async function scan(phaseIndex = 1) {
  const bs = await loadBullshcript();
  const bundles = readBundlesFile(bundlesPathFor(world));
  const {scripts} = synthesiseLifetimeBinders(ScriptSet.fromDir(bs.api, folder), bundles);
  const s = await ActivitySession.create({activity:world, phaseIndex, bs, bundles, scripts, emit:()=>{}, incidents:IncidentTable.load()});
  assert.deepEqual(s.loaded().compile_errors, []);
  const site = bundles.bundles.find(x=>x.rows.some(r=>r.name==="sq_wave_rear01"));
  const squads = new Map(site.rows.filter(r=>r.typeId===s.types.Squad).map(r=>[r.typeIndex,r.name]));
  const placed = new Set(), phases = [];
  function send(msg) {
    for (const m of s.handle(msg)) {
      if (m.type==="phase") phases.push(m.name);
      if (m.type==="rows") for(const c of m.changes)
        if(c.kind==="squad"&&c.item.bundle===site.bundle&&c.state.placedAt!==undefined&&c.state.placed!==false) placed.add(squads.get(c.item.typeIndex));
    }
  }
  send({type:"start"}); send({type:"player_spawned",key:"0"});
  let now=0;
  function tick(seconds){for(let i=0;i<seconds*s.tickHz;i++)send({type:"tick",now:++now});}
  function until(name){for(let i=0;!placed.has(name)&&i<240;i++)tick(1);assert.ok(placed.has(name),"expected "+name);}
  function report(name,count){const r=site.rows.find(r=>r.name===name);send({type:"squad_alive",bundle:site.bundle,type_index:r.typeIndex,count});}
  function trigger(name){const b=bundles.bundles.find(x=>x.rows.some(r=>r.name===name));send({type:"trigger",bundle:b.bundle,type_index:b.rows.find(r=>r.name===name).typeIndex});}
  return {tick,until,report,placed,phases,send,trigger};
}
test("Summoning Pits: a reported defender holds each lock; missing companions can carry", {skip}, async()=>{
  const {tick,until,report,placed,phases}=await scan();
  for(const [held,next] of [["sq_wave_left01","sq_wave_right01"],["sq_wave_right01","sq_wave_rear01"],["sq_wave_rear01","sq_wave_boss"]]){
    until(held); report(held,1); tick(200); // a lone one who does nothing is let go after 240 s
    assert.ok(!placed.has(next),held+" still standing: "+next+" must wait");
    report(held,0); until(next);
  }
  report("sq_wave_boss",1); tick(240);
  assert.equal(phases.at(-1),"phase01","third lock still held");
  report("sq_wave_boss",0); tick(60);
  assert.equal(phases.at(-1),"phase02");
});
test("Summoning Pits: no reports cannot authorize the scan waves, including after a wipe", {skip}, async()=>{
  const {tick,until,placed,send,report}=await scan();
  until("sq_wave_left01"); tick(320);
  assert.ok(!placed.has("sq_wave_left_sustain01"),"no combat report yet");
  report("sq_wave_left01",1); send({type:"hard_wipe"}); placed.clear();
  until("sq_wave_left01"); tick(320);
  assert.ok(!placed.has("sq_wave_right01"),"new scan needs its own combat reports");
  report("sq_wave_left01",1); tick(2); report("sq_wave_left01",0); until("sq_wave_right01");
});
test("Summoning Pits: a silent doorway to the lower citadel does not hold the walk", {skip}, async()=>{
  const {tick,phases,trigger}=await scan(2);
  tick(400);
  assert.equal(phases.at(-1),"phase02","nobody has walked yet");
  trigger("pt_ogreroar01"); tick(60);
  assert.equal(phases.at(-1),"phase02","the second roar is still ahead");
  trigger("pt_ogreroar02"); tick(60);
  assert.equal(phases.at(-1),"phase03","the doorway itself was never reported");
  trigger("phase03.pf_tv_wormway_entrance._player_trigger"); tick(40);
  assert.equal(phases.at(-1),"phase04");
});
test("Summoning Pits: a party back between the two roars after a wipe still gets on", {skip}, async()=>{
  const {tick,phases,trigger,send}=await scan(2);
  tick(20); trigger("pt_ogreroar01"); tick(5); send({type:"hard_wipe"}); tick(40);
  trigger("pt_ogreroar02"); tick(60);
  assert.equal(phases.at(-1),"phase03");
});
