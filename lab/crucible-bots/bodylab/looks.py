# SPDX-License-Identifier: GPL-2.0-or-later
"""What the bots of people.py wear: five pieces of armour and a shader, made from the name like the rest of a character.

  look(name, kind, cls)       what somebody wears: always the same for a name, in each class something else
  outfits(here, cls, taken)   what everybody here wears, no two alike
  how_many(cls, kind)         how many different looks the pools below have in them

Every kind has its taste, and draws from its own pools: a sweat an exotic of Year 3 and the armour of the Trials and the Iron Banner, a sherpa
what drops in the raids, a grinder what the Vanguard, the factions and the strikes give, a casual whatever they picked up on the way.
Nobody has more than one exotic.

What a piece is (its class, its place, whether it is an exotic) is the game's own data, and tests/test_crucible_bots_looks.py checks each one. Who
likes what is ours, and so is the taste in shaders: that went by their names, nobody has compared the colours. Nothing here reads or writes the game."""
import math
import random

import people

TITAN, HUNTER, WARLOCK = 0, 1, 2          # as the game numbers them (item-art-arrangement.tsv, column class)
HELMET, ARMS, CHEST, LEGS, CLASS_ITEM = PLACES = 1, 2, 3, 4, 5      # a piece's entry in the equipment list, the table's column equip_slot

# kind: (how often they wear an exotic, how many sets they mix at most, how much of it is their main set, how often a helmet or a class item is an odd
# one, how often they wear no shader)
TASTE = {
    'sweat': (1.0, 2, 0.6, 0.15, 0.0),
    'sherpa': (0.5, 2, 0.7, 0.10, 0.1),
    'grinder': (0.4, 3, 0.4, 0.25, 0.1),
    'casual': (0.15, 5, 0.0, 0.35, 0.3),
}

# {class: {kind: ((helmet, arms, chest, legs, class item), ...)}}, by item hash. No model is in here twice in a class, so other pieces are other models.
SETS = {
    TITAN: {
        'sweat': (
            (0xEA010B16, 0x31C60DE7, 0xCDCC0A11, 0xE76F6129, 0x50A7A42C),   # Helm of the Pariah, Gauntlets of the Pariah, Plate of the Pariah, Greaves of the Pariah, Mark of the Pariah
            (0x461F3BA6, 0x0B597477, 0x6102CAC1, 0x77258119, 0x8FA6DF1C),   # Scarab's Vigil Helm, Scarab's Vigil Gauntlets, Scarab's Vigil Plate, Scarab's Vigil Greaves, Scarab's Vigil Mark
            (0x29667096, 0x712B7367, 0x1A6AD291, 0x26D4C6A9, 0x9D466CAC),   # Iron Breed Great Helm, Iron Breed Gauntlets, Iron Breed Plate, Iron Breed Greaves, Silimar's Iron Sash
            (0xE8E759B3, 0x6F3F3542, 0x04F1A026, 0xE91665FC, 0x31327E8F),   # Iron Companion Helm, Iron Companion Gauntlets, Iron Companion Plate, Iron Companion Greaves, Wolfswood Mark
            (0x77AC7A24, 0x5DB46EFD, 0xD898F383, 0xE83C2E1F, 0x96F652FA),   # Iron Saga Helm, Iron Saga Gauntlets, Iron Saga Plate, Iron Saga Greaves, Iron Saga Mark
            (0x435BFA1A, 0xC8B60863, 0x6A44CCAD, 0x3B35DB95, 0xF9D95EA0),   # Days of Iron Crown, Days of Iron Gauntlets, Days of Iron Cuirass, Days of Iron Greaves, Idylls of the Iron Lords
            (0xC3EAD0F8, 0xDF8FE549, 0x4251744F, 0xF0F6931B, 0xA5F2B7DE),   # Raku Gwener Type 1, Toward the Sky Mark
            (0x906ABA95, 0x417DB364, 0xB57C5B5C, 0x9B42BD0E, 0x02209ED1),   # Mangonel Type 2, Vitruvius Mark
            (0x995E43E4, 0x963884BD, 0x2378C343, 0x233919DF, 0xF8A86EBA),   # Helm of the Exile, Gauntlets of the Exile, Plate of the Exile, Greaves of the Exile, Mark of the Exile
            (0x9B199569, 0x00A2DCE0, 0x65A80528, 0xB05ECF9A, 0xCB1BF705),   # Golden Bull Mask, Winged Sun Gauntlets, Winged Sun Plate, Winged Sun Greaves, Sublime Light Mark
            (0xC10C5AAF, 0x3F06A636, 0x243ADCFA, 0x874A2290, 0xD3BD1104),   # Iron Regalia Great Helm, Iron Regalia Gauntlets, Iron Regalia Plate, Iron Regalia Greaves, Jolder's Iron Sash
        ),
        'sherpa': (
            (0xA0BE0741, 0xD2AFAA58, 0x04582D70, 0x5D92A792, 0xC1EB74AD),   # Battlecage of Kabr, Kabr's Brazen Grips, Kabr's Wrath, Kabr's Forceful Greaves, Light of the Great Prism
            (0x1A3D7A89, 0x7FC6C200, 0x0165D7C8, 0x48CF6A3A, 0x80267F25),   # Willbreaker's Watch, Willbreaker's Fists, Willbreaker's Resolve, Willbreaker's Greaves, Mark of the Pit
            (0x4A362AE6, 0x0CF5FAB7, 0xBD5BB401, 0x5F755259, 0x07C8795C),   # War Numen's Crown, War Numen's Fist, War Numen's Chest, War Numen's Boots, War Numen's Mark
            (0x75A66FAB, 0x75FB4AF2, 0x11E1381C, 0x662F02C4, 0x69056251),   # Harrowed War Numen's Crown, Harrowed War Numen's Fist, Harrowed War Numen's Chest, Harrowed War Numen's Boots, Mark of the Old Challenge
            (0xBB0F50E1, 0xED00F3F8, 0x124F1410, 0x77E58432, 0xD25CC44D),   # Cosmoclast Helm, Cosmoclast Gauntlets, Cosmoclast Plate, Cosmoclast Greaves, Cosmoclast Mark
            (0xBB0F50E0, 0xED00F3F9, 0x124F1411, 0x77E58433, 0xD25CC44C),   # Spliced Cosmoclast Helm, Spliced Cosmoclast Gauntlets, Spliced Cosmoclast Plate, Spliced Cosmoclast Greaves, Spliced Cosmoclast Mark
            (0x4348ABCE, 0x806408BF, 0x69A8F579, 0x40179E01, 0x0FD3452D),   # Helm of Triumph, Fists of Triumph, Plate of Triumph, Greaves of Triumph, Mark of Legends
        ),
        'grinder': (
            (0xFFF9E654, 0xBA49C1ED, 0x1AC92B93, 0xC8F8A1AF, 0xB78A01CA),   # Dead Light Helm, Dead Light Gauntlets, Dead Light Plate, Dead Light Greaves, Dead Light Mark
            (0xB39C77B0, 0xA78EE401, 0x60E248D7, 0x00A86C73, 0xDFBDDCA6),   # Immanent War Helm, Immanent War Gauntlets, Immanent War Plate, Immanent War Greaves, Immanent War Mark
            (0x30CAE96D, 0x7378EADC, 0xDD30E0C4, 0x358ED266, 0x254DF119),   # Elector's Casque, Elector's Gauntlets, Elector's Heart, Elector's Greaves, Mark of the Initiative
            (0xD705461B, 0x2E0024CA, 0x44788CFE, 0xDDE962E4, 0x1C837887),   # Heliopause Helm, Heliopause Gauntlets, Heliopause Plate, Heliopause Greaves, Heliopause Mark
            (0xEFEF3359, 0xEC3A65D0, 0xB782B3F8, 0xFF20542A, 0x6EB3C295),   # Infinite Lines Helm, Infinite Lines Gauntlets, Infinite Lines Plate, Infinite Lines Greaves, Infinite Lines Mark
            (0x05980AF2, 0x1EE99DDB, 0x0E94CF35, 0xC2871B4D, 0xC0F3AE08),   # Kallipolis Crown, Kallipolis Gauntlets, Kallipolis Plate, Kallipolis Greaves, Kallipolis Mark
            (0x0190DC16, 0x4955DEE7, 0xE5320D11, 0xFEFF3229, 0x680DA72C),   # Endling Helm, Endling Gauntlets, Endling Plate, Endling Greaves, Endling Mark
            (0x10C617E6, 0xD385E7B7, 0x51EDCB01, 0x26053F59, 0x9C5A905C),   # Stellar Impact Helm, Stellar Impact Gauntlets, Stellar Impact Plate, Stellar Impact Greaves, Stellar Impact Mark
            (0x5D2650AA, 0x5D7B2BF3, 0x80306B1D, 0x4DAEE3C5, 0xD7549550),   # Eon Tracer Helm, Eon Tracer Gauntlets, Eon Tracer Plate, Eon Tracer Greaves, Eon Tracer Mark
            (0x10C4197B, 0x67BD652A, 0x35A32B5E, 0x17A6A2C4, 0x10288067),   # High Command Helm, High Command Gauntlets, High Command Plate, High Command Greaves, High Command Mark
            (0x23BD06AD, 0x4AA3EA1C, 0x585BE504, 0x0F35CDA6, 0x84B04459),   # Queen's Guard Helm, Queen's Guard Gauntlets, Queen's Guard Plate, Queen's Guard Greaves, Mark of the Queen's Guard
            (0xAE8BCF4B, 0xB15B1392, 0xA7306CBC, 0xA18ECBE4, 0x00CEFFF1),   # Witness Helm, Witness Gauntlets, Cuirass of the Witness, Witness Greaves, Mark of the Witness
            (0xABF3E2AB, 0x4579269A, 0xEED6C7EE, 0xAC22EED4, 0x1B17A6B7),   # Kellslayer's Helm, Kellslayer's Grips, Kellslayer's Cuirass, Kellslayer's Greaves, Mark of a Kellslayer
            (0xAE8BCF4A, 0x20331C9B, 0xA7306CBD, 0xA18ECBE5, 0x00CEFFF0),   # Spektar Helmet, Spektar Gauntlets, Spektar Plate, Spektar Greaves, Spektar's Mark
            (0x4A2AD693, 0xB4BD27A2, 0x1DF65286, 0x4A5B75DC, 0x4A37316F),   # Spektar Pandion Helmet, Spektar Pandion Gauntlets, Spektar Pandion Plate, Spektar Pandion Greaves, Spektar Pandion Mark
        ),
        'casual': (
            (0x336E4019, 0x13F25490, 0x4F56DBB8, 0x2952ABEA, 0xEFB40B55),   # Knight Type 1, Mark of the Pilgrim Guard
            (0x5FE4980A, 0x603B0653, 0x5DF9D87D, 0x372076A5, 0xB51E02B0),   # Arihant Type 1, Mark of the Chosen
            (0x29EECEDD, 0xE7960A4C, 0x99577B14, 0x0E14B4F6, 0xDEFA2269),   # Raku Fulcrum Type 0, NOYB Mark
            (0x9E0ADF49, 0x039426C0, 0xE9FB4C88, 0xB5CA82FA, 0x4F6F3EE5),   # Toutatis Type 0, Mark of the Conqueror
            (0xBB2E73A0, 0x2A1BAD71, 0x51DBE5A7, 0x200B39C3, 0x95CCA8B6),   # Vanir Type 0, Mark of the New Sun
            (0xE109BE26, 0xA643F6F7, 0xC02E3A41, 0x12100399, 0xEED24E9C),   # MYCENAE Type 0, Five Mile Mark
            (0xE109BE24, 0xA643F6F5, 0xC02E3A43, 0x1210039B, 0xEED24E9D),   # VISIGOTH Type 0, Mark of the Sortie
            (0xC19E7409, 0x2727BB80, 0xFF0E9C48, 0xF03063BA, 0x7DCF43A5),   # Agema Type 0, Mark of the Protector
            (0x936AE016, 0xDB2FE2E7, 0x7F665911, 0x90D93629, 0x0241F32C),   # Gwalior Type 0, Mark of the Anchor
            (0x2A22538F, 0xAA970816, 0x744C0E5A, 0xF2DA84F0, 0x5F57E1AB),   # Illyrian Type 0, Mark of Fury
            (0x871A6A94, 0x4168B32D, 0x907FBCD3, 0x6BDEB0EF, 0x166CB40A),   # Highlander Type 0, Mark of the Lost
            (0x07AD7247, 0x8D4A9BCE, 0x6345D2E2, 0x0973DBC8, 0x4E51A633),   # Taroudant Type 0, Mark of Passage
            (0x07AD7245, 0x8D4A9BCC, 0x6345D2E0, 0x0973DBCA, 0x4E51A632),   # Ithacan Type 0, Mark of the Oasis
            (0x07AD7243, 0x8D4A9BCA, 0x6345D2E6, 0x0973DBCC, 0x4E51A631),   # Zhurong Type 0, Ithacan Mark
        ),
    },
    HUNTER: {
        'sweat': (
            (0xC320DBB0, 0xB7134801, 0xCE4BB4D7, 0x102CD073, 0x4D2748A6),   # Mask of the Pariah, Sleeves of the Pariah, Vest of the Pariah, Treads of the Pariah, Cloak of the Pariah
            (0x16B12B40, 0x859E6511, 0xC62DF2C7, 0x62413CE3, 0xF0D393D6),   # Lion's Vigil Mask, Lion's Vigil Grips, Lion's Vigil Vest, Lion's Vigil Strides, Lion's Vigil Cloak
            (0x9230271F, 0xA78A2E66, 0xCF45FF0A, 0x8D431360, 0xF53B101B),   # Iron Regalia Mask, Iron Regalia Sleeves, Iron Regalia Vest, Iron Regalia Boots, Mantle of Gheleon
            (0x98FB2B7A, 0x028E1B43, 0x13E0500D, 0x90D50CF5, 0xBF3A6D00),   # Iron Breed Mask, Iron Breed Sleeves, Iron Breed Vest, Iron Breed Boots, Mantle of Perun
            (0xA3BFDB0D, 0xCAA52BFC, 0x21091A64, 0x8F370F06, 0x66ABC1B9),   # Iron Companion Mask, Iron Companion Sleeves, Iron Companion Vest, Iron Companion Boots, Wolfswood Cloak
            (0x32B8D5E2, 0x08E232CB, 0x0BFE6185, 0x6341CDDD, 0xBBE2D7D8),   # Iron Saga Mask, Iron Saga Grips, Iron Saga Vest, Iron Saga Boots, Iron Saga Cloak
            (0xE240D8D0, 0xD63345A1, 0xB333BDF7, 0x16001893, 0x16483346),   # Days of Iron Crown, Days of Iron Grips, Days of Iron Hauberk, Days of Iron Boots, Idylls of the Iron Lords
            (0x26D4F0DF, 0x255E3F26, 0x112ACACA, 0x089B2820, 0x1B58BDDB),   # KD Bogatyr 2.0, Novgorod Cloak
            (0x082FC49A, 0x8D89D2E3, 0xC3AC942D, 0x0009A615, 0x53412620),   # Raku Poltergeist 2.0, Cloak of Fast Resolve
            (0xC791EDB8, 0xC9E8BA09, 0x5935390F, 0xD8D691DB, 0xA605C39E),   # Cover of the Exile, Grips of the Exile, Vest of the Exile, Boots of the Exile, Cloak of the Exile
            (0x4487D24B, 0xC73937BA, 0x6BF7480E, 0x2B6A29F4, 0x7EED04D7),   # Burning Eye Mask, Winged Sun Sleeves, Winged Sun Vest, Winged Sun Legs, Mantle of Sublime Light
        ),
        'sherpa': (
            (0x076BDA05, 0x35F408D4, 0x651EDAEC, 0x44A02ADE, 0x05FAA421),   # Prime Zealot Helm, Prime Zealot Gloves, Prime Zealot Cuirass, Prime Zealot Greaves, Shattered Vault Cloak
            (0xB5AE5AD5, 0x66C153A4, 0x081E8A9C, 0xD9D4A54E, 0x6E111611),   # Unyielding Casque, Dogged Gage, Relentless Harness, Tireless Striders, Shroud of Flies
            (0xCEF07554, 0x894050ED, 0xE8EC4893, 0x97EF30AF, 0x85AD1ECA),   # Darkhollow Mask, Darkhollow Grasps, Darkhollow Chiton, Darkhollow Treads, Darkhollow Mantle
            (0x0B6DACA7, 0xD0A7E576, 0xFB7EADC0, 0x3C73F218, 0x2A22C21D),   # Harrowed Darkhollow Mask, Harrowed Darkhollow Grasps, Harrowed Darkhollow  Chiton, Harrowed Darkhollow Treads, Cloak of Seven Bones
            (0x276E2567, 0xAD0B4EEE, 0x6CAD7202, 0x29348EE8, 0x3E6C9053),   # Nanomania Mask, Nanomania Grasps, Nanomania Vest, Nanomania Boots, Nanomania Cloak
            (0x276E2566, 0xAD0B4EEF, 0x6CAD7203, 0x29348EE9, 0x3E6C9052),   # Spliced Nanomania Mask, Spliced Nanomania Grasps, Spliced Nanomania Vest, Spliced Nanomania Boots, Spliced Nanomania Cloak
            (0x14F46DBA, 0x9A500E83, 0xFD42D14D, 0x261B0435, 0x6EA47F09),   # Mask of Triumph, Grasps of Triumph, Heart of Triumph, Boots of Triumph, Cloak of Legends
        ),
        'grinder': (
            (0xCB4DD400, 0x3A3B0DD1, 0x13409C87, 0x302A9AA3, 0x59ABC896),   # Dead Light Cover, Dead Light Grips, Dead Light Vest, Dead Light Boots, Dead Light Cloak
            (0xF3B9628C, 0xC3CB6745, 0x782A7F1B, 0xD87DA8C7, 0x16398D32),   # Mask of Immanent War, Immanent War Grips, Immanent War Vest, Immanent War Boots, Cloak of Immanent War
            (0xCB0C18E1, 0xFCFDBBF8, 0x3D3DEC10, 0x87E24C32, 0xFD4B9C4D),   # Elector's Mask, Elector's Grip, Elector's Heart, Elector's Boots, Cloak of Repair
            (0x9C997199, 0x7D1D8610, 0x5E55C838, 0x927DDD6A, 0xFEB2F7D5),   # Heliopause Mask, Heliopause Grips, Heliopause Vest, Heliopause Boots, Heliopause Cloak
            (0xB5D6B9CF, 0x364B6E56, 0x1ECF659A, 0x7E8D5830, 0xF08CF0EB),   # Infinite Lines Mask, Infinite Lines Grips, Infinite Lines Vest, Infinite Lines Boots, Infinite Lines Cloak
            (0x59958964, 0x566FCA3D, 0x3A7B2BC3, 0xE3705F5F, 0x0FAAD73A),   # Kallipolis Mask, Kallipolis Grips, Kallipolis Vest, Kallipolis Boots, Kallipolis Mantle
            (0x00180708, 0xD9312399, 0xDF8994FF, 0x8592D08B, 0x432AD80E),   # Endling Mask, Endling Grasps, Endling Vest, Endling Strides, Endling Cloak
            (0x923E9A18, 0xADE3AEE9, 0xC982FD6F, 0xBF4A5CBB, 0x13D91EFE),   # Dream-Eater Mask, Dream-Eater Grasps, Dream-Eater Vest, Dream-Eater Strides, Dream-Eater Cloak
            (0xA6279DA4, 0x8C2F927D, 0x8471D603, 0x16B7519F, 0x42CF357A),   # Eon Tracer Mask, Eon Tracer Gloves, Eon Tracer Vest, Eon Tracer Boots, Eon Tracer Cloak
            (0x6D3EBCE9, 0xD2C80460, 0xB62533A8, 0x8283F71A, 0x1B992585),   # High Command Mask, High Command Grips, High Command Vest, High Command Boots, High Command Cloak
            (0xFC035FCF, 0x7C781456, 0x9718B79A, 0xC4B9FE30, 0x68D642EB),   # Queen's Guard Mask, Queen's Guard Grips, Queen's Guard Vest, Queen's Guard Boots, Cloak of the Sixth Reign
            (0xE55932F9, 0x00FE4748, 0xE315BA4E, 0x1264F51A, 0x46B6FDDF),   # Warden's Sight, Warden's Rally, Warden's Blood, Warden's Path, Warden's Hood
            (0x8952711F, 0x9EAC7866, 0xDA407D0A, 0x84655D60, 0x00358E1B),   # Kellhunter's Sight, Kellhunter's Rally, Kellhunter's Blood, Kellhunter's Path, Kellhunter's Hood
            (0xE55932F8, 0x02012C81, 0xE315BA4F, 0x1264F51B, 0x46B6FDDE),   # Spektar Mask, Spektar Grasps, Spektar Vest, Spektar Boots, Spektar Cloak
            (0xA13A12F1, 0x4EC45348, 0x774EE140, 0x771E4C22, 0x375C91FD),   # Spektar Aspriet Mask, Spektar Aspriet Grips, Spektar Aspriet Vest, Spektar Aspriet Boots, Spektar Aspriet Cloak
        ),
        'casual': (
            (0x0DC9076D, 0x507708DC, 0xC13A1AC4, 0x128CF066, 0x09572B19),   # Wolf Pelt Weave Zed, Ones and Zeroes
            (0x0DC90769, 0x507708D8, 0xC13A1AC0, 0x128CF062, 0x09572B18),   # Corsair's Revenge 1.0, The Ishtar Dilemma
            (0x49CB80E1, 0x7BBD23F8, 0xC48EA410, 0x06A1B432, 0x849C544D),   # 0A0X Nightmask, Nightmask Cloak
            (0xA0438AF5, 0x51568344, 0x423FD33C, 0xC469D56E, 0xAAAB34B1),   # Cold Mantis 2.1, Cold Mantis 1.9d, Cold Mantis 1.9c, Cold Mantis, Cloak of Hidden Agendas
            (0xFF10B2DC, 0x524B5255, 0x4F2D794B, 0xB03D09B7, 0xED3AF462),   # Argus Deimatic 1.3, Argus Deimatic 1.1, Argus Deimatic 1.2, Argus Deimatic 1.1.0, Cloak of the Leopard
            (0xE6C30D94, 0xA111562D, 0x26F855D3, 0xCB8753EF, 0xACE54D0A),   # Takanome Ranger 1.0, Pilgrim's Cloak
            (0xE6C30D96, 0xA111562F, 0x26F855D1, 0xCB8753ED, 0xACE54D0B),   # Sinaa Lamprey 1.0, Cloak of Keen Eyes
            (0x451413E5, 0x739C42B4, 0xD276C3CC, 0x84C2CDBE, 0x73528D01),   # Snakeline 4.5, Cloak of the Unborn
            (0xE389D5AE, 0x20A6C51F, 0x103D1759, 0xE058C7E1, 0x77DFF414),   # Mangala Skin 1.3, Cloak of Atropos
            (0x737E1F75, 0x249117C4, 0x477798BC, 0x97A469EE, 0xAFE2FA31),   # Brusilov 1.0, Trailblazer's Hood
            (0x737E1F77, 0x249117C6, 0x477798BE, 0x97A469EC, 0xAFE2FA30),   # Vaquero 1.0, Journey Hood
            (0x737E1F71, 0x249117C0, 0x477798B8, 0x97A469EA, 0xAFE2FA33),   # Battuta 1.0, Vaquero's Cloak
        ),
    },
    WARLOCK: {
        'sweat': (
            (0xBA7FF609, 0x20093D80, 0xCA0E4248, 0xE911E5BA, 0x48CEE9A5),   # Pariah Hood, Pariah Gloves, Pariah Robes, Pariah Boots, Pariah Bond
            (0x3F2C8059, 0x3B77B2D0, 0x7502EAF8, 0x4E5DA12A, 0x2C33F995),   # Cobra's Vigil Hood, Cobra's Vigil Gloves, Cobra's Vigil Robes, Cobra's Vigil Steps, Cobra's Vigil Bond
            (0x6795725E, 0x204AFF8F, 0x3729F4E9, 0x45039631, 0x857E89A4),   # Iron Regalia Hood, Iron Regalia Gloves, Iron Regalia Vestments, Iron Regalia Boots, Skorri's Iron Bond
            (0x871CE6B1, 0x34A8BA08, 0x6F225E00, 0x764DD4E2, 0x487E56BD),   # Iron Breed Hood, Iron Breed Gloves, Iron Breed Vestments, Iron Breed Boots, Felwinter's Iron Bond
            (0x33DC55D4, 0xEE2C316D, 0x483EB213, 0xFCDB112F, 0xE4FF884A),   # Iron Companion Hood, Iron Companion Gloves, Iron Companion Vestments, Iron Companion Legs, Wolfswood Bond
            (0x82F13F81, 0xB4E2E298, 0xAEB9DFB0, 0x591427D2, 0x8815D7ED),   # Iron Saga Hood, Iron Saga Gloves, Iron Saga Vestments, Iron Saga Steps, Iron Saga Bond
            (0xDBBD8C0D, 0x02A2DCFC, 0x4566BD64, 0xC734C006, 0x8B0964B9),   # Days of Iron Crown, Days of Iron Gloves, Days of Iron Raiment, Days of Iron Steps, Idylls of the Iron Lords
            (0x3D517A8A, 0x3DA7E8D3, 0x706267FD, 0x148D5925, 0xC7869230),   # Temporis Floe IV, Ice Age Bond
            (0x3BB84CAF, 0xB9B29836, 0x40E8D2FA, 0x01F61490, 0x2BF4A5CB),   # Raku Izumi IV, One is All Bond
            (0x69EB8FA9, 0xE6472320, 0xA9BDCE68, 0x987D7EDA, 0x0F31C045),   # Hood of the Exile, Gloves of the Exile, Robe of the Exile, Legs of the Exile, Bond of the Exile
            (0x4C35F2BA, 0xD1919383, 0xF967304D, 0x5D5C8935, 0x8B762B40),   # Blind Jackal Mask, Winged Sun Gloves, Winged Sun Vestments, Winged Sun Boots, Sublime Light Bond
        ),
        'sherpa': (
            (0x720AA624, 0x58129AFD, 0xFAD83783, 0xE29A5A1F, 0xB93596FA),   # Facade of the Hezen Lords, Gloves of the Hezen Lords, Cuirass of the Hezen Lords, Tread of the Hezen Lords, Fragment of the Prime
            (0x6E095F15, 0x1F1C57E4, 0x163950DC, 0x78E1618E, 0x62DD9451),   # Mouth of Ur, Grasp of Eir, Chasm of Yuul, Path of Xol, Bond of the Wormlore
            (0xF0085E4C, 0x16EF423D, 0xE6B6FBA5, 0xF2537147, 0x130CEDF8),   # Harrowed Mouth of Ur, Harrowed Grasp of Eir, Harrowed Chasm of Yuul, Harrowed Path of Xol, Worm Gods' Boon
            (0x4D7686D6, 0x953B89A7, 0x9FBD0FD1, 0x643191E9, 0x094BF4EC),   # Red Miasma Hood, Red Miasma Gloves, Red Miasma Robes, Red Miasma Boots, Red Miasma Bond
            (0x4D7686D7, 0x953B89A6, 0x9FBD0FD0, 0x643191E8, 0x094BF4ED),   # Spliced Red Miasma Hood, Spliced Red Miasma Gloves, Spliced Red Miasma Robes, Spliced Red Miasma Boots, Spliced Red Miasma Bond
            (0xB5100609, 0x1A994D80, 0x3AD77248, 0xE3A1F5BA, 0x26FAB9AE),   # Hood of Triumph, Gloves of Triumph, Robes of Triumph, Steps of Triumph, Bond of Legends
        ),
        'grinder': (
            (0x5A0B1BF5, 0x0B1E1444, 0xB769163C, 0x7E31666E, 0x1FD477B1),   # Dead Light Hood, Dead Light Grips, Dead Light Wrap, Dead Light Greaves, Ritual Expansion
            (0xB4E0B37B, 0x0BD9FF2A, 0x8EA9995E, 0xBBC33CC4, 0x692EEE67),   # Immanent War Hood, Immanent War Gloves, Immanent War Robes, Immanent War Legs, Immanent War
            (0x236E10B8, 0x25C4DD09, 0xF4C0520F, 0x34B2B4DB, 0x4190DC9E),   # Elector's Hood, Elector's Gloves, Elector's Robe, Elector's Boots, Faceless Demise
            (0xB8E324E6, 0x7BA2F4B7, 0xF7A94201, 0xCE224C59, 0x4216075C),   # Heliopause Hood, Heliopause Gloves, Heliopause Robes, Heliopause Legs, Heliopause Bond
            (0x1B134A7A, 0x84A63A43, 0xDFD91D0D, 0x12ED2BF5, 0x8B333A00),   # Infinite Lines Hood, Infinite Lines Gloves, Infinite Lines Robes, Infinite Lines Legs, Infinite Lines Bond
            (0x2112D4AB, 0xBA98189A, 0x4E8DBDEE, 0x2141E0D4, 0x7ACE9CB7),   # Kallipolis Hood, Kallipolis Gloves, Kallipolis Robes, Kallipolis Legs, Kallipolis Bond
            (0x273B2A25, 0x5348EFF4, 0x8587A10C, 0x646F7AFE, 0x0A9C4C41),   # Endling Hood, Endling Gloves, Endling Robes, Endling Steps, Endling Bond
            (0x509A3FB1, 0xFE261308, 0x9F757900, 0x3FCB2DE2, 0x78D171BD),   # Hadron Gale IV, Hadron Gale Bond
            (0xB65DB8EB, 0x525D65DA, 0x422BBF2E, 0x9D41A314, 0x55217BF7),   # Eon Tracer Hood, Eon Tracer Sleeves, Eon Tracer Robes, Eon Tracer Legs, Eon Tracer Bond
            (0x720BE688, 0x4B250319, 0xC2726B7F, 0xF786B00B, 0x2613AE8E),   # High Command Hood, High Command Gloves, High Command Robes, High Command Steps, High Command Bond
            (0x67958A1C, 0xB8575395, 0x6C0C788B, 0x321028F7, 0x23683BA2),   # Queen's Guard Hood, Queen's Guard Gloves, Queen's Guard Robes, Queen's Guard Boots, Bond of the Queen's Guard
            (0xDBE75532, 0x623F30C3, 0x0DEA8AA7, 0xDC16617D, 0x3A2B690E),   # Keeper's Mind, Keeper's Gloves, Keeper's Cloak, Keeper's Path, Keeper's Dread
            (0xD7D2B6B8, 0xDA298309, 0xEF31A40F, 0xE9175ADB, 0x3C022E9E),   # Kellbreaker's Mind, Kellbreaker's Gloves, Kellbreaker's Cloak, Kellbreaker's Path, Dread's Enmity
            (0xDBE75533, 0xCD3CC436, 0x0DEA8AA6, 0xDC16617C, 0x3A2B690F),   # Spektar Hood, Spektar Gloves, Spektar Robes, Spektar Legs, Spektar Bond
            (0x8A23224A, 0x8CF26693, 0x566815BD, 0x7D261EE5, 0xB006A8F0),   # Spektar Haliaetus Hood, Spektar Haliaetus Gloves, Spektar Haliaetus Robes, Spektar Haliaetus Legs, Spektar Haliaetus Bond
        ),
        'casual': (
            (0x8568993F, 0x81777E06, 0xD39C10AA, 0x672ED000, 0xF99121BB),   # Tengu Operant I, Tengu Operant, Trained Chaos
            (0x33C3A144, 0x309DE21D, 0x910AC1A3, 0xA451C2BF, 0x663BFF9A),   # Nemesis Plane, Nemesis Plane I, Cryptic and Ineffable
            (0xFA9988D0, 0xEE8BF5A1, 0x06D0CDF7, 0x2E58C893, 0x69E54346),   # Locus Watcher I, The Unconquerable
            (0xD433B4F2, 0xED8547DB, 0x4DA16D35, 0x9122C54D, 0x00004C08),   # Seraph I, Thanatonaut's Bond
            (0xD433B4F6, 0xED8547DF, 0x4DA16D31, 0x9122C549, 0x00004C09),   # Cormorant Line I, Bond of Veils
            (0x67E65A7B, 0xBEDFA62A, 0x608F7E5E, 0x6EC8E3C4, 0x3B14D367),   # Dujiao Shou I, Bond of Wonders
            (0x67E65A79, 0xBEDFA628, 0x608F7E5C, 0x6EC8E3C6, 0x3B14D366),   # Salicin Fen I, Bond of Credulity
            (0x8CD8EA8E, 0xE3428F7F, 0x4B7D7639, 0xA2F624C1, 0x99D20AF4),   # Enigma Burn, Inertia Engine
            (0xB6486A01, 0xE83A0D18, 0x00F1C730, 0x8C6B5252, 0xDA4DBF6D),   # Chroma Vow, The Before Time
            (0x64703AB8, 0x66C70709, 0x4B28700F, 0x75B4DEDB, 0x97F8FA9E),   # Raven Sheath, Computable Secrets
            (0xC7A1CDBB, 0x2117156A, 0x9195589E, 0xE7D29F04, 0x69A044A7),   # Axiom Coven, Blood Maturity
            (0xCC89847E, 0x9E8BC6AF, 0x40E68109, 0xA77D3ED1, 0xAB03C6C4),   # Aura Purge, Bond of Emptying
            (0xCC89847C, 0x9E8BC6AD, 0x40E6810B, 0xA77D3ED3, 0xAB03C6C5),   # Solo Clade, Bond of Preparation
            (0xCC89847A, 0x9E8BC6AB, 0x40E6810D, 0xA77D3ED5, 0xAB03C6C6),   # Terra Bide, Bond of the Uprooted
        ),
    },
}

# {class: {kind: ((place, exotic), ...)}}: of each the one of Year 3.
EXOTICS = {
    TITAN: {
        'sweat': (
            (3, 0xE9BECC83),   # Twilight Garrison
            (4, 0xFE61E591),   # Peregrine Greaves
            (4, 0x93CA911F),   # Dunemarchers
            (4, 0xFE61E590),   # Mk. 44 Stand Asides
            (1, 0x38241DAD),   # An Insurmountable Skullfort
            (3, 0x9EA2D5FB),   # The Armamentarium
            (2, 0x0942D1FD),   # Immolation Fists
            (1, 0x38241DAB),   # Eternal Warrior
            (1, 0x233ADD25),   # The Taikonaut
            (2, 0xB61E6934),   # ACD/0 Feedback Fence
        ),
        'sherpa': (
            (1, 0x38241DAF),   # Helm of Saint-14
            (3, 0x9EA2D5FA),   # Crest of Alpha Lupi
            (3, 0x9EA2D5FB),   # The Armamentarium
            (1, 0x38241DAC),   # The Glasshouse
            (2, 0xB61E6937),   # Ruin Wings
            (2, 0xB61E6936),   # No Backup Plans
            (1, 0x233ADD24),   # Empyrean Bellicose
            (1, 0x38241DAE),   # Helm of Inmost Light
        ),
        'grinder': (
            (1, 0x38241DAE),   # Helm of Inmost Light
            (1, 0x38241DAC),   # The Glasshouse
            (2, 0x0942D1FC),   # Thagomizers
            (2, 0xB61E6937),   # Ruin Wings
            (4, 0x93CA911F),   # Dunemarchers
            (3, 0xE9BECC83),   # Twilight Garrison
            (3, 0x9EA2D5FA),   # Crest of Alpha Lupi
            (4, 0xFE61E590),   # Mk. 44 Stand Asides
            (1, 0x233ADD24),   # Empyrean Bellicose
        ),
        'casual': (
            (1, 0x233ADD25),   # The Taikonaut
            (2, 0x0942D1FC),   # Thagomizers
            (1, 0x38241DAF),   # Helm of Saint-14
            (2, 0x0942D1FD),   # Immolation Fists
            (1, 0x38241DAB),   # Eternal Warrior
            (2, 0xB61E6936),   # No Backup Plans
        ),
    },
    HUNTER: {
        'sweat': (
            (1, 0x3EDE6BB7),   # Graviton Forfeit
            (4, 0x69D11F2B),   # Bones of Eao
            (2, 0x56EB30D0),   # Young Ahamkara's Spine
            (2, 0x56EB30D2),   # Khepri's Sting
            (2, 0x84290507),   # Sealed Ahamkara Grasps
            (3, 0xABD244F8),   # Crest of Alpha Lupi
            (4, 0x69D11F2A),   # Radiant Dance Machines
            (2, 0x84290506),   # Shinobu's Vow
            (4, 0x531F0D49),   # Fr0st-EE5
            (1, 0x5A9FFE5A),   # ATS/8 ARACHNID
        ),
        'sherpa': (
            (1, 0x5A9FFE5D),   # Celestial Nighthawk
            (1, 0x5A9FFE58),   # Achlyophage Symbiote
            (3, 0xABD244F9),   # Lucky Raspberry
            (3, 0x06499331),   # ATS/8 Tarantella
            (3, 0xABD244F8),   # Crest of Alpha Lupi
            (1, 0x5A9FFE5B),   # Mask of the Third Man
            (2, 0x56EB30D1),   # Don't Touch Me
            (1, 0x3EDE6BB6),   # Skyburners Annex
        ),
        'grinder': (
            (1, 0x5A9FFE59),   # Knucklehead Radar
            (3, 0xABD244F9),   # Lucky Raspberry
            (4, 0x69D11F2B),   # Bones of Eao
            (4, 0x531F0D49),   # Fr0st-EE5
            (1, 0x5A9FFE5D),   # Celestial Nighthawk
            (1, 0x3EDE6BB6),   # Skyburners Annex
            (3, 0x06499331),   # ATS/8 Tarantella
            (2, 0x56EB30D0),   # Young Ahamkara's Spine
            (4, 0x69D11F2A),   # Radiant Dance Machines
        ),
        'casual': (
            (1, 0x5A9FFE5B),   # Mask of the Third Man
            (1, 0x5A9FFE59),   # Knucklehead Radar
            (2, 0x56EB30D1),   # Don't Touch Me
            (1, 0x5A9FFE58),   # Achlyophage Symbiote
            (2, 0x84290506),   # Shinobu's Vow
            (1, 0x3EDE6BB7),   # Graviton Forfeit
        ),
    },
    WARLOCK: {
        'sweat': (
            (4, 0x879BC5D0),   # Transversive Steps
            (2, 0x3F59DC77),   # Ophidian Aspect
            (2, 0x3F59DC76),   # The Impossible Machines
            (2, 0x4C0647E0),   # Claws of Ahamkara
            (1, 0x5A8FD714),   # The Ram
            (3, 0xD512CA36),   # Voidfang Vestments
            (3, 0xACC4403A),   # Alchemist's Raiment
            (1, 0xA596DFEE),   # Astrocyte Verse
            (1, 0xA596DFEF),   # THE STAG
            (1, 0x5A8FD710),   # Skull of Dire Ahamkara
        ),
        'sherpa': (
            (1, 0x5A8FD712),   # Light Beyond Nemesis
            (1, 0x5A8FD713),   # Obsidian Mind
            (3, 0xD512CA34),   # Purifier Robes
            (3, 0xD512CA37),   # Heart of the Praxic Fire
            (2, 0x4C0647E3),   # Nothing Manacles
            (3, 0xD512CA35),   # Starfire Protocol
            (1, 0x5A8FD711),   # Apotheosis Veil
            (2, 0x4C0647E1),   # Sunbreakers
        ),
        'grinder': (
            (2, 0x4C0647E1),   # Sunbreakers
            (3, 0xD512CA37),   # Heart of the Praxic Fire
            (1, 0x5A8FD713),   # Obsidian Mind
            (4, 0x879BC5D0),   # Transversive Steps
            (3, 0xD512CA36),   # Voidfang Vestments
            (3, 0xD512CA35),   # Starfire Protocol
            (2, 0x4C0647E0),   # Claws of Ahamkara
            (1, 0x5A8FD712),   # Light Beyond Nemesis
            (2, 0x3F59DC76),   # The Impossible Machines
        ),
        'casual': (
            (1, 0xA596DFEF),   # THE STAG
            (1, 0x5A8FD710),   # Skull of Dire Ahamkara
            (3, 0xD512CA34),   # Purifier Robes
            (2, 0x4C0647E3),   # Nothing Manacles
            (1, 0x5A8FD711),   # Apotheosis Veil
            (1, 0x5A8FD714),   # The Ram
        ),
    },
}

# {class: ((place, piece), ...)}: helmets and class items that belong to no set.
ODD = {
    TITAN: (
        (1, 0x81611C2C),   # Helmet of the Jade Rabbit
        (1, 0x81611C2F),   # Crash Helmet
        (1, 0xA5E5F374),   # Cultist's Helm
        (1, 0xEDCEB928),   # Imperieuse Helm
        (1, 0xE564BEA6),   # Darkblade Helm
        (1, 0x8154426D),   # The Waiting Crown
        (1, 0x5D3C5655),   # Lantern Horns
        (5, 0x1C27C871),   # Spirit of Saturn
        (5, 0x1C27C870),   # Thalor's Golden Maul
        (5, 0x1C27C873),   # Year 1993
        (5, 0x1C27C872),   # Freeholder's Memory
        (5, 0x1C27C875),   # Moctezuma-Polyphonic
        (5, 0x1C27C874),   # Honor of Cormorant
        (5, 0x1C27C877),   # Deep Stone Crypt
        (5, 0x1C27C876),   # Season of Ages XII
        (5, 0x50A86163),   # Devils' Mark
        (5, 0x50A86162),   # Kings' Mark
        (5, 0x50A86161),   # Kells' Mark
    ),
    HUNTER: (
        (1, 0xFBB605E0),   # Helm of the Jade Rabbit
        (1, 0xFBB605E3),   # Racing Helmet
        (1, 0x343C3E28),   # Cultist's Cover
        (1, 0xB5D0F824),   # Sidhe Sign Helm
        (1, 0xE6D6DF40),   # Hood of Malok
        (1, 0xC803F1F9),   # The Waiting Crown
        (1, 0x1DBB00B3),   # Snow Angel Horns
        (5, 0x8276E0DF),   # Legend of Six Coyotes
        (5, 0x8276E0DE),   # Cloud Walker Tribute
        (5, 0x8276E0DD),   # Cult/Trinary Star
        (5, 0x8276E0DC),   # Quantum-Phoenix Blue
        (5, 0x8276E0DB),   # Dead Zone Revolution
        (5, 0x8276E0DA),   # Strength of the Pack
        (5, 0x8276E0D9),   # Cosmic Joke
        (5, 0x8276E0D8),   # Venom of Ikaheka
        (5, 0x9C2DEFD6),   # Cloak of Taniks
        (5, 0xC572B3CD),   # Devils' Disguise
        (5, 0xC572B3CC),   # Kings' Mantle
        (5, 0xC572B3CF),   # Kells' Cloak
    ),
    WARLOCK: (
        (1, 0x80309411),   # Headpiece of the Jade Rabbit
        (1, 0x80309412),   # Racing Wings
        (1, 0xEB3851FB),   # Cultist's Hood
        (1, 0x7DFF1CC5),   # Holocide Helm
        (1, 0xA982E647),   # Devouring Maw
        (1, 0xE03CC5D0),   # The Waiting Crown
        (1, 0xDA661400),   # Crystalline Rays
        (5, 0x781773FC),   # Union of the Consensus
        (5, 0x781773FD),   # Spirit of the Vulture
        (5, 0x781773FE),   # Ulan-Tan's Burial Ring
        (5, 0x781773FF),   # The Five Lives of Albios
        (5, 0x781773F8),   # Seal of the Twin Eagle
        (5, 0x781773F9),   # Binary Lazarus
        (5, 0x781773FA),   # Harlequin Pendulum
        (5, 0x781773FB),   # White Polygon Construct
        (5, 0xB7EAABA6),   # Devils' Bond
        (5, 0xB7EAABA7),   # Kings' Bond
        (5, 0xB7EAABA4),   # Kells' Bond
    ),
}

# {kind: (shader, ...)}. No shader is in two of them.
SHADERS = {
    'sweat': (
        0x68DD47A6,   # Superblack
        0x184BE3CA,   # Chatterwhite
        0x71A2D4E6,   # Glowhoo
        0xDAD5F435,   # God of War
        0xB66E5E84,   # Revenant
        0xDAD5F438,   # Thunderdevil
        0x26D7DE58,   # Bloodpact
        0xDDC7EAC6,   # Achilles
        0xCA162312,   # Trial by Ordeal
        0xB66E5E87,   # The Hanged Man
        0xB66E5E86,   # The Nowhere
        0xCA162317,   # Devilswept
        0xCA162315,   # Judgment Cast
        0x6C27B138,   # Midas
        0x6C27B139,   # Candy Apple
        0x6C27B13D,   # White Tiger
        0x3E9A2EC0,   # Malevolence
        0xC8BC5633,   # Million Million
        0xC8BC5632,   # Goldspiral
        0x3E9A2EC2,   # Laurel Wreath
        0xE06925B5,   # Bright Laurel
        0xCA162316,   # Kingswind
        0xDAD5F439,   # Broadsword
        0xDAD5F437,   # Frostfire
        0x3E9A2EC5,   # Barrage
        0x3E9A2EC1,   # Weldfire
        0x74152DCC,   # Pallas Victorious
        0xF525EE91,   # Nefertiti AK
        0xF525EE93,   # Cleopatra AK
        0xDDC7EAC4,   # Beowulf
        0x0B96ADC8,   # Double Banshee
        0xE06925B3,   # Hallow
    ),
    'sherpa': (
        0x0B96ADC9,   # Oracle 99
        0xBD527B1B,   # Ascendant Plane
        0x084CD4A5,   # Dawncaller
        0x98ABE5AE,   # The Old Guard
        0x994BA206,   # Infinite Link
        0x35875866,   # Nanopoesis
        0xF50E3965,   # Abydos Common
        0xF50E3966,   # Amduat Ink
        0xF50E3967,   # Aaru's Passage
        0x4507868E,   # Antique Land
        0x4B526EE0,   # Perilous Quest
        0x4B526EE1,   # Knight-Errant
        0x5B8EC8C4,   # The Blast of War
        0xCE2AA854,   # The Devoted
        0x35875867,   # Incarnadine
        0xFA323B46,   # Banner Unbroken
        0x3E9A2EC6,   # Timeglass
        0x0B96ADCB,   # Barrier Ethos
        0xCA162314,   # Wolfcurse
        0xF06E0B95,   # The Queen's Web
        0xE60DB741,   # Unquiet Spirit
        0x0C0E073A,   # Yesternight
        0xE60DB742,   # Sea of Tears
        0xE60DB740,   # Candlelight
        0x3E9A2EC7,   # Dance of Bones
        0x71A2D4E7,   # Cryptographic
        0x6C27B130,   # Ghast
        0x6C27B131,   # Magma
        0x0C0E073C,   # Kingspyre
        0x6C27B13A,   # Dawn's Return
        0x26D7DE59,   # Lunar Elegy
        0xDDC7EAC7,   # Gilgamesh
    ),
    'grinder': (
        0xAFCF6912,   # Arctic Proxy
        0x335A9C18,   # Babylon 9191
        0xB66E5E85,   # Bittersteel
        0x335A9C1B,   # Carthage 0100
        0x335A9C1A,   # Tyre 4770
        0x335A9C19,   # Nineveh 8611
        0xB2308E53,   # Atlantean 5055
        0xB2308E50,   # Blue Marble
        0xBD527B19,   # Bone Marrow
        0x3E9A2EC4,   # Brushfire
        0xFB04E86C,   # Burnt Marshmallow
        0xDDC7EAC5,   # Cicero
        0xFB04E86D,   # Cyan Stars
        0xB62C5780,   # Debt Unpaid
        0x0C0E0738,   # Feud Unfading
        0xF06E0B94,   # Fortuna Burn
        0x0B96ADCA,   # Lost City
        0xB62C5781,   # Mercurial Dawn
        0xFB04E86E,   # Mostly Cloudy
        0x98ABE5AB,   # Nebula Glow
        0x6C27B13F,   # Oasis
        0xDAD5F430,   # Polar Oak
        0xDAD5F434,   # Provincial Royale
        0x98ABE5AA,   # SUROS Minimalist
        0x6C27B13E,   # Solarize
        0xAFCF6913,   # Substance 321
        0x98ABE5A8,   # Sulfur Burnish
        0xDAD5F436,   # Undercity
        0xBD527B18,   # Vena Cava
        0x0B96ADCF,   # Walkabout
        0xF525EE92,   # Themisto
        0xF525EE90,   # Amalthea
    ),
    'casual': (
        0x0B96ADCC,   # Sparklepony
        0xDFB3B292,   # Rosegold
        0x30770B6E,   # Valentine
        0xDFB3B293,   # Prism Dancer
        0xDAD5F432,   # Jester Apogee
        0xDAD5F433,   # Aurora Blur
        0xB2308E52,   # Autumn Splendor
        0xE06925B2,   # Azura
        0x0C0E0739,   # Beltane
        0xB2308E57,   # Chrysanthemum
        0x26D7DE5A,   # Cytherean Bloom
        0x98ABE5A9,   # Electric Aquarius
        0x6C27B13B,   # Hoarfrost
        0x74152DCD,   # Imogen's Fire
        0xFB04E86F,   # Iris Germanica
        0x4507868D,   # Lion Dancer
        0xE11EF3D9,   # Middaye
        0xE06925B0,   # Midnight Lumos
        0xE06925B1,   # Momentum's Pride
        0xE06925B6,   # Phosphore
        0xAB54F69F,   # Prayer of Nepal
        0xE11EF3D8,   # Predawne
        0x26D7DE5B,   # Refraction Melt
        0x30770B6F,   # Rosebright
        0xE06925B4,   # Shimmer
        0x68DD47A7,   # Stolen Chalice
        0x6C27B13C,   # Sunglow
        0xE11EF3DA,   # Sunsetting
        0x4507868F,   # Surfbreaker
        0x0B96ADCD,   # The Ointment
        0xB2308E51,   # Tristesse
        0x0C0E073D,   # Chanson de Geste
    ),
}


AN_EXOTIC = {piece for kinds in EXOTICS.values() for pool in kinds.values() for _, piece in pool}


def draw(rng, kind, cls):
    """One look out of the pools: ((helmet, arms, chest, legs, class item), shader), all item hashes; no shader is None."""
    exotic, mixed, main, odd, plain = TASTE[kind]
    sets = rng.sample(SETS[cls][kind], mixed)
    pieces = [(sets[0] if rng.random() < main else rng.choice(sets))[place - 1] for place in PLACES]
    for place in (HELMET, CLASS_ITEM):
        if rng.random() < odd:
            pieces[place - 1] = rng.choice([piece for where, piece in ODD[cls] if where == place])
    if rng.random() < exotic:
        place, piece = rng.choice(EXOTICS[cls][kind])
        pieces[place - 1] = piece
    return tuple(pieces), None if rng.random() < plain else rng.choice(SHADERS[kind])


def ways(name, kind, cls):
    """What somebody could wear, their own look first: then the same in other colours, then something else altogether."""
    rng = random.Random(f'look:{cls}:{kind}:{name}')
    pieces, shader = draw(rng, kind, cls)
    yield pieces, shader
    for other in rng.sample(SHADERS[kind], len(SHADERS[kind])):
        yield pieces, other
    for _ in range(200):
        yield draw(rng, kind, cls)


def look(name, kind, cls):
    return next(ways(name, kind, cls))


def alike(one, other):
    """Would you take one for the other? Four of five pieces the same, or the same colours on two of them or on the same exotic."""
    same = [a for a, b in zip(one[0], other[0]) if a == b]
    return len(same) > 3 or one[1] == other[1] and (len(same) > 1 or not AN_EXOTIC.isdisjoint(same))


def outfits(here, cls, taken=()):
    """{bot: look} for {bot: name}: everybody's own, but whoever looks like somebody before them (or like one of `taken`, the player's) changes the
    colours, and if that is not enough the rest. Somebody nobody knows is left out; so is everybody of a class that has no pools."""
    out, seen = {}, list(taken)
    for bot, name in sorted(here.items()) if cls in SETS else ():
        kind = next((kind for kind, names in people.NAMES.items() if name in names), None)
        if kind is None:
            continue
        out[bot] = next((way for way in ways(name, kind, cls) if not any(alike(way, s) for s in seen)), look(name, kind, cls))
        seen.append(out[bot])
    return out


def how_many(cls, kind):
    """How many different looks this kind has in this class."""
    exotic, mixed, _, odd, plain = TASTE[kind]
    n = len(SETS[cls][kind])

    def mixes(places):
        """Ways to fill so many places from at most `mixed` of the n sets."""
        onto = lambda k: sum((-1) ** (k - j) * math.comb(k, j) * j ** places for j in range(k + 1))      # (all k of them used)
        return sum(math.comb(n, k) * onto(k) for k in range(mixed + 1))

    spare = {place: sum(where == place for where, _ in ODD[cls]) if odd else 0 for place in (HELMET, CLASS_ITEM)}
    armour = 0
    for taken in [place for place, _ in EXOTICS[cls][kind]] + [None] * (exotic < 1):       # where the exotic is, if there is one
        free = [place for place in PLACES if place != taken]
        a, b = (spare[place] if place in free else 0 for place in (HELMET, CLASS_ITEM))
        armour += mixes(len(free)) + (a + b) * mixes(len(free) - 1) + a * b * mixes(len(free) - 2)
    return armour * (len(SHADERS[kind]) + (plain > 0))
