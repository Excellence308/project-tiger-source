# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\mission_destroyer\mission_destroyer\bundle_b3cdc348.es
#
# The block: the bundle 0xb3cdc348 (slice set 0; no name found for it). Written: the squads one
# run of the live capture shows change after the party enters slice 0, in that order (the
# summoners, the mezzanine squads, the shadows, the first sentries, the hounds 3 to 6, the third
# and the fifth and sixth sentries, the Kraken, the swarm squads one after another, then the
# Kraken's adds), and the bubbling tar object. The split into the three groups the phases place is
# ours. Not written: the first two hounds, the seventh and eighth, the fourth sentry, the carry
# prefab and its filter, the stun and immune hop-ons and filters, the monitors, the triggers, the
# sentry alert tasks, the objectives and the ultra ogre performance: one run of the live capture
# does not show them change, or the language has no verb for them.

@activity_bundle(0xb3cdc348)
bool recon_done = false
bool contain_done = false
bool kraken_done = false
object bubbling_tar
squad kraken_squad
squad swarm_s01_squad
squad swarm_s02_squad
squad swarm_s03_squad
squad swarm_s04_squad
squad swarm_s05_squad
squad swarm_s06_squad
squad swarm_s07_squad
squad swarm_s08_squad
squad swarm_s09_squad
squad swarm_s10_squad
squad swarm_s11_squad
squad swarm_s12_squad
squad swarm_s13_squad
squad swarm_s14_squad
squad swarm_s15_squad
squad swarm_s16_squad
squad swarm_s17_squad
squad swarm_s18_squad
squad swarm_s19_squad
squad swarm_s20_squad
squad summoner1_squad
squad summoner2_squad
squad summoner3_squad
squad mezzanine1_squad
squad mezzanine2_squad
squad shadow1_squad
squad shadow2_squad
squad shadow3_squad
squad sentry1_squad
squad sentry2_squad
squad hound3_squad
squad hound4_squad
squad hound5_squad
squad hound6_squad
squad sentry3_squad
squad sentry5_squad
squad sentry6_squad
squad kraken_add1_squad
squad kraken_add2_squad
squad kraken_add3_squad
squad kraken_add4_squad
squad kraken_add5_squad
squad kraken_add6_squad
squad kraken_add7_squad
squad kraken_add8_squad
mission_destroyer_squadwait cw_0
mission_destroyer_squadwait cw_1
mission_destroyer_squadwait cw_2
mission_destroyer_squadwait cw_3
mission_destroyer_squadwait cw_4
mission_destroyer_squadwait cw_5
mission_destroyer_squadwait cw_6
mission_destroyer_squadwait cw_7
mission_destroyer_squadwait cw_8
mission_destroyer_squadwait cw_9
mission_destroyer_squadwait cw_10
mission_destroyer_squadwait cw_11
mission_destroyer_squadwait cw_12
mission_destroyer_squadwait cw_13
mission_destroyer_squadwait cw_14
mission_destroyer_squadwait cw_15
mission_destroyer_squadwait cw_16
mission_destroyer_squadwait cw_17
mission_destroyer_squadwait cw_18
mission_destroyer_squadwait cw_19
mission_destroyer_squadwait cw_20
mission_destroyer_squadwait cw_21
mission_destroyer_squadwait cw_22
mission_destroyer_squadwait cw_23
mission_destroyer_squadwait cw_24
mission_destroyer_squadwait cw_25
mission_destroyer_squadwait cw_26
mission_destroyer_squadwait cw_27
mission_destroyer_squadwait cw_28
mission_destroyer_squadwait cw_29
mission_destroyer_squadwait cw_30
mission_destroyer_squadwait cw_31
mission_destroyer_squadwait cw_32
mission_destroyer_squadwait cw_33
mission_destroyer_squadwait cw_34
mission_destroyer_squadwait cw_35
mission_destroyer_squadwait cw_36
mission_destroyer_squadwait cw_37
mission_destroyer_squadwait cw_38
mission_destroyer_squadwait cw_39
mission_destroyer_squadwait cw_40
mission_destroyer_squadwait cw_41
mission_destroyer_squadwait cw_42
mission_destroyer_squadwait cw_43
mission_destroyer_squadwait cw_44
mission_destroyer_squadwait cw_45
encounter_handle bundle_eb839ccf  # recorded sequences

# Ours: the next group comes when 2 or fewer of this one are left (see tools/strike-gen/waves.mjs). A squad counts once reported.
def squads_low(squads, groups, n):
    ok = true
    left = 0
    for sq in squads:
        if not squad_gone(sq):
            if not sq.was_reported_alive():
                ok = false
            left = left + sq.alive_count()
    for group in groups:
        for sq in group:
            if not squad_gone(sq):
                if not sq.was_reported_alive():
                    ok = false
                left = left + sq.alive_count()
    return ok and left <= n

def arm_squad(sq):
    pass

# The wait on a squad (ours, see mission_destroyer_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == summoner1_squad:
        cw_0.mark()
    if sq == summoner2_squad:
        cw_1.mark()
    if sq == summoner3_squad:
        cw_2.mark()
    if sq == mezzanine1_squad:
        cw_3.mark()
    if sq == mezzanine2_squad:
        cw_4.mark()
    if sq == shadow1_squad:
        cw_5.mark()
    if sq == shadow2_squad:
        cw_6.mark()
    if sq == shadow3_squad:
        cw_7.mark()
    if sq == sentry1_squad:
        cw_8.mark()
    if sq == sentry2_squad:
        cw_9.mark()
    if sq == hound3_squad:
        cw_10.mark()
    if sq == hound4_squad:
        cw_11.mark()
    if sq == hound5_squad:
        cw_12.mark()
    if sq == hound6_squad:
        cw_13.mark()
    if sq == sentry3_squad:
        cw_14.mark()
    if sq == sentry5_squad:
        cw_15.mark()
    if sq == sentry6_squad:
        cw_16.mark()
    if sq == swarm_s01_squad:
        cw_17.mark()
    if sq == swarm_s02_squad:
        cw_18.mark()
    if sq == swarm_s03_squad:
        cw_19.mark()
    if sq == swarm_s04_squad:
        cw_20.mark()
    if sq == swarm_s05_squad:
        cw_21.mark()
    if sq == swarm_s06_squad:
        cw_22.mark()
    if sq == swarm_s07_squad:
        cw_23.mark()
    if sq == swarm_s08_squad:
        cw_24.mark()
    if sq == swarm_s09_squad:
        cw_25.mark()
    if sq == swarm_s10_squad:
        cw_26.mark()
    if sq == swarm_s11_squad:
        cw_27.mark()
    if sq == swarm_s12_squad:
        cw_28.mark()
    if sq == swarm_s13_squad:
        cw_29.mark()
    if sq == swarm_s14_squad:
        cw_30.mark()
    if sq == swarm_s15_squad:
        cw_31.mark()
    if sq == swarm_s16_squad:
        cw_32.mark()
    if sq == swarm_s17_squad:
        cw_33.mark()
    if sq == swarm_s18_squad:
        cw_34.mark()
    if sq == swarm_s19_squad:
        cw_35.mark()
    if sq == swarm_s20_squad:
        cw_36.mark()
    if sq == kraken_add1_squad:
        cw_37.mark()
    if sq == kraken_add2_squad:
        cw_38.mark()
    if sq == kraken_add3_squad:
        cw_39.mark()
    if sq == kraken_add4_squad:
        cw_40.mark()
    if sq == kraken_add5_squad:
        cw_41.mark()
    if sq == kraken_add6_squad:
        cw_42.mark()
    if sq == kraken_add7_squad:
        cw_43.mark()
    if sq == kraken_add8_squad:
        cw_44.mark()
    if sq == kraken_squad:
        cw_45.mark()
    pass

def squad_gone(sq):
    if sq == summoner1_squad:
        return cw_0.gone(summoner1_squad, "summoner1_squad", false, "")
    if sq == summoner2_squad:
        return cw_1.gone(summoner2_squad, "summoner2_squad", false, "")
    if sq == summoner3_squad:
        return cw_2.gone(summoner3_squad, "summoner3_squad", false, "")
    if sq == mezzanine1_squad:
        return cw_3.gone(mezzanine1_squad, "mezzanine1_squad", false, "")
    if sq == mezzanine2_squad:
        return cw_4.gone(mezzanine2_squad, "mezzanine2_squad", false, "")
    if sq == shadow1_squad:
        return cw_5.gone(shadow1_squad, "shadow1_squad", false, "")
    if sq == shadow2_squad:
        return cw_6.gone(shadow2_squad, "shadow2_squad", false, "")
    if sq == shadow3_squad:
        return cw_7.gone(shadow3_squad, "shadow3_squad", false, "")
    if sq == sentry1_squad:
        return cw_8.gone(sentry1_squad, "sentry1_squad", false, "")
    if sq == sentry2_squad:
        return cw_9.gone(sentry2_squad, "sentry2_squad", false, "")
    if sq == hound3_squad:
        return cw_10.gone(hound3_squad, "hound3_squad", false, "")
    if sq == hound4_squad:
        return cw_11.gone(hound4_squad, "hound4_squad", false, "")
    if sq == hound5_squad:
        return cw_12.gone(hound5_squad, "hound5_squad", false, "")
    if sq == hound6_squad:
        return cw_13.gone(hound6_squad, "hound6_squad", false, "")
    if sq == sentry3_squad:
        return cw_14.gone(sentry3_squad, "sentry3_squad", false, "")
    if sq == sentry5_squad:
        return cw_15.gone(sentry5_squad, "sentry5_squad", false, "")
    if sq == sentry6_squad:
        return cw_16.gone(sentry6_squad, "sentry6_squad", false, "")
    if sq == swarm_s01_squad:
        return cw_17.gone(swarm_s01_squad, "swarm_s01_squad", false, "")
    if sq == swarm_s02_squad:
        return cw_18.gone(swarm_s02_squad, "swarm_s02_squad", false, "")
    if sq == swarm_s03_squad:
        return cw_19.gone(swarm_s03_squad, "swarm_s03_squad", false, "")
    if sq == swarm_s04_squad:
        return cw_20.gone(swarm_s04_squad, "swarm_s04_squad", false, "")
    if sq == swarm_s05_squad:
        return cw_21.gone(swarm_s05_squad, "swarm_s05_squad", false, "")
    if sq == swarm_s06_squad:
        return cw_22.gone(swarm_s06_squad, "swarm_s06_squad", false, "")
    if sq == swarm_s07_squad:
        return cw_23.gone(swarm_s07_squad, "swarm_s07_squad", false, "")
    if sq == swarm_s08_squad:
        return cw_24.gone(swarm_s08_squad, "swarm_s08_squad", false, "")
    if sq == swarm_s09_squad:
        return cw_25.gone(swarm_s09_squad, "swarm_s09_squad", false, "")
    if sq == swarm_s10_squad:
        return cw_26.gone(swarm_s10_squad, "swarm_s10_squad", false, "")
    if sq == swarm_s11_squad:
        return cw_27.gone(swarm_s11_squad, "swarm_s11_squad", false, "")
    if sq == swarm_s12_squad:
        return cw_28.gone(swarm_s12_squad, "swarm_s12_squad", false, "")
    if sq == swarm_s13_squad:
        return cw_29.gone(swarm_s13_squad, "swarm_s13_squad", false, "")
    if sq == swarm_s14_squad:
        return cw_30.gone(swarm_s14_squad, "swarm_s14_squad", false, "")
    if sq == swarm_s15_squad:
        return cw_31.gone(swarm_s15_squad, "swarm_s15_squad", false, "")
    if sq == swarm_s16_squad:
        return cw_32.gone(swarm_s16_squad, "swarm_s16_squad", false, "")
    if sq == swarm_s17_squad:
        return cw_33.gone(swarm_s17_squad, "swarm_s17_squad", false, "")
    if sq == swarm_s18_squad:
        return cw_34.gone(swarm_s18_squad, "swarm_s18_squad", false, "")
    if sq == swarm_s19_squad:
        return cw_35.gone(swarm_s19_squad, "swarm_s19_squad", false, "")
    if sq == swarm_s20_squad:
        return cw_36.gone(swarm_s20_squad, "swarm_s20_squad", false, "")
    if sq == kraken_add1_squad:
        return cw_37.gone(kraken_add1_squad, "kraken_add1_squad", false, "")
    if sq == kraken_add2_squad:
        return cw_38.gone(kraken_add2_squad, "kraken_add2_squad", false, "")
    if sq == kraken_add3_squad:
        return cw_39.gone(kraken_add3_squad, "kraken_add3_squad", false, "")
    if sq == kraken_add4_squad:
        return cw_40.gone(kraken_add4_squad, "kraken_add4_squad", false, "")
    if sq == kraken_add5_squad:
        return cw_41.gone(kraken_add5_squad, "kraken_add5_squad", false, "")
    if sq == kraken_add6_squad:
        return cw_42.gone(kraken_add6_squad, "kraken_add6_squad", false, "")
    if sq == kraken_add7_squad:
        return cw_43.gone(kraken_add7_squad, "kraken_add7_squad", true, "in the last fight of this world, before its end")
    if sq == kraken_add8_squad:
        return cw_44.gone(kraken_add8_squad, "kraken_add8_squad", true, "in the last fight of this world, before its end")
    if sq == kraken_squad:
        return cw_45.gone(kraken_squad, "kraken_squad", true, "in the last fight of this world, before its end")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(summoner1_squad, "summoner1_squad", false, "") or held
        held = cw_1.observe(summoner2_squad, "summoner2_squad", false, "") or held
        held = cw_2.observe(summoner3_squad, "summoner3_squad", false, "") or held
        held = cw_3.observe(mezzanine1_squad, "mezzanine1_squad", false, "") or held
        held = cw_4.observe(mezzanine2_squad, "mezzanine2_squad", false, "") or held
        held = cw_5.observe(shadow1_squad, "shadow1_squad", false, "") or held
        held = cw_6.observe(shadow2_squad, "shadow2_squad", false, "") or held
        held = cw_7.observe(shadow3_squad, "shadow3_squad", false, "") or held
        held = cw_8.observe(sentry1_squad, "sentry1_squad", false, "") or held
        held = cw_9.observe(sentry2_squad, "sentry2_squad", false, "") or held
        held = cw_10.observe(hound3_squad, "hound3_squad", false, "") or held
        held = cw_11.observe(hound4_squad, "hound4_squad", false, "") or held
        held = cw_12.observe(hound5_squad, "hound5_squad", false, "") or held
        held = cw_13.observe(hound6_squad, "hound6_squad", false, "") or held
        held = cw_14.observe(sentry3_squad, "sentry3_squad", false, "") or held
        held = cw_15.observe(sentry5_squad, "sentry5_squad", false, "") or held
        held = cw_16.observe(sentry6_squad, "sentry6_squad", false, "") or held
        held = cw_17.observe(swarm_s01_squad, "swarm_s01_squad", false, "") or held
        held = cw_18.observe(swarm_s02_squad, "swarm_s02_squad", false, "") or held
        held = cw_19.observe(swarm_s03_squad, "swarm_s03_squad", false, "") or held
        held = cw_20.observe(swarm_s04_squad, "swarm_s04_squad", false, "") or held
        held = cw_21.observe(swarm_s05_squad, "swarm_s05_squad", false, "") or held
        held = cw_22.observe(swarm_s06_squad, "swarm_s06_squad", false, "") or held
        held = cw_23.observe(swarm_s07_squad, "swarm_s07_squad", false, "") or held
        held = cw_24.observe(swarm_s08_squad, "swarm_s08_squad", false, "") or held
        held = cw_25.observe(swarm_s09_squad, "swarm_s09_squad", false, "") or held
        held = cw_26.observe(swarm_s10_squad, "swarm_s10_squad", false, "") or held
        held = cw_27.observe(swarm_s11_squad, "swarm_s11_squad", false, "") or held
        held = cw_28.observe(swarm_s12_squad, "swarm_s12_squad", false, "") or held
        held = cw_29.observe(swarm_s13_squad, "swarm_s13_squad", false, "") or held
        held = cw_30.observe(swarm_s14_squad, "swarm_s14_squad", false, "") or held
        held = cw_31.observe(swarm_s15_squad, "swarm_s15_squad", false, "") or held
        held = cw_32.observe(swarm_s16_squad, "swarm_s16_squad", false, "") or held
        held = cw_33.observe(swarm_s17_squad, "swarm_s17_squad", false, "") or held
        held = cw_34.observe(swarm_s18_squad, "swarm_s18_squad", false, "") or held
        held = cw_35.observe(swarm_s19_squad, "swarm_s19_squad", false, "") or held
        held = cw_36.observe(swarm_s20_squad, "swarm_s20_squad", false, "") or held
        held = cw_37.observe(kraken_add1_squad, "kraken_add1_squad", false, "") or held
        held = cw_38.observe(kraken_add2_squad, "kraken_add2_squad", false, "") or held
        held = cw_39.observe(kraken_add3_squad, "kraken_add3_squad", false, "") or held
        held = cw_40.observe(kraken_add4_squad, "kraken_add4_squad", false, "") or held
        held = cw_41.observe(kraken_add5_squad, "kraken_add5_squad", false, "") or held
        held = cw_42.observe(kraken_add6_squad, "kraken_add6_squad", false, "") or held
        held = cw_43.observe(kraken_add7_squad, "kraken_add7_squad", true, "in the last fight of this world, before its end") or held
        held = cw_44.observe(kraken_add8_squad, "kraken_add8_squad", true, "in the last fight of this world, before its end") or held
        held = cw_45.observe(kraken_squad, "kraken_squad", true, "in the last fight of this world, before its end") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("mission_destroyer: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending() or cw_9.pending() or cw_10.pending() or cw_11.pending() or cw_12.pending() or cw_13.pending() or cw_14.pending() or cw_15.pending() or cw_16.pending() or cw_17.pending() or cw_18.pending() or cw_19.pending() or cw_20.pending() or cw_21.pending() or cw_22.pending() or cw_23.pending() or cw_24.pending() or cw_25.pending() or cw_26.pending() or cw_27.pending() or cw_28.pending() or cw_29.pending() or cw_30.pending() or cw_31.pending() or cw_32.pending() or cw_33.pending() or cw_34.pending() or cw_35.pending() or cw_36.pending() or cw_37.pending() or cw_38.pending() or cw_39.pending() or cw_40.pending() or cw_41.pending() or cw_42.pending() or cw_43.pending() or cw_44.pending():
            if idle_after([summoner1_squad, summoner2_squad, summoner3_squad, mezzanine1_squad, mezzanine2_squad, shadow1_squad, shadow2_squad, shadow3_squad, sentry1_squad, sentry2_squad, hound3_squad, hound4_squad, hound5_squad, hound6_squad, sentry3_squad, sentry5_squad, sentry6_squad, swarm_s01_squad, swarm_s02_squad, swarm_s03_squad, swarm_s04_squad, swarm_s05_squad, swarm_s06_squad, swarm_s07_squad, swarm_s08_squad, swarm_s09_squad, swarm_s10_squad, swarm_s11_squad, swarm_s12_squad, swarm_s13_squad, swarm_s14_squad, swarm_s15_squad, swarm_s16_squad, swarm_s17_squad, swarm_s18_squad, swarm_s19_squad, swarm_s20_squad, kraken_add1_squad, kraken_add2_squad, kraken_add3_squad, kraken_add4_squad, kraken_add5_squad, kraken_add6_squad, kraken_add7_squad, kraken_add8_squad, kraken_squad], []) > 0:
                cw_0.give_up("summoner1_squad", summoner1_squad, true)
                cw_1.give_up("summoner2_squad", summoner2_squad, true)
                cw_2.give_up("summoner3_squad", summoner3_squad, true)
                cw_3.give_up("mezzanine1_squad", mezzanine1_squad, true)
                cw_4.give_up("mezzanine2_squad", mezzanine2_squad, true)
                cw_5.give_up("shadow1_squad", shadow1_squad, true)
                cw_6.give_up("shadow2_squad", shadow2_squad, true)
                cw_7.give_up("shadow3_squad", shadow3_squad, true)
                cw_8.give_up("sentry1_squad", sentry1_squad, false)
                cw_9.give_up("sentry2_squad", sentry2_squad, false)
                cw_10.give_up("hound3_squad", hound3_squad, true)
                cw_11.give_up("hound4_squad", hound4_squad, true)
                cw_12.give_up("hound5_squad", hound5_squad, true)
                cw_13.give_up("hound6_squad", hound6_squad, true)
                cw_14.give_up("sentry3_squad", sentry3_squad, false)
                cw_15.give_up("sentry5_squad", sentry5_squad, false)
                cw_16.give_up("sentry6_squad", sentry6_squad, false)
                cw_17.give_up("swarm_s01_squad", swarm_s01_squad, true)
                cw_18.give_up("swarm_s02_squad", swarm_s02_squad, true)
                cw_19.give_up("swarm_s03_squad", swarm_s03_squad, true)
                cw_20.give_up("swarm_s04_squad", swarm_s04_squad, true)
                cw_21.give_up("swarm_s05_squad", swarm_s05_squad, true)
                cw_22.give_up("swarm_s06_squad", swarm_s06_squad, true)
                cw_23.give_up("swarm_s07_squad", swarm_s07_squad, true)
                cw_24.give_up("swarm_s08_squad", swarm_s08_squad, true)
                cw_25.give_up("swarm_s09_squad", swarm_s09_squad, true)
                cw_26.give_up("swarm_s10_squad", swarm_s10_squad, true)
                cw_27.give_up("swarm_s11_squad", swarm_s11_squad, true)
                cw_28.give_up("swarm_s12_squad", swarm_s12_squad, true)
                cw_29.give_up("swarm_s13_squad", swarm_s13_squad, true)
                cw_30.give_up("swarm_s14_squad", swarm_s14_squad, true)
                cw_31.give_up("swarm_s15_squad", swarm_s15_squad, true)
                cw_32.give_up("swarm_s16_squad", swarm_s16_squad, true)
                cw_33.give_up("swarm_s17_squad", swarm_s17_squad, true)
                cw_34.give_up("swarm_s18_squad", swarm_s18_squad, true)
                cw_35.give_up("swarm_s19_squad", swarm_s19_squad, true)
                cw_36.give_up("swarm_s20_squad", swarm_s20_squad, true)
                cw_37.give_up("kraken_add1_squad", kraken_add1_squad, true)
                cw_38.give_up("kraken_add2_squad", kraken_add2_squad, true)
                cw_39.give_up("kraken_add3_squad", kraken_add3_squad, true)
                cw_40.give_up("kraken_add4_squad", kraken_add4_squad, true)
                cw_41.give_up("kraken_add5_squad", kraken_add5_squad, true)
                cw_42.give_up("kraken_add6_squad", kraken_add6_squad, true)
                cw_43.give_up("kraken_add7_squad", kraken_add7_squad, true)
                cw_44.give_up("kraken_add8_squad", kraken_add8_squad, true)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == summoner1_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == summoner2_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == summoner3_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == mezzanine1_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == mezzanine2_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == shadow1_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == shadow2_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == shadow3_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == hound3_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == hound4_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == hound5_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == hound6_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == swarm_s01_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == swarm_s02_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == swarm_s03_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == swarm_s04_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == swarm_s05_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == swarm_s06_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == swarm_s07_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == swarm_s08_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == swarm_s09_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == swarm_s10_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == swarm_s11_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == swarm_s12_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == swarm_s13_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == swarm_s14_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == swarm_s15_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == swarm_s16_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == swarm_s17_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == swarm_s18_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == swarm_s19_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == swarm_s20_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == kraken_add1_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == kraken_add2_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == kraken_add3_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == kraken_add4_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == kraken_add5_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == kraken_add6_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == kraken_add7_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == kraken_add8_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    return false

def lone_up(squads, groups):
    for sq in squads:
        if lone(sq):
            return true
    for group in groups:
        for sq in group:
            if lone(sq):
                return true
    return false

# Ours: a fight that had a clock before, or the last fight of the world (never its boss), also goes on once nothing in it has changed for
# 180 s (no loss, no new body, no new squad; 240 s with one body left) while the party was in the area with nobody down
def squad_still(sq):
    if sq == summoner1_squad:
        return cw_0.still_for()
    if sq == summoner2_squad:
        return cw_1.still_for()
    if sq == summoner3_squad:
        return cw_2.still_for()
    if sq == mezzanine1_squad:
        return cw_3.still_for()
    if sq == mezzanine2_squad:
        return cw_4.still_for()
    if sq == shadow1_squad:
        return cw_5.still_for()
    if sq == shadow2_squad:
        return cw_6.still_for()
    if sq == shadow3_squad:
        return cw_7.still_for()
    if sq == sentry1_squad:
        return cw_8.still_for()
    if sq == sentry2_squad:
        return cw_9.still_for()
    if sq == hound3_squad:
        return cw_10.still_for()
    if sq == hound4_squad:
        return cw_11.still_for()
    if sq == hound5_squad:
        return cw_12.still_for()
    if sq == hound6_squad:
        return cw_13.still_for()
    if sq == sentry3_squad:
        return cw_14.still_for()
    if sq == sentry5_squad:
        return cw_15.still_for()
    if sq == sentry6_squad:
        return cw_16.still_for()
    if sq == swarm_s01_squad:
        return cw_17.still_for()
    if sq == swarm_s02_squad:
        return cw_18.still_for()
    if sq == swarm_s03_squad:
        return cw_19.still_for()
    if sq == swarm_s04_squad:
        return cw_20.still_for()
    if sq == swarm_s05_squad:
        return cw_21.still_for()
    if sq == swarm_s06_squad:
        return cw_22.still_for()
    if sq == swarm_s07_squad:
        return cw_23.still_for()
    if sq == swarm_s08_squad:
        return cw_24.still_for()
    if sq == swarm_s09_squad:
        return cw_25.still_for()
    if sq == swarm_s10_squad:
        return cw_26.still_for()
    if sq == swarm_s11_squad:
        return cw_27.still_for()
    if sq == swarm_s12_squad:
        return cw_28.still_for()
    if sq == swarm_s13_squad:
        return cw_29.still_for()
    if sq == swarm_s14_squad:
        return cw_30.still_for()
    if sq == swarm_s15_squad:
        return cw_31.still_for()
    if sq == swarm_s16_squad:
        return cw_32.still_for()
    if sq == swarm_s17_squad:
        return cw_33.still_for()
    if sq == swarm_s18_squad:
        return cw_34.still_for()
    if sq == swarm_s19_squad:
        return cw_35.still_for()
    if sq == swarm_s20_squad:
        return cw_36.still_for()
    if sq == kraken_add1_squad:
        return cw_37.still_for()
    if sq == kraken_add2_squad:
        return cw_38.still_for()
    if sq == kraken_add3_squad:
        return cw_39.still_for()
    if sq == kraken_add4_squad:
        return cw_40.still_for()
    if sq == kraken_add5_squad:
        return cw_41.still_for()
    if sq == kraken_add6_squad:
        return cw_42.still_for()
    if sq == kraken_add7_squad:
        return cw_43.still_for()
    if sq == kraken_add8_squad:
        return cw_44.still_for()
    if sq == kraken_squad:
        return cw_45.still_for()
    return -1

# the seconds without a change after which this fight counts as idle, once it has had them; 0 before
def idle_after(squads, groups):
    least = -1
    left = 0
    for sq in squads:
        v = squad_still(sq)
        if v >= 0 and (least < 0 or v < least):
            least = v
        if v >= 0 and v < 180:
            return 0
        if v >= 0 and sq.was_reported_alive():
            left = left + sq.alive_count()
    for group in groups:
        for sq in group:
            v = squad_still(sq)
            if v >= 0 and (least < 0 or v < least):
                least = v
            if v >= 0 and v < 180:
                return 0
            if v >= 0 and sq.was_reported_alive():
                left = left + sq.alive_count()
    if left != 1 and least >= 180:
        return 180
    if least >= 240:
        return 240
    return 0

def place_group(squads):
    for sq in squads:
        arm_squad(sq)
        carry_mark(sq)
        sq.place()

def place_arrays(groups):
    for group in groups:
        for sq in group:
            arm_squad(sq)
            carry_mark(sq)
            sq.place()

def place_squads(squads, groups):
    place_group(squads)
    place_arrays(groups)

def group_dead(squads):
    ok = true
    for sq in squads:
        if not squad_gone(sq):
            ok = false
    return ok

def arrays_dead(groups):
    ok = true
    for group in groups:
        for sq in group:
            if not squad_gone(sq):
                ok = false
    return ok

def squads_dead(squads, groups):
    a = group_dead(squads)
    b = arrays_dead(groups)
    return a and b

# Place a group (single squads and arrays of squads) and wait for it to be dead.
def fight(squads, groups):
    place_squads(squads, groups)
    sleep_until(squads_dead(squads, groups))

# A boss killed before it is seen standing must not hang the phase: wait
# briefly for it to stand, then for it to fall.
def wait_fall(boss):
    sleep_until_timeout(boss.is_alive(), 30)  # open value: ours
    sleep_until(not boss.is_alive())

def begin_recon():
    sc_recon.wake()

# The squads in the order one run of the live capture shows them change; the placement and the wait between steps are ours, the order is capture.
script sc_recon():
    place_squads([summoner1_squad, summoner2_squad, summoner3_squad], [])
    place_group([mezzanine1_squad, mezzanine2_squad])
    sleep_until(squads_dead([summoner1_squad, summoner2_squad, summoner3_squad], []))
    sleep_until(squads_dead([mezzanine1_squad, mezzanine2_squad], []))
    place_squads([shadow1_squad, shadow2_squad], [])
    sleep_until(squads_low([shadow1_squad, shadow2_squad], [], 2))
    place_group([shadow3_squad])
    sleep_until(squads_dead([shadow1_squad, shadow2_squad], []))
    sleep_until(squads_dead([shadow3_squad], []))
    place_squads([sentry1_squad, sentry2_squad], [])
    sleep_until(squads_dead([sentry1_squad, sentry2_squad], []))
    recon_done = true

def recon_cleared():
    return recon_done

def begin_contain():
    sc_contain.wake()

script sc_contain():
    place_squads([hound3_squad, hound4_squad], [])
    sleep_until_timeout(group_dead([hound3_squad, hound4_squad]), 20)  # read from recordings of the original, one observation
    place_group([hound5_squad])
    sleep_until(squads_dead([hound3_squad, hound4_squad], []))
    place_group([hound6_squad])
    sleep_until_timeout(group_dead([hound5_squad, hound6_squad]), 5)  # read from recordings of the original, one observation
    place_group([sentry3_squad])
    sleep_until(squads_dead([hound5_squad, hound6_squad], []))
    sleep_until(squads_dead([sentry3_squad], []))
    place_squads([sentry5_squad, sentry6_squad], [])
    sleep_until(squads_dead([sentry5_squad, sentry6_squad], []))
    contain_done = true

def begin_kraken():
    sc_kraken.wake()

script sc_kraken():
    bubbling_tar.create()
    place_squads([kraken_squad], [])
    place_squads([swarm_s01_squad], [])
    sleep(1)  # read from recordings of the original: the spacing of one recording
    place_group([swarm_s02_squad])
    sleep(1)  # read from recordings of the original: the spacing of one recording
    place_group([swarm_s03_squad])
    sleep(1)  # read from recordings of the original: the spacing of one recording
    place_group([swarm_s04_squad])
    sleep(1)  # read from recordings of the original: the spacing of one recording
    place_group([swarm_s05_squad])
    sleep(1)  # read from recordings of the original: the spacing of one recording
    place_group([swarm_s06_squad])
    sleep(1)  # read from recordings of the original: the spacing of one recording
    place_group([swarm_s07_squad])
    sleep(1)  # read from recordings of the original: the spacing of one recording
    place_group([swarm_s08_squad])
    sleep(1)  # read from recordings of the original: the spacing of one recording
    place_group([swarm_s09_squad])
    place_group([swarm_s10_squad])
    sleep(1)  # read from recordings of the original: the spacing of one recording
    place_group([swarm_s11_squad])
    sleep(1)  # read from recordings of the original: the spacing of one recording
    place_group([swarm_s12_squad])
    sleep(1)  # read from recordings of the original: the spacing of one recording
    place_group([swarm_s13_squad])
    sleep(1)  # read from recordings of the original: the spacing of one recording
    place_group([swarm_s14_squad])
    sleep(1)  # read from recordings of the original: the spacing of one recording
    place_group([swarm_s15_squad])
    sleep(1)  # read from recordings of the original: the spacing of one recording
    place_group([swarm_s16_squad])
    sleep(1)  # read from recordings of the original: the spacing of one recording
    place_group([swarm_s17_squad])
    place_group([swarm_s18_squad])
    sleep_until(squads_dead([swarm_s01_squad], []))
    sleep_until(squads_dead([swarm_s02_squad], []))
    sleep_until(squads_dead([swarm_s03_squad], []))
    sleep_until(squads_dead([swarm_s04_squad], []))
    sleep_until(squads_dead([swarm_s05_squad], []))
    sleep_until(squads_dead([swarm_s06_squad], []))
    sleep_until(squads_dead([swarm_s07_squad], []))
    sleep_until(squads_dead([swarm_s08_squad], []))
    sleep_until(squads_dead([swarm_s09_squad], []))
    sleep_until(squads_dead([swarm_s10_squad], []))
    sleep_until(squads_dead([swarm_s11_squad], []))
    sleep_until(squads_dead([swarm_s12_squad], []))
    sleep_until(squads_dead([swarm_s13_squad], []))
    sleep_until(squads_dead([swarm_s14_squad], []))
    sleep_until(squads_dead([swarm_s15_squad], []))
    sleep_until(squads_dead([swarm_s16_squad], []))
    sleep_until(squads_dead([swarm_s17_squad], []))
    sleep_until(squads_dead([swarm_s18_squad], []))
    place_squads([swarm_s19_squad], [])
    place_group([swarm_s20_squad])
    sleep_until(squads_dead([swarm_s19_squad], []))
    sleep_until(squads_dead([swarm_s20_squad], []))
    place_squads([kraken_add1_squad, kraken_add2_squad, kraken_add3_squad, kraken_add4_squad, kraken_add5_squad, kraken_add6_squad], [])
    sleep_until(squads_dead([kraken_add1_squad, kraken_add2_squad, kraken_add3_squad, kraken_add4_squad, kraken_add5_squad, kraken_add6_squad], []))
    place_squads([kraken_add7_squad, kraken_add8_squad], [])
    sleep_until(squads_dead([kraken_add7_squad, kraken_add8_squad], []))
    sleep_until(squads_dead([kraken_squad], []))
    kraken_done = true

def kraken_cleared():
    return kraken_done

# recorded sequences (tools/strike-gen/sequences.tsv)
@startup()
script seq_cue_1():
    sleep_until(swarm_s13_squad.was_reported_alive())
    bundle_eb839ccf.dst0050_dialogue.cue_start()
# end of recorded sequences
