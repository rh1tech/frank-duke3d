/* frank-duke3d — the memory map: the SDK's memmap_default.ld (SDK 2.2.0)
 * plus PSRAM (CS1, 8 MB at 0x11000000), with frank-sdk's ld/memmap_frank.ld
 * symbols (its constructor copies .psram_data and zeroes .psram_bss before
 * any C++ constructor; its heap takes the PSRAM after them). The game
 * library's data goes to PSRAM, the renderer's hot code and tables to SRAM;
 * .sram_hot sits between __bss_start__ and __bss_end__, so crt0 zeroes it.
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later */

/* Based on GCC ARM embedded samples.
   Defines the following symbols for use by code:
    __exidx_start
    __exidx_end
    __etext
    __data_start__
    __preinit_array_start
    __preinit_array_end
    __init_array_start
    __init_array_end
    __fini_array_start
    __fini_array_end
    __data_end__
    __bss_start__
    __bss_end__
    __end__
    end
    __HeapLimit
    __StackLimit
    __StackTop
    __stack (== StackTop)
*/

MEMORY
{
    INCLUDE "pico_flash_region.ld"
    RAM(rwx) : ORIGIN =  0x20000000, LENGTH = 492k
    STACK_RAM(rw) : ORIGIN = 0x2007B000, LENGTH = 20k   /* frank-sw: core 0's stack; 12 KB used at most in the demos */
    SCRATCH_X(rwx) : ORIGIN = 0x20080000, LENGTH = 4k
    SCRATCH_Y(rwx) : ORIGIN = 0x20081000, LENGTH = 4k
    PSRAM(rw) : ORIGIN = 0x11000000, LENGTH = 8M
}

ENTRY(_entry_point)

SECTIONS
{
    .flash_begin : {
        __flash_binary_start = .;
    } > FLASH

    /* The bootrom will enter the image at the point indicated in your
       IMAGE_DEF, which is usually the reset handler of your vector table.

       The debugger will use the ELF entry point, which is the _entry_point
       symbol, and in our case is *different from the bootrom's entry point.*
       This is used to go back through the bootrom on debugger launches only,
       to perform the same initial flash setup that would be performed on a
       cold boot.
    */

    .text : {
        __logical_binary_start = .;
        KEEP (*(.vectors))
        KEEP (*(.binary_info_header))
        __binary_info_header_end = .;
        KEEP (*(.embedded_block))
        __embedded_block_end = .;
        KEEP (*(.reset))
        /* TODO revisit this now memset/memcpy/float in ROM */
        /* bit of a hack right now to exclude all floating point and time critical (e.g. memset, memcpy) code from
         * FLASH ... we will include any thing excluded here in .data below by default */
        *(.init)
        *libgcc.a:cmse_nonsecure_call.o
        /* frank-sw: also the engine's cache (cache1d.c, pragmas.c) and the
         * microSD driver (SDIO), from the board's profile. The game's own hot
         * code (frank-duke) is marked .time_critical where the profile shows it.
         * frank-shadowwarrior: the renderer (engine.c, a-c.c), libc's mem* routines
         * and core 1's audio (MultiVoc mixers, MIDI sequencer, AL_MIDI,
         * emu8950) run from SRAM: they fall through to .data below. */
        /* frank-sw: the engine's cold code (loading, saving, the 2D map,
         * screenshots, start-up, text) stays in flash, for SRAM room for the
         * renderer's tables (.sram_hot) */
        *engine.c.o(.text.saveoldboard .text.drawmapview .text.loadoldboard .text.initengine .text.drawline256 .text.loadpics .text.saveboard .text.setgamemode .text.loadboard .text.screencapture_png .text.screencapture .text.readv6sect .text.readv5sect .text.makepalookup .text.loadtile.part.0 .text.printext256 .text.screencapture_openfile .text.setpalettefade .text.writepcxline .text.screencapture_writeframe.isra.0 .text.screencapture_writepngline .text.setbrightness .text.initspritelists .text.allocatepermanenttile .text.uninitengine .text.preinitengine .text.qloadkvx .text.buildprintf .text.setvgapalette .text.buildsetlogfile .text.screencapture_writepcxline .text.buildputs .text.fillpolygon .text.copytilepiece .text.squarerotatetile .text.getclosestcol .text.setview .text.setaspect .text.hitscan .text.neartag .text.clippoly)
        /* frank-duke: more code that runs from SRAM by its file but is called
         * at start-up, at a level load or on a key (shooting, using), back
         * in flash for SRAM room for the game's hot functions */
        *cache1d.c.o(.text.dfwrite .text.initgroupfile .text.klistpath .text.kopen4load .text.lzwcompress .text.klistaddentry)
        *emu8950.c.o(.text.OPL_new)
        *midi.c.o(.text.MIDI_PlaySong)
        *multivoc.c.o(.text.MV_Init .text.MV_PlayLoopedWAV)
        *sd_sdio.c.o(.text.card_init .text.write_blocks)
        *sdio_rp2350.cpp.o(.text.rp2350_sdio_init)
        *(EXCLUDE_FILE(*libgcc.a: *libc.a:*mem*.o *libg.a:*mem*.o *libm.a: *engine.c.o *a-c.c.o *emu8950.c.o *opl_frank.c.o *al_midi.c.o *midi.c.o *multivoc.c.o *mix.c.o *mixst.c.o *driver_frank.c.o *pragmas.c.o *cache1d.c.o *sdio_rp2350.cpp.o *sd_sdio.c.o) .text*)
        *(.fini)
        /* Pull all c'tors into .text */
        *crtbegin.o(.ctors)
        *crtbegin?.o(.ctors)
        *(EXCLUDE_FILE(*crtend?.o *crtend.o) .ctors)
        *(SORT(.ctors.*))
        *(.ctors)
        /* Followed by destructors */
        *crtbegin.o(.dtors)
        *crtbegin?.o(.dtors)
        *(EXCLUDE_FILE(*crtend?.o *crtend.o) .dtors)
        *(SORT(.dtors.*))
        *(.dtors)

        . = ALIGN(4);
        /* preinit data */
        PROVIDE_HIDDEN (__preinit_array_start = .);
        KEEP(*(SORT(.preinit_array.*)))
        KEEP(*(.preinit_array))
        PROVIDE_HIDDEN (__preinit_array_end = .);

        . = ALIGN(4);
        /* init data */
        PROVIDE_HIDDEN (__init_array_start = .);
        KEEP(*(SORT(.init_array.*)))
        KEEP(*(.init_array))
        PROVIDE_HIDDEN (__init_array_end = .);

        . = ALIGN(4);
        /* finit data */
        PROVIDE_HIDDEN (__fini_array_start = .);
        *(SORT(.fini_array.*))
        *(.fini_array)
        PROVIDE_HIDDEN (__fini_array_end = .);

        *(.eh_frame*)
        . = ALIGN(4);
    } > FLASH

    /* Note the boot2 section is optional, and should be discarded if there is
       no reference to it *inside* the binary, as it is not called by the
       bootrom. (The bootrom performs a simple best-effort XIP setup and
       leaves it to the binary to do anything more sophisticated.) However
       there is still a size limit of 256 bytes, to ensure the boot2 can be
       stored in boot RAM.

       Really this is a "XIP setup function" -- the name boot2 is historic and
       refers to its dual-purpose on RP2040, where it also handled vectoring
       from the bootrom into the user image.
    */

    .boot2 : {
        __boot2_start__ = .;
        *(.boot2)
        __boot2_end__ = .;
    } > FLASH

    ASSERT(__boot2_end__ - __boot2_start__ <= 256,
        "ERROR: Pico second stage bootloader must be no more than 256 bytes in size")

    .rodata : {
        *(EXCLUDE_FILE(*libgcc.a: *libc.a:*lib_a-mem*.o *libm.a: *emu8950.c.o) .rodata*)
        *(.srodata*)
        . = ALIGN(4);
        *(SORT_BY_ALIGNMENT(SORT_BY_NAME(.flashdata*)))
        . = ALIGN(4);
    } > FLASH

    .ARM.extab :
    {
        *(.ARM.extab* .gnu.linkonce.armextab.*)
    } > FLASH

    __exidx_start = .;
    .ARM.exidx :
    {
        *(.ARM.exidx* .gnu.linkonce.armexidx.*)
    } > FLASH
    __exidx_end = .;

    /* Machine inspectable binary information */
    . = ALIGN(4);
    __binary_info_start = .;
    .binary_info :
    {
        KEEP(*(.binary_info.keep.*))
        *(.binary_info.*)
    } > FLASH
    __binary_info_end = .;
    . = ALIGN(4);

    .ram_vector_table (NOLOAD): {
        *(.ram_vector_table)
    } > RAM

    .uninitialized_data (NOLOAD): {
        . = ALIGN(4);
        *(.uninitialized_data*)
    } > RAM

    .data : {
        __data_start__ = .;
        *(vtable)

        *(.time_critical*)

        /* remaining .text and .rodata; i.e. stuff we exclude above because we want it in RAM */
        *(.text*)
        . = ALIGN(4);
        *(.rodata*)
        . = ALIGN(4);

        /* frank-sw: not the game's: its initialised tables go to .psram_data */
        /* frank-duke: the renderer's small initialised globals (as its
         * small .bss in .sram_hot) */
        *libduke.a:engine.c.o(
            .data.clipmoveboxtracenum .data.artfil .data.searchx .data.capturename .data.hitscangoaly .data.hitscangoalx .data.xdimen .data.smostwallcnt
            .data.pow2long .data.pow2char .data.editorgridextent .data.mapversion .data.curgamma .data.oxyaspect .data.oviewingrange .data.oxdimen
            .data.beforedrawrooms .data.dommxoverlay .data.voxxdimen)
        *libduke.a:global.c.o(
            .data.bufferjitter .data.numfreezebounces .data.movesperpacket .data.dukefriction .data.weaponsandammosprites .data.respawnitemtime .data.respawnactortime .data.skill_names
            .data.volume_names .data.spriteqamount .data.gc)
        *libduke.a:game.c.o(
            .data.which_demo .data.gameeditionname .data.oyrepeat .data.sendmessagecommand .data.confilename .data.sbarscale)
        *libduke.a:player.c.o(
            .data.weapon_sprites .data.mouseyaxismode)
        *libduke.a:gamedef.c.o(
            .data.compilefile .data.conversion)
        *libduke.a:premap.c.o(
            .data.useprecache .data.which_palookup)
        *libduke.a:sounds.c.o(
            .data.MusicVoice)
        *libduke.a:cache1d.c.o(
            .data.filehan .data.groupfil)
        *(EXCLUDE_FILE(*libduke.a:) .data*)
        *(EXCLUDE_FILE(*libduke.a:) .sdata*)

        . = ALIGN(4);
        *(.after_data.*)
        . = ALIGN(4);
        /* preinit data */
        PROVIDE_HIDDEN (__mutex_array_start = .);
        KEEP(*(SORT(.mutex_array.*)))
        KEEP(*(.mutex_array))
        PROVIDE_HIDDEN (__mutex_array_end = .);

        *(.jcr)
        . = ALIGN(4);
    } > RAM AT> FLASH

    .tdata : {
        . = ALIGN(4);
		*(.tdata .tdata.* .gnu.linkonce.td.*)
        /* All data end */
        __tdata_end = .;
    } > RAM AT> FLASH
    PROVIDE(__data_end__ = .);

    /* __etext is (for backwards compatibility) the name of the .data init source pointer (...) */
    __etext = LOADADDR(.data);

    /* frank-sw: the game's initialised data in PSRAM, loaded from flash and
     * copied there by frank_preinit (before .psram_bss in the region) */
    .psram_data : {
        . = ALIGN(8);
        __psram_data_start__ = .;
        *libduke.a:*(.data .data.* .sdata .sdata.*)
        *(.psram_data*)
        . = ALIGN(8);
        __psram_data_end__ = .;
    } > PSRAM AT> FLASH
    __psram_data_load__ = LOADADDR(.psram_data);

    .tbss (NOLOAD) : {
        . = ALIGN(4);
        __bss_start__ = .;
        __tls_base = .;
        *(.tbss .tbss.* .gnu.linkonce.tb.*)
        *(.tcommon)

        __tls_end = .;
    } > RAM

    /* frank-blood: small arrays read all the time stay in SRAM, claimed here
     * before .psram_bss takes the rest of the game's zero-initialised data.
     * Zeroed by crt0 with .bss (between __bss_start__ and __bss_end__). */
    .sram_hot (NOLOAD) : {
        . = ALIGN(8);
        __sram_hot_start = .;
        /* frank-sw: the engine's sector table and sprite lists, read all the
         * time by the renderer and by updatesectorz's scans of every sector
         * (the room-over-room levels scan ~1200 sectors a frame): from PSRAM
         * they missed the cache on every sector; and the normal shade table
         * (engine.c loadpalette), read for every pixel */
        *libduke.a:engine.c.o(.bss.sector .bss.headspritesect .bss.headspritestat .bss.nextspritesect .bss.nextspritestat .bss.frank_palookup0)
        /* and the renderer's tables read at random: krecip's reciprocals (per
         * pixel on slopes and sprites), the row offsets, shade tables, sines,
         * the per-column clip limits */
        *libduke.a:engine.c.o(.bss.reciptable .bss.ylookup .bss.palookup .bss.sintable .bss.gotpic .bss.gotsector .bss.umost .bss.dmost .bss.lwall .bss.swall .bss.uwall .bss.dwall .bss.uplc .bss.dplc .bss.startumost .bss.startdmost)
        /* frank-duke: and the renderer's small globals (256 bytes or less:
         * its state, the span loops' parameters), read on every column and
         * span: in PSRAM the texture reads pushed them out of the XIP cache.
         * The list is the build's small .bss sections of these files
         * (a name that no longer exists matches nothing). */
        *libduke.a:engine.c.o(
            .bss.scan_found.1 .bss.scan_from.2 .bss.cachedebug .bss.preinitcalled .bss.palfadedelta .bss.palfadergb .bss.totalclocklock .bss.bakwindowy2
            .bss.bakwindowx2 .bss.bakwindowy1 .bss.bakwindowx1 .bss.bakxsiz .bss.bakframeplace .bss.setviewcnt .bss.mirrorsy2 .bss.mirrorsx2
            .bss.mirrorsy1 .bss.mirrorsx1 .bss.inpreparemirror .bss.artfilplc .bss.artfilnum .bss.numtilefiles .bss.artfilename .bss.searchstat
            .bss.searchwall .bss.searchsector .bss.searchy .bss.searchit .bss.editstatus .bss.captureatnextpage .bss.capturecount .bss.numbunches
            .bss.numhits .bss.numscans .bss.permtail .bss.permhead .bss.clipsectnum .bss.hitwalls .bss.clipnum .bss.colscan
            .bss.colhere .bss.transluc .bss.highlightcnt .bss.linehighlight .bss.pointhighlight .bss.startsectnum .bss.startang .bss.startposz
            .bss.startposy .bss.startposx .bss.qsetmode .bss.sectorbordercnt .bss.globalz .bss.globaly .bss.globalx .bss.globalzx
            .bss.globaly3 .bss.globalx3 .bss.globaly2 .bss.globalx2 .bss.globaly1 .bss.globalx1 .bss.globalbufplc .bss.globalorientation
            .bss.globalyscale .bss.globalzd .bss.globalshiftval .bss.globalpicnum .bss.globalshade .bss.globalypanning .bss.globalxpanning .bss.globalyshift
            .bss.globalxshift .bss.bufplce .bss.palookupoffse .bss.vince .bss.vplce .bss.asm3 .bss.asm4 .bss.asm2
            .bss.asm1 .bss.viewingrangerecip .bss.globparaflorclip .bss.globparaceilclip .bss.globalcisibility .bss.globalpisibility .bss.globalhisibility .bss.globalvisibility
            .bss.globvis .bss.globaldclip .bss.globaluclip .bss.globalpalwritten .bss.sinviewingrangeglobalang .bss.cosviewingrangeglobalang .bss.singlobalang .bss.cosglobalang
            .bss.globalpal .bss.globalcursectnum .bss.globalang .bss.globalhoriz .bss.globalposz .bss.globalposy .bss.globalposx .bss.horizycent
            .bss.horizlookup2 .bss.horizlookup .bss.ysi .bss.xsi .bss.rzi2 .bss.ryi2 .bss.rxi2 .bss.rzi
            .bss.ryi .bss.rxi .bss.nry2 .bss.nrx2 .bss.nry1 .bss.nrx1 .bss.frameoffset .bss.ydimenscale
            .bss.ydimen .bss.wy2 .bss.wx2 .bss.wy1 .bss.wx1 .bss.xdimscale .bss.xdimenscale .bss.halfxdimen
            .bss.xdimenrecip .bss.maskwallcnt .bss.smostcnt .bss.logfile .bss.engineerrstr .bss.fpuasm .bss.cachesize .bss.artsize
            .bss.lastageclock .bss.pic .bss.artversion .bss.espbak .bss.ebpbak .bss.globalpolytype .bss.gammabrightness .bss.curbrightness
            .bss.lookups .bss.distrecipxdimen .bss.nytoofar .bss.nytooclose .bss.novoxmips .bss.captureformat .bss.gotsector .bss.automapping
            .bss.show2dsector .bss.numtiles .bss.pskybits .bss.windowy2 .bss.windowx2 .bss.windowy1 .bss.windowx1 .bss.parallaxvisibility
            .bss.visibility .bss.parallaxyscale .bss.parallaxyoffs .bss.showinvisibility .bss.parallaxtype .bss.numpalookups .bss.randomseed .bss.numframes
            .bss.totalclock .bss.numwalls .bss.numsectors .bss.validmodecnt .bss.viewingrange .bss.tallscreen .bss.widescreen .bss.pixelaspect
            .bss.xyaspect .bss.yxaspect .bss.numpages .bss.ydim .bss.xdim .bss.spritesortcnt .bss.guniqhudid)
        *libduke.a:a-c.c.o(
            .bss.gtrans .bss.ghlinepal .bss.gpal .bss.gbuf .bss.gpinc .bss.gbyinc .bss.gbxinc .bss.glogy
            .bss.glogx .bss.transmode .bss.bpl)
        *libduke.a:pragmas.c.o(
            .bss.dmval)
        /* frank-duke: the same for the game's small globals (the players',
         * the current level's state) */
        *libduke.a:global.c.o(
            .bss.nextvoxid .bss.startofdynamicinterpolations .bss.numinterpolations .bss.totalmemory .bss.cloudtotalclock .bss.cloudy .bss.cloudx .bss.clouds
            .bss.numclouds .bss.otherminlag .bss.mymaxlag .bss.myminlag .bss.sbar .bss.seenineblastradius .bss.bouncemineblastradius .bss.morterblastradius
            .bss.shrinkerblastradius .bss.tripbombblastradius .bss.pipebombblastradius .bss.rpgblastradius .bss.everyothertime .bss.gamequit .bss.lasermode .bss.freezerhurtowner
            .bss.camerashitable .bss.myname .bss.show_shareware .bss.movefifoplc .bss.fakemovefifoplc .bss.multiflag .bss.multiwhat .bss.multipos
            .bss.multiwho .bss.myreturntocenter .bss.myhardlanding .bss.myonground .bss.myjumpingtoggle .bss.myjumpingcounter .bss.mycursectnum .bss.omyang
            .bss.myang .bss.omyhorizoff .bss.myhorizoff .bss.omyhoriz .bss.myhoriz .bss.myzvel .bss.omyz .bss.myz
            .bss.myyvel .bss.omyy .bss.myy .bss.myxvel .bss.omyx .bss.myx .bss.impact_damage .bss.rtsplaying
            .bss.env_music_fn .bss.music_select .bss.typebuflen .bss.typebuf .bss.display_mirror .bss.music_pointer .bss.parsing_actor .bss.killit_flag
            .bss.warning .bss.error .bss.textptr .bss.labeltype .bss.label .bss.labelcnt .bss.labelcode .bss.insptr
            .bss.scriptptr .bss.groupfile .bss.ototalclock .bss.horiz .bss.angvel .bss.svel .bss.vel .bss.playerquitflag
            .bss.ready2send .bss.playerreadyflag .bss.movefifoend .bss.screenpeek .bss.movefifosendplc .bss.avgbits .bss.avghorz .bss.avgavel
            .bss.avgsvel .bss.avgfvel .bss.loc .bss.dsync .bss.syncvaltottail .bss.syncvaltail .bss.syncvalhead .bss.syncstat
            .bss.pub .bss.pus .bss.po .bss.fricyv .bss.fricxv .bss.numplayersprites .bss.earthquaketime .bss.loadfromgrouponly
            .bss.title_zoom .bss.designertime .bss.partime .bss.betaname .bss.current_menu .bss.mirrorcnt .bss.mirrorsector .bss.mirrorwall
            .bss.camsprite .bss.numcyclers .bss.animatesect .bss.animatecnt .bss.animatevel .bss.animategoal .bss.animateptr .bss.numanimwalls
            .bss.spriteqloc .bss.max_ammo_amount .bss.max_armour_amount .bss.max_player_health .bss.lockclock .bss.neartaghitdist .bss.neartagsprite .bss.neartagwall
            .bss.neartagsector .bss.global_random)
        *libduke.a:game.c.o(
            .bss.z.1 .bss.in_menu .bss.frank_demoname .bss.gametype .bss.screencaptured .bss.nonsharedtimer .bss.cheatbuflen .bss.cheatbuf
            .bss.tempwallptr .bss.inputloc .bss.framecnt .bss.frameval .bss.user_quote_time .bss.quotebotgoal .bss.quotebot .bss.recbuf
            .bss.nomorelogohack .bss.screencapt .bss.restorepalette .bss.frecfilep .bss.memorycheckoveride .bss.rtsptr .bss.actor_tog .bss.debug_on
            .bss.totalreccnt .bss.recfilep .bss.CachePrintMode .bss.netsuccess .bss.endnetparam .bss.netparam .bss.firstdemofile .bss.CommandFakeMulti
            .bss.CommandGrps .bss.CommandPaths .bss.CommandWeaponChoice .bss.CommandName .bss.CommandMap .bss.CommandMusicToggleOff .bss.CommandSoundToggleOff .bss.qe
            .bss.playerswhenstarted .bss.cameraclock .bss.cameradist)
        *libduke.a:player.c.o(
            .bss.dashow2dsector .bss.clipmovecount .bss.goalplayer .bss.goalsprite .bss.goalwall .bss.goalsect .bss.goaly .bss.goalx
            .bss.lastinfo .bss.omyaimstat .bss.myaimstat .bss.myaimmode .bss.fistsign .bss.lastvisinc .bss.lastcontroltime .bss.turnheldtime)
        *libduke.a:actors.c.o(
            .bss.otherp .bss.frank_nimoved)
        *libduke.a:gamedef.c.o(
            .bss.g_sp .bss.g_t .bss.g_x .bss.g_p .bss.g_i .bss.num_squigilly_brackets .bss.parsing_state .bss.checking_ifelse
            .bss.line_number .bss.total_lines)
        *libduke.a:sector.c.o(
            .bss.haltsoundhack)
        *libduke.a:sounds.c.o(
            .bss.menunum .bss.MusicPaused .bss.MusicLen .bss.MusicPtr .bss.MusicIsWaveform .bss.numenvsnds .bss.backflag)
        *libduke.a:cache1d.c.o(
            .bss.lzwbuf3 .bss.lzwbuf2 .bss.lzwbuflock .bss.lzwbuf5 .bss.lzwbuf4 .bss.lzwbuf1 .bss.filepos .bss.filegrp
            .bss.gfileoffs .bss.gfilelist .bss.groupfilpos .bss.gnumfiles .bss.numgroupfiles .bss.pathsearchmode .bss.maxsearchpathlen .bss.searchpathhead
            .bss.agecount .bss.cacnum .bss.cachestart .bss.zerochar .bss.cachecount .bss.cachesize)
        . = ALIGN(8);
        __sram_hot_end = .;
    } > RAM

    .psram_bss (NOLOAD) : {
        . = ALIGN(8);
        __psram_bss_start__ = .;
        *libduke.a:*(.bss .bss.* COMMON)
        *(.psram_bss .psram_bss.*)
        . = ALIGN(8);
        __psram_bss_end__ = .;
    } > PSRAM

    /* frank-sdk: the PSRAM heap, to the end of the chip */
    .psram_heap (NOLOAD) : {
        . = ALIGN(4096);
        __psram_heap_start__ = .;
    } > PSRAM
    __psram_heap_end__ = ORIGIN(PSRAM) + LENGTH(PSRAM);

    .bss (NOLOAD) : {
        . = ALIGN(4);
        __tbss_end = .;

        *(SORT_BY_ALIGNMENT(SORT_BY_NAME(.bss*)))
        *(.sram_bss*) /* frank-sdk */
        *(COMMON)
        PROVIDE(__global_pointer$ = . + 2K);
        *(.sbss*)
        . = ALIGN(4);
        __bss_end__ = .;
    } > RAM

    .heap (NOLOAD):
    {
        __end__ = .;
        end = __end__;
        KEEP(*(.heap*))
    } > RAM
    /* historically on GCC sbrk was growing past __HeapLimit to __StackLimit, however
       to be more compatible, we now set __HeapLimit explicitly to where the end of the heap is */
    __HeapLimit = ORIGIN(RAM) + LENGTH(RAM);

    /* Start and end symbols must be word-aligned */
    .scratch_x : {
        __scratch_x_start__ = .;
        *(.scratch_x.hdmi_pal) /* frank-sdk: PIO HDMI's 4 KB-aligned palette table, the bank's start */
        *(.scratch_x.*)
        . = ALIGN(4);
        __scratch_x_end__ = .;
    } > SCRATCH_X AT > FLASH
    __scratch_x_source__ = LOADADDR(.scratch_x);

    .scratch_y : {
        __scratch_y_start__ = .;
        *(.scratch_y.hdmi_tab) /* frank-sdk: PIO HDMI's 4 KB-aligned table, the bank's start */
        *(.scratch_y.*)
        . = ALIGN(4);
        __scratch_y_end__ = .;
    } > SCRATCH_Y AT > FLASH
    __scratch_y_source__ = LOADADDR(.scratch_y);

    /* .stack*_dummy section doesn't contains any symbols. It is only
     * used for linker to calculate size of stack sections, and assign
     * values to stack symbols later
     *
     * stack1 section may be empty/missing if platform_launch_core1 is not used */

    /* by default we put core 0 stack at the end of scratch Y, so that if core 1
     * stack is not used then all of SCRATCH_X is free.
     */
    .stack1_dummy (NOLOAD):
    {
        *(.stack1*)
    } > SCRATCH_X
    /* frank-shadowwarrior: core 0's stack at the top of main SRAM (20 KB
     * here); the game's call chains overflowed 4 KB of SCRATCH_Y into
     * core 1's stack in SCRATCH_X. */
    .stack_dummy (NOLOAD):
    {
        . = . + 20K;
    } > STACK_RAM

    .flash_end : {
        KEEP(*(.embedded_end_block*))
        PROVIDE(__flash_binary_end = .);
    } > FLASH =0xaa

    /* stack limit is poorly named, but historically is maximum heap ptr */
    __StackLimit = ORIGIN(STACK_RAM);
    __StackOneTop = ORIGIN(SCRATCH_X) + LENGTH(SCRATCH_X);
    __StackTop = ORIGIN(STACK_RAM) + LENGTH(STACK_RAM);
    __StackOneBottom = __StackOneTop - SIZEOF(.stack1_dummy);
    __StackBottom = ORIGIN(STACK_RAM);
    PROVIDE(__stack = __StackTop);

    /* picolibc and LLVM */
    PROVIDE (__heap_start = __end__);
    PROVIDE (__heap_end = __HeapLimit);
    PROVIDE( __tls_align = MAX(ALIGNOF(.tdata), ALIGNOF(.tbss)) );
    PROVIDE( __tls_size_align = (__tls_size + __tls_align - 1) & ~(__tls_align - 1));
    PROVIDE( __arm32_tls_tcb_offset = MAX(8, __tls_align) );

    /* llvm-libc */
    PROVIDE (_end = __end__);
    PROVIDE (__llvm_libc_heap_limit = __HeapLimit);

    /* Check if data + heap + stack exceeds RAM limit */
    ASSERT(__StackLimit >= __HeapLimit, "region RAM overflowed")
    /* frank-sdk */
    PROVIDE(__frank_flash_reserve = LENGTH(FLASH));
    ASSERT(__flash_binary_end <= ORIGIN(FLASH) + __frank_flash_reserve,
        "frank-sdk: the firmware runs into the flash it reserved after itself (__frank_flash_reserve)")

    ASSERT( __binary_info_header_end - __logical_binary_start <= 1024, "Binary info must be in first 1024 bytes of the binary")
    ASSERT( __embedded_block_end - __logical_binary_start <= 4096, "Embedded block must be in first 4096 bytes of the binary")

    /* todo assert on extra code */
}

