# SPDX-License-Identifier: GPL-2.0-or-later
"""The made-up players' names, by kind (people.py says what the kinds are). At most 16 characters, as on the console: letters, digits, - and _.

Whoever really has one of them has nothing to do with this. A person's character comes from the name, so a name that is changed is somebody else, and
whoever played with the old one is forgotten: add at the end, and leave the ones that are there."""

NAMES = {kind: tuple(names.split()) for kind, names in {
    'grinder': """
        BountyBacklog OneMoreStrike PatrolPigeon EngramGoblin SpinmetalSam LootCaveLarry RelicIronRae DailyHeroicDot VanguardVal HelmDrop_Hal
        ChestRunCharlie HeliumFilament SpiritbloomSia WormsporeWes StrangeCoinStu MoteOfMarge VaultSpaceZero FullPostmaster WeeklyResetRon
        LegendaryMarksy GlimmerCapped RepGrindRita FactionFarmer CryptarchCurse RahoolOwesMe DecodeAndCry ThirdChestTheo NodeByNode MaterialMarta
        BountyBoardBen XurOnFriday AgentOfTheNine_ InfuseOrLose LightLevel334 StuckAt299 OneOffFrom335 TickTickEngram DropRateDenier NoDropNora
        RNG_Refugee RollMeAGodRoll RerollRegret PerkHunterPia FarmingForPants NeedNewBoots ClassItemClaus GhostShellGus ArtifactAnnie ShaderHoarder
        EmblemCollector SparrowStacks ShipShopper VendorRefresh TuesdayMorning ResetDayRay MondayPanic LastBountyLou TenOutOfTen SevenBounties
        PatrolBeaconBo VIP_Patrol ScoutPatrolSky GatherTwelve KillTwentyDregs DregCounter ThrallTally AcolyteAudit KnightShift_K WizardWednesday
        OgreTimeOllie WalkerWatcher ServitorSid CaptainCrunchd VandalVince ShankStomper GoblinGatherer HarpyHarvest MinotaurMondays HydraHomework
        CabalCashback PhalanxPhil LegionaryLeg PsionPayday CenturionCent TakenTaxes ColossalChore BladeDancerDee StriderStrides SunsingerSol
        StrikeQueueSteve PlaylistPat HeroicHelen NightfallNed WeeklyWanda RoCRunner SivaSweeper WrathWeekend HardLightHabit AutoRifleAda
        PulseCheckPete HandCannonHana ScoutRifleScott FusionRifleFin SidearmSadie SwordAmmoSwen HeavyAmmoHugo SpecialSpender GreenAmmoGreg AmmoSynthAmy
        ThreeOfCoins ExoticDupe AnotherDupe FourthGjally NinthThunder SameHelmetAgain DuplicateDrew ShardItAll DismantleDana ParticleOfLight
        TelemetryTim UpgradeQueue HalfwayTo40 Level29Forever AscendantShard RadiantRudy EtherealEric ExoticShardEve WeaponPartsWill
        ArmorMatsArlo SilverDustSil MarksMaxed CommendationCo GunsmithRank5 ArmsDayWanda BansheeFortyFan TestWeaponTess OrderPackageOz RankUpRufus
        DeadOrbitDoug NewMonarchyMo FWC_Farida CrotasBaneCass QueensWrathQuin HouseOfJudgment VariksFavorite PetraPaysWell WolfPackWolt AmbushAbby
        SkyTempleSky DockThirteen MothyardsMia ForgottenShore RocketYardRoy LunarComplexLu ArchersLineArt HellmouthHeidi AncharMondo
        IshtarCliffsIan CampusNineCam EmberCavesEm WaterfallWade BarrensBarney ScablandsScout FreeholdFreddy DustPalaceDi
        MausoleumMax TrenchwayTrish HullBreachHugh FoundersFinn CourtOfOryxOle TierThreeTyra RuneRunnerRob StolenRuneStan AgitatingAgnes
        CalcifiedCal FragmentFifty FiftyFragments GrimoireGrant GhostHunterGia DeadGhostDex OneGhostMissing SkyrockSkye GoldenChestGo TriumphTracker
        MomentsOfMimi RecordBookRex AgeOfTriumphAl CheckpointChad SaveMySpot BackAfterDinner OneMoreThenBed AfterWorkAlex NightShiftNia LunchBreakLeo
        WeekendWarrior_W CoffeeThenPatrol SlowAndSteadyS GrindNeverSleeps JustOneBounty NoLifeNils SecondCharacter ThirdHunterAlt TitanAltTony WarlockAltWill
        AltCheckpoint RunItBackRick LootThenLogoff GreedyGreta BagsFullBob InventoryIvan VaultTetrisVic SpaceForOneMore KeepItJustInCase HoarderHenrik
        GildedGilbert PolishedPolly ShinyThingsShay CuratedCurt CheckTheKiosk KioskKaren_ BlueprintBlu EververseEvan DanceForSilver TinyBoxTina
        SRL_RecordBook FestivalMasks MaskedMarvin CrimsonCandy DawningDora PresentUnderTree QueenBountyQi PlagueKeyKay SplicerKeySlim
        SivaKeySasha ArchonForgeAxe OfferingOtto SivaClusters43 DormantCluster PerfectedPercy OutbreakPrimer MonarchLongNight KhvostovKid SleeperSimSeth
        BlackSpindle_B ChaperoneChase FirstCurseFay ToucanTemper NoTimeToEx BooleanGem TouchOfMalicia JadeRabbitJay TlalocTalia AceOfSpadesAce
        """,
    'sherpa': """
        CalmCallouts FirstTimeOK WipeCounter RezOnRespawn MechanicMoth LanternLead PlateLeft_Pat AskMeAnything7
        TakeYourTime_T NoMicNoProblem WipesAreFine TryAgainTrudy OneStepAtATime ExplainItTwice SlidesReady DiagramDan WhiteboardWill MapOnMyPhone
        FollowTheLight RelicHolderHope AegisAnders CleanseMeClean GatekeeperGuide OraclesInOrder SevenOraclesSue TemplarTeacher ConfluxCarla LeftConfluxLin
        MiddlePlateMeg RightSidePlates MazeWhisperer GorgonGently StealthyStefan JumpWithMeJo PlatformsPlease DisappearingPat AtheonAdvisor PortalPartner
        TimesVengeance_ BridgeBuilderBea LampByLamp LanternToLantern AbyssEscort SwordBearerSol SwordRunnerSwen CrotaCoachCleo SingersSoftly DeathSingerDan
        ThrallwayThea TotemTimerTom DarkbladeDebbie WarpriestWarren ReadTheGlyphs GlyphReaderGlen GolgorothGabe GazeHolderGwen GazeSwapNow
        TearJumperTess DaughtersDitte RelicRunnerRuth OryxOnMyMark FourBlightsUp DetonateTogether StandInTheLight VosikVeteran SivaBombBuddy MonitorsMatter
        SiegeEngineSid CarryTheParts EngineRepairEd AksisAcademic EmpowermentEmma TeleportTimer CannonCallerCai ScorchThenSolar ArcOnTheLeft VoidInTheBack
        PatientPaula KindlyCarried SherpaSharon RaidMomRobin RaidDadRasmus UncleOryx AuntieAtheon GrandpaGolgoroth MentorMathis TutorTilda
        ProfessorPlates CoachCosmo GuideDogGuardian LighthouseKeep BeaconBearer TorchForTwo CampfireStories TrailMarker_T CompassCarol NorthStarNelly
        SafeHandsSam SteadySteffen QuietConfidence BreatheThenJump DeepBreathsDi CountToThree ThreeTwoOneGo SayWhenReady ReadyCheckRhea AnyoneNeedAmmo
        AmmoDownHere RallyOnMe BubbleUpBuddy WardOfWanda BlessingsBen WeaponsOfWendy ArmorOfAda OrbsForYou TetherThemAll
        ShadowshotShiro QuiverQuinn SelfRezSunny RadianceRae SongOfFlameSia NobodyLeftBehind ReviveFirstRia GhostOnTheFloor ComeGetMyOrbs GotYourBackGus
        CoveringYouCora WatchYourSixSix ImOnAddsAda AddClearAnton OrangeBarsFirst YellowBarsYuri CritsAreKind HoldYourSuper SaveSuperForX PopSupersNow
        MarkOnMyShot BlackHammerHal TetherAndNova DividendDivya WhiteNailWalt EverybodyLoots FirstClearFrida YourFirstRaid NewLightsNice BlueberryFriend
        BlueberryBrigade KinderguardianK AdoptedByABlue LFG_Lena LFG_ButNice KickFreeKit NoKicksHere FiveSpotsOpen NeedOneMoreFR SixthManSix
        NeedOneBeKind HelpingHandHana TeachARunTeo LearnersWelcome PracticeRunPia DryRunDrew CheckpointShare SwapWithMeSwea IllTakeTheSword IWillRunRelic
        AskAgainAnytime NoStupidQs GoodWipeEveryone BetterThanLast SoCloseThatTime TwoPercentLeft FinalStandFlo EnrageEnthusiast OneMoreAttempt ThatWasTheOne
        ProudOfYouAll GGsFromGinny WellPlayedWim HappyLootDay CongratsOnGjally YouEarnedIt WaveToTheNoobs SaluteThenSit PointAtTheChest DanceAtTheChest
        """,
    'sweat': """
        xQuickscopeQ TripMineTTV HardlightHex NoRadarNeeded FlawlessFinn PeekAndPray FrameTrap SkateOrDie_9
        LighthouseLogan NineAndOh ZeroDeathZed CardResetCarl MercyBoonMack ThreeStackThorne OneVThreeWin ClutchCallum LastGuardianUp FinalBlowFlux
        TrialsTyrant SaturdayTrials AshenConflux_X BurnoutBrawler WidowsCourtWiz PantheonPeak MementoMain FirebaseFlick BannerfallBane TwilightGapGod
        CrossfireCrux LaneControlLux HeavySpawnTimer ThirtySecHeavy SpecialSideStep ShotgunStefan Matador64Max PartyCrasherPax FelwintersLiar FoundVerdictVex
        SlideShotSloan LungeAndDeny BlinkStrikeBlaz ShadestepShax FireboltFang StickyNadeNyx AxionBoltAxel NoLandRemains SniperNestNox
        HighImpactHex HardscopeHero FlinchlessFox HeadshotOnly CritsOrQuits BodyshotBan TwoTapTarek ThornInTheSide_
        LastWordLex HawkmoonHavoc EyaslunaEyes PalindromePal ImagoLoopIgor FirstCurseFury ClevDragonClaw GraspOfMaxx HopscotchHitman LyudmilaLane
        MessengerMob BadJujuJudge RedDeathReaper DoctrineDoom ArminiusAlpha SUROS_Surge MIDA_Marksman JadeRabbitJab ThunderlordThor TruthSeekerTru
        InvisibleInk_ GhostBulletGus RespawnTrapRex SpawnFlipFlip SpawnCampCamper AngleHolderAce JigglePeekJax ShoulderBaitBo PreFirePerrin WallbangWolf
        StrafeKingStrix CounterStrafeC CrouchSpamKat JumpShotJericho BunnyHopBane ShoulderChargeX MaxAgilityMax BonesOfEaoFan
        NothingManacle AstrocyteAce RadiantDanceMac FrostEEFive DontTouchMeDax PeregrineProwl
        ACD_ZeroFeed DunemarcherDuke QuickRespawnQ StormTranceStorm HammersOnDeck SunbreakerSun NovaBombNico GoldenGunGage ArcBladeAsh
        RazorsEdgeRaze FistOfPanicFist LandfallLux BubbleBaiterBez PopNovaNoor TripleTapTai LongestShotLev FieldScoutFeng
        RangefinderRyu HiddenHandHex OutlawOnyx HighCaliberHex FullAutoFelix
        OnePointTwoKD TwoPointOhTheo EloEater EloHellEscape DiamondOrDust PlatinumPeaker TopOneTopTen LeaderboardLou StatPadPaddy
        NoCarriesNix SoloQueueSaint SoloVsStacks TeamShotTrio StackedAndSad PubstompPrince SaltMineSailor StaySaltySky GetGoodGary CopeAndSeethe_
        TryhardTobias SweatbandSven SweatySeven SweatEquityEl CrispyClipsCy MontageMusicMo ClipItChat StreamSnipedMe ViewersGoWild WentLiveWill
        AimAssistAlf MouseOnPS4Mo ClawGripCleo PaddlesAndPain ScufControllerS TenSensitivity SevenSensSeven LowTimeToKill OptimalTTK_Oz FrameDataFreak
        LagCompensated RedBarRandall YellowBarYves LagSwitchNot GreenBarHonest IBetYouLagged OneHitOneMelee TradedAgainTy PostmortemPax StillStandingSy
        SixVersusMeSix WeRanOutOfMedals SevenKillStreak WreckingBallRo MarkUnbrokenMu HeWasNotBehind EnemyOfOneNeo CapAndHoldCade RiftDunkerDre
        SparkRunnerSpy SalvageRelicSly EliminationEli SkirmishSkarn DoublesDuoDom ClashCarryClio ControlFreakKon MayhemMaven InfernoInferna RumbleTopRoy
        IronBannerIsa IronLordIvo SaladinsRival TemperedTemperT FuryFinalFive EfrideetEagle RadegastRage JolderJolt FelwinterFrostt GjallarHornet
        OsirisOrOut LighthouseEleven PassageGoesOn BoonOrBust ScorecardSix NineWinsNina ResetsOnLossR AdeptWeaponAdi CoinTossClutch
        RevengeRevRev RevivesDenied OrbDenialOdin StareDownStorm NoReviveForYou DoubleSnipeDru CollateralKol QuadFeedQuill
        """,
    'casual': """
        DadGamer_Dave SundaySparrow WhereIsMyGhost JumpPuzzleJen DanceInTower BeepBoopExo LostInTheCosmo SnackBreakSue FellOffAgain ShinyRockFan
        WhatDoesThisDo WrongButtonWally OopsWrongNade ThrewMyselfOff PushedByAPhalanx GravityWonAgain CliffDiverClive FloatyWarlock HoverForeverHo
        TripleJumpTrip MissedTheLedge LedgeGrabberLee FallDamageFred SlowFallStan SparrowCrasher HonkHonkSparrow SparrowOnFire BikeInTheTower ParallelParkPat
        SoccerBallSally KickedTheBall BallOffTheTower TowerSoccerTeam JumpingOffTower TowerRoofTed UnderTheTower VentInTheHangar BroomBotFriend SweeperBotFan
        PurpleBallPete TowerDancerTao CarltonDanceCarl EnthusiasticDan SlowClapSusie SadTrumpetSolo PointAndLaugh SitDownSitDown LyingInTheGrass WaveAtEveryone
        HelloGuardian_H GuardianGreeter HugsForServitor PetTheShank FriendlyDreg DregsArePeople SaveTheThrall ThrallHugger MyFriendTheOgre CabalSnuggles
        CuteLittleHarpy GhostSaysHi DinklebotDreams NorthStarling MothsAreFriends WizardFromMoon ThatWizardAgain CameFromTheMoon MoonwalkMoira MoonTouristMo
        VenusVacation MarsIsSandy SandInMyBoots DreadnaughtTour CosmodromeTour PostcardFromVoG SelfieOnPhobos LookAtThatSky SkyboxSightseer NiceViewNoah
        WatchingClouds SunsetOnVenus RainOnVenus StopAndSmellSiva PhotoModePhoebe ScreenshotShirl WallpaperWalter TravelerTourist TravelersTeapot TeaWithIkora
        CaydesChicken ColonelTheHen RamenCouponRob CaydesTreasure ZavalaBaldFan HollidayHelper EvaLevantesFan TessIsTheBest XanderSaidNo PostmasterPals
        FrameWithABroom RobotButterfly SleepyWarlock WarlockNapTime NapBetweenWipes AfkInOrbit OrbitIsHome MusicInOrbit JustHereForMusic HumTheThemeHum
        SingingInTheRaid KeyboardCrumbs ControllerCrumbs PizzaRollPaulie PizzaIsHere BRB_Doorbell BRB_Baby ToddlerPressedX CatOnController
        CatStoleMySeat DogAteMyGhost DogNeedsAWalk ParrotSaysWipe HamsterHunter GoldfishGuardian KidsAreAsleep MomIsPlaying MumOfThreeMeg GrandmaGuardian
        GrandpaGlenn GrampsWithAGun RetiredRandy UncleBobRocks AuntMayhemMay CousinCorey BrothersPS4 SistersAccount RoommateRick BorrowedPSN
        DadJokesDoug DadOnTheMoon SoccerDadSteve HockeyMomHelga MinivanTitan LunchLadyLinda MailmanMilo PlumberInSpace NightNurseNora TeacherOnBreak
        AccountantAdam LibrarianLiv BakerBettina FarmerJohanna TruckStopTruman FishingWithFinn GardenerGuard KnitsBetweenRuns CrochetCrota YarnBallYuna
        PaintedMyGhost PinkShaderPenny NeonShaderNeo ClownShaderClem FashionFirstFi OutfitOfTheDay CapeAboveAll CapesOverCrits RobeWithPockets HelmetHairHank
        HideMyHelmet BigHornsBertie HornsAndAll SocksAndSandals SlippersOnMars PajamaPatrol BlanketFortBen CouchCommander BeanbagBella RockingChairRon
        SecondBreakfastS CerealAtTen WaffleGuardian PancakeTitan PickleWarlock BurritoBubble TacoTuesdayTim SpicyNoodleNat SoupOfTheDay
        CookieInHand CrispsAndCrits PopcornPaul MilkshakeMarv LemonadeLenny DecafDorothy ColdBrewBrooke HotCocoaHolly MintTeaMinna PretzelLogicPru
        CakeOrLight BagelBearer ToastedThrall CornOnTheCosmo AvocadoAxion TurnipTitan RadishRadiance PotatoAimPercy
        SpudSniper NoScopeNoHope ShootsTheWall CantHitABarn AimedAtTheSky HipFireHarriet EmptyMagEmil ReloadAfterOne ReloadsAlways
        RocketsAtFeet OwnRocketOscar SelfDestructSel OwnGrenadeGabby BlewMyselfUp RanOutOfAmmo WhichGunIsThis BlueGunsAreFine WhiteGunWinnie GreenGearGaia
        StillHasKhvostov KhvostovForever StarterPistolPia LevelSevenLars NewishGuardian NewHereNadia DayOneClueless WhatIsLightLevel WhatsAnInfusion HowDoIEquip
        WhereIsTheRaid IsThisTheRaid WrongPlanetWren WrongTurnTurner LostOnMarsLou LostMyFireteam FollowingYou_F LostInHullBreach MapPleaseMaggie
        TheOtherLeft MyOtherLeft ArrowsConfuseMe StoryModeSteph ListensToGhost ReadsGrimoire LoreLoverLorna LoreBeforeLoot WhoIsToland TolandWasRight
        WhisperedTheory TinFoilTraveler SpeakerSaidWhat CouldTellYouMore ExoStrangerFan MysteriousMira SpaceMagicSpence SpaceWizardZoe
        SpaceCowboyCy SpaceBeesBuzz BeesInMyFusion TelestoTrouble BouncyBallBill LaserPointerLu GlowstickGlenda SparklyHands TickleFingers
        ThunderHugs StormHugStella BubbleTeaTeddy BubbleWrapBert BathInTheBubble DomeSweetDome HammerTimeTim ThorInTraining HappyLittleNova PurpleBoomPaz
        SneakySneakSnek InvisibleISwear CapeTwirlTwyla KnifeJugglerJo ButterKnifeBuck MissedMyKnife GoldenNugget_G PewPewPriya PewPewGrandpa
        MashingButtons ButtonMasherMax UpsideDownPad LowBatteryLois BatteryAtFive UpdateRequired CopyingUpdates
        ErrorCodeWeasel CentipedeAgain BeaverErrorBen BeeKickedMe WiFiFromNextDoor RouterRestarts LaggyLaura TinCanWiFi StandbyModeStu BackInFiveMin
        OnlyOnWeekends SaturdaySally RainyDayRaider SnowDayStrikes VacationMode SickDaySid AlmostBedtimeBo FiveMoreMinutes ItsAlreadyTwoAM EarlyBirdBirte
        SleptThroughXur ForgotXurAgain MissedTheEvent PublicEventPat EventIn2Minutes WarsatWatcher WarsatSnuggler LateToTheParty_L LastToTheParty
        SnailOnASparrow TortoiseTitan SlothGuardian KoalaInArmor OtterInOrbit PandaWithRocket PenguinPatroller DuckOnTheMoon GooseWithAGun HonkIfYouRaid
        CapybaraCalm HedgehogHunter BadgerBubble LlamaWarlock AlpacaMyBags MooseOnMars RaccoonInVault PossumPostman FerretInCloak CorgiCharge
        """,
}.items()}
