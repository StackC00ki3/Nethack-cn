/* $NHDT-Header: NetHack 5.0 pager.c 2026/06/20_22:26:43 NetHack-5.0:1.304 $ */
/* Copyright (c) Stichting Mathematisch Centrum, Amsterdam, 1985. */
/*-Copyright (c) Robert Patrick Rankin, 2018. */
/* NetHack may be freely redistributed.  See license for details. */

/*
 * This file contains the command routines dowhatis() and dohelp() and
 * a few other help related facilities such as data.base lookup.
 */

#include "hack.h"
#include "dlb.h"

staticfn boolean is_swallow_sym(int);
staticfn int append_str(char *, const char *) NONNULLPTRS;
staticfn void trap_description(char *, int, coordxy, coordxy) NONNULLARG1;
staticfn void look_at_object(char *, coordxy, coordxy, int) NONNULLARG1;
staticfn void look_at_monster(char *, char *, struct monst *,
                                               coordxy, coordxy) NONNULLARG13;
/* lookat() can return Null */
staticfn struct permonst *lookat(coordxy, coordxy, char *, char *) NONNULLPTRS;
staticfn boolean checkfile(char *, struct permonst *, unsigned,
                                                            char *) NO_NNARGS;
staticfn int add_cmap_descr(int, int, int, int, coord,
                          const char *, const char *,
                          boolean *, const char **, char *) NONNULLPTRS;
staticfn void look_region_nearby(coordxy *, coordxy *, coordxy *, coordxy *,
                               boolean) NONNULLPTRS;
staticfn void look_all(boolean, boolean);
staticfn void look_traps(boolean);
staticfn void look_engrs(boolean);
staticfn void do_supplemental_info(char *, struct permonst *,
                                                         boolean) NONNULLPTRS;
staticfn void whatdoes_help(void);
staticfn void docontact(void);
staticfn void dispfile_help(void);
staticfn void dispfile_shelp(void);
staticfn void dispfile_optionfile(void);
staticfn void dispfile_optmenu(void);
staticfn void dispfile_license(void);
staticfn void dispfile_debughelp(void);
staticfn void dispfile_usagehelp(void);
staticfn void hmenu_doextversion(void);
staticfn void hmenu_dohistory(void);
staticfn void hmenu_dowhatis(void);
staticfn void hmenu_dowhatdoes(void);
staticfn void hmenu_doextlist(void);
staticfn void domenucontrols(void);
#ifdef PORT_HELP
extern void port_help(void);
#endif
staticfn char *setopt_cmd(char *) NONNULL NONNULLARG1;
staticfn boolean add_quoted_engraving(coordxy, coordxy, char *, boolean)
                                                                  NONNULLARG3;

enum checkfileflags {
    chkfilNone     = 0,
    chkfilUsrTyped = 1,
    chkfilDontAsk  = 2,
    chkfilIaCheck  = 4,
};

static const char invisexplain[] = "记忆中的, 看不见的, 生物",
           altinvisexplain[] = "看不见的生物"; /* for clairvoyance */

/* Returns "true" for characters that could represent a monster's stomach. */
staticfn boolean
is_swallow_sym(int c)
{
    int i;

    for (i = S_sw_tl; i <= S_sw_br; i++)
        if ((int) gs.showsyms[i] == c)
            return TRUE;
    return FALSE;
}

/* Append " or "+new_str to the end of buf if new_str doesn't already exist
   as a substring of buf.  Return 1 if the string was appended, 0 otherwise.
   It is expected that buf is of size BUFSZ. */
staticfn int
append_str(char *buf, const char *new_str)
{
    static const char sep[] = "或"; //很危险, 我也不知道为什么
    size_t oldlen, space_left;

    if (strstri(buf, new_str))
        return 0; /* already present */

    oldlen = strlen(buf);
    if (oldlen >= BUFSZ - 1) {
        if (oldlen > BUFSZ - 1)
            impossible("append_str: 'buf' contains %lu characters.",
                       (unsigned long) oldlen);
        return 0; /* no space available */
    }

    /* some space available, but not necessarily enough for full append */
    space_left = BUFSZ - 1 - oldlen;  /* space remaining in buf */
    (void) strncat(buf, sep, space_left);
    if (space_left > sizeof sep - 1)
        (void) strncat(buf, new_str, space_left - (sizeof sep - 1));
    return 1; /* something was appended, possibly just part of " or " */
}

/* shared by monster probing (via query_objlist!) as well as lookat() */
char *
self_lookat(char *outbuf)
{
    char race[QBUFSZ], trapbuf[QBUFSZ];

    /* include race with role unless polymorphed */
    race[0] = '\0';
    if (!Upolyd)
        Sprintf(race, "%s", gu.urace.adj);
    Sprintf(outbuf, "%s名为%s的%s%s",
            /* being blinded may hide invisibility from self */
            (Invis && (senseself() || !Blind)) ? "隐形的" : "", svp.plname, race, /*修改语序:(Invis && (senseself() || !Blind)) ? "隐形的" : "", race,*/
            pmname(&mons[u.umonnum], Ugender)); /*修改语序:pmname(&mons[u.umonnum], Ugender), svp.plname);*/
    if (u.usteed)
        Sprintf(eos(outbuf), ", 骑在%s上", y_monnam(u.usteed));
    if (u.uundetected || (Upolyd && U_AP_TYPE)
        || visible_region_at(u.ux, u.uy))
        mhidden_description(&gy.youmonst,
                            MHID_PREFIX | MHID_ARTICLE | MHID_REGION,
                            eos(outbuf));
    if (Punished)
        Sprintf(eos(outbuf), ", 被锁链拴在%s上",
                uball ? ansimpleoname(uball) : "什么都没有?");
    if (u.utrap) /* bear trap, pit, web, in-floor, in-lava, tethered */
        Sprintf(eos(outbuf), ", %s", trap_predicament(trapbuf, 0, FALSE));
    return outbuf;
}

/* format a description of 'mon's health for look_at_monster(), done_in_by();
   result isn't Healer-specific (not trained for arbitrary creatures) */
char *
monhealthdescr(struct monst *mon, boolean addspace, char *outbuf)
{
#if 0   /* [disable this for the time being] */
    int mhp_max = max(mon->mhpmax, 1), /* bullet proofing */
        pct = (mon->mhp * 100) / mhp_max;

    if (mon->mhp >= mhp_max)
        Strcpy(outbuf, "uninjured");
    else if (mon->mhp <= 1 || pct < 5)
        Sprintf(outbuf, "%s%s", (mon->mhp > 0) ? "nearly " : "",
                !nonliving(mon->data) ? "deceased" : "defunct");
    else
        Sprintf(outbuf, "%swounded",
                (pct >= 95) ? "barely "
                : (pct >= 80) ? "slightly "
                  : (pct < 20) ? "heavily "
                    : "");
    if (addspace)
        (void) strkitten(outbuf, ' ');
#else
    nhUse(mon);
    nhUse(addspace);
    *outbuf = '\0';
#endif
    return outbuf;
}

/* copy a trap's description into outbuf[] */
staticfn void
trap_description(char *outbuf, int tnum, coordxy x, coordxy y)
{
    /*
     * Trap detection used to display a bear trap at locations having
     * a trapped door or trapped container or both.  They're semi-real
     * traps now (defined trap types but not part of ftrap chain).
     */
    if (trapped_chest_at(tnum, x, y))
        Strcpy(outbuf, "有陷阱的箱子"); /* might actually be a large box */
    else if (trapped_door_at(tnum, x, y))
        Strcpy(outbuf, "有陷阱的门"); /* not "trap door"... */
    else
        Strcpy(outbuf, trapname(tnum, FALSE));
    return;
}

/* describe a hidden monster; used for look_at during extended monster
   detection and for probing; also when looking at self and camera feedback */
void
mhidden_description(
    struct monst *mon,   /* hidden monster to describe */
    unsigned mhid_flags, /* controls optional aspects of description */
    char *outbuf)        /* output buffer */
{
    struct obj *otmp;
    const char *what;
    NhRegion *reg;
    size_t buflen;
    boolean incl_prefix = (mhid_flags & MHID_PREFIX) != 0,
            incl_article = (mhid_flags & MHID_ARTICLE) != 0,
            show_altmon = (mhid_flags & MHID_ALTMON) != 0,
            force_region = (mhid_flags & MHID_REGION) != 0;
    boolean fakeobj, isyou = (mon == &gy.youmonst);
    coordxy x = isyou ? u.ux : mon->mx, y = isyou ? u.uy : mon->my;
    int glyph = (svl.level.flags.hero_memory && !isyou) ? levl[x][y].glyph
                                                       : glyph_at(x, y);

    *outbuf = '\0';
    if (M_AP_TYPE(mon) == M_AP_FURNITURE
        || M_AP_TYPE(mon) == M_AP_OBJECT) {
        if (incl_prefix)
            Strcpy(outbuf, " (正在模仿");
        if (M_AP_TYPE(mon) == M_AP_FURNITURE) {
            what = defsyms[mon->mappearance].explanation;
            if (incl_article)
                Sprintf(eos(outbuf), "一%s%s",
                        terrain_classifier(mon->mappearance), what);
            else
                Strcat(outbuf, what);
            Strcat(outbuf, ")");
        } else if (M_AP_TYPE(mon) == M_AP_OBJECT
                   /* remembered glyph, not glyph_at() which is 'mon' */
                   && glyph_is_object(glyph)) {
 objfrommap:
            otmp = (struct obj *) 0;
            fakeobj = object_from_map(glyph, x, y, &otmp);
            what = (otmp && otmp->otyp != STRANGE_OBJECT)
                   ? simpleonames(otmp)
                   : obj_descr[STRANGE_OBJECT].oc_name;
            if (incl_article && (!otmp || otmp->quan == 1L))
                Sprintf(eos(outbuf), "一%s%s",
                        otmp ? obj_classifier(otmp) : "个", what);
            else
                Strcat(outbuf, what);

            if (fakeobj && otmp) {
                otmp->where = OBJ_FREE; /* object_from_map set to OBJ_FLOOR */
                dealloc_obj(otmp); /* has no contents */
            }
        } else {
            Strcat(outbuf, something);
        }
    } else if (M_AP_TYPE(mon) == M_AP_MONSTER) {
        if (show_altmon) {
            if (incl_prefix)
                Strcat(outbuf, " (伪装成");
            what = pmname(&mons[mon->mappearance], Mgender(mon));
            if (incl_prefix)
                what = an_pmname(&mons[mon->mappearance], Mgender(mon)); //同上
            Strcat(outbuf, what); Strcat(outbuf, ")"); /*危险:删掉第二句*/
        }
    } else if (isyou ? u.uundetected : mon->mundetected) {
        Strcpy(outbuf, " (藏在");
        if (hides_under(mon->data)) {
            Strcat(outbuf, "下面)");
            /* remembered glyph, not glyph_at() which is 'mon' */
            if (glyph_is_object(glyph))
                goto objfrommap;
            Strcat(outbuf, something);
        } else if (is_hider(mon->data)) {
            Sprintf(eos(outbuf), " (在%s上)",
                    ceiling_hider(mon->data) ? "天花板"
                       : surface(x, y)); /* trapper */
        } else {
            if (mon->data->mlet == S_EEL && is_pool(x, y))
                Strcat(outbuf, " (在浑水里)");
        }
    }

    /* FIXME: <x,y> isn't right when looking at long worm tails */
    if ((reg = visible_region_at(x, y)) != 0
        && (buflen = strlen(outbuf)) < BUFSZ - 1) {
        int r = (u.xray_range > 1) ? u.xray_range : 1;

        /* at present, hero must be next to the monster; being able to see
           from the hero's spot to the monster's spot would be much better,
           but a visible region marks all its spots as can't-be-seen, so
           this monster's spot is !cansee and !couldsee [maybe we need an
           additional vision bit for "hero's side of edge of gas cloud"?] */
        if (distu(x, y) <= r * (r + 1) || force_region) {
            int rglyph = reg->glyph;
            boolean poison_gas = (glyph_is_cmap(rglyph)
                                  && glyph_to_cmap(rglyph) == S_poisoncloud);

            Snprintf(eos(outbuf), BUFSZ - buflen, " (被卷入%s云中)",
                     poison_gas ? "毒气" : "蒸汽");
        }
    }
}

/* extracted from lookat(); also used by namefloorobj() */
boolean
object_from_map(
    int glyph,
    coordxy x, coordxy y,
    struct obj **obj_p)
{
    boolean fakeobj = FALSE, mimic_obj = FALSE;
    struct monst *mtmp;
    struct obj *otmp;
    int glyphotyp = glyph_is_object(glyph) ? glyph_to_obj(glyph)
                    /* if not an object, probably a detected chest trap */
                    : glyph_is_cmap(glyph) /* assume trapped chest|door */
                      ? (sobj_at(CHEST, x, y) ? CHEST : LARGE_BOX)
                      : STRANGE_OBJECT;

    *obj_p = (struct obj *) 0;
    /* TODO: check inside containers in case glyph came from detection */
    if ((otmp = sobj_at(glyphotyp, x, y)) == 0)
        for (otmp = svl.level.buriedobjlist; otmp; otmp = otmp->nobj)
            if (otmp->ox == x && otmp->oy == y && otmp->otyp == glyphotyp)
                break;

    /* there might be a mimic here posing as an object */
    mtmp = m_at(x, y);
    if (mtmp && is_obj_mappear(mtmp, (unsigned) glyphotyp)) {
        otmp = 0;
        mimic_obj = TRUE;
    } else
        mtmp = 0;

    if (!otmp || otmp->otyp != glyphotyp) {
        /* this used to exclude STRANGE_OBJECT; now caller deals with it */
        if (OBJ_NAME(objects[glyphotyp])) {
            /* map shows a regular object, but one that's not actually here */
            otmp = mksobj(glyphotyp, FALSE, FALSE);
        } else {
            /* map shows a non-item that holds an extra object type (shown
               on map due to hallucination) for a name which might have been
               shuffled into play but wasn't (or was shuffled out of play);
               pick another item that is a regular one in same object class */
            otmp = mkobj(objects[glyphotyp].oc_class, FALSE);
            /* mkobj() doesn't provide any no-init option; however, there
               aren't any extra tool items (or statues) so we won't get here
               for tools and don't need to check for and delete container
               contents or extinguish lights on the temporary object */
        }
        /* even though we pass False for mksobj()'s 'init' arg, corpse-rot,
           egg-hatch, and figurine-transform timers get initialized */
        if (otmp->timed)
            obj_stop_timers(otmp);
        fakeobj = TRUE;
        if (otmp->oclass == COIN_CLASS)
            otmp->quan = 2L; /* to force pluralization */
        else if (otmp->otyp == SLIME_MOLD)
            otmp->spe = svc.context.current_fruit; /* give it a type */
        if (mtmp && has_mcorpsenm(mtmp)) { /* mimic as corpse/statue */
            if (otmp->otyp == SLIME_MOLD)
                /* override svc.context.current_fruit to avoid
                     look, use 'O' to make new named fruit, look again
                   giving different results when current_fruit changes */
                otmp->spe = MCORPSENM(mtmp);
            else
                otmp->corpsenm = MCORPSENM(mtmp);
        } else if (otmp->otyp == CORPSE && glyph_is_body(glyph)) {
            otmp->corpsenm = glyph_to_body_corpsenm(glyph);
        } else if (otmp->otyp == STATUE && glyph_is_statue(glyph)) {
            otmp->corpsenm = glyph_to_statue_corpsenm(glyph);
        }
        if (otmp->otyp == LEASH)
            otmp->leashmon = 0;
        /* extra fields needed for shop price with doname() formatting */
        otmp->where = OBJ_FLOOR;
        otmp->ox = x, otmp->oy = y;
        otmp->no_charge = (otmp->otyp == STRANGE_OBJECT && costly_spot(x, y));
    }
    /* if located at adjacent spot, mark it as having been seen up close
       (corpse type will be known even if dknown is 0, so we don't need a
       touch check for cockatrice corpse--we're looking without touching) */
    if (otmp && next2u(x, y) && !Blind && !Hallucination
        /* redundant: we only look for an object which matches current
           glyph among floor and buried objects; when !Blind, any buried
           object's glyph will have been replaced by whatever is present
           on the surface as soon as we moved next to its spot */
        && (fakeobj || otmp->where == OBJ_FLOOR) /* not buried */
        /* terrain mode views what's already known, doesn't learn new stuff */
        && !iflags.terrainmode) /* so don't set dknown when in terrain mode */
        observe_object(otmp); /* if a pile, clearly see the top item only */
    if (fakeobj && mtmp && mimic_obj
        && (otmp->dknown || (M_AP_FLAG(mtmp) & M_AP_F_DKNOWN))) {
        mtmp->m_ap_type |= M_AP_F_DKNOWN;
        observe_object(otmp);
    }
    *obj_p = otmp;
    return fakeobj; /* when True, caller needs to dealloc *obj_p */
}

staticfn void
look_at_object(
    char *buf, /* output buffer */
    coordxy x, coordxy y,
    int glyph)
{
    struct obj *otmp = 0;
    boolean fakeobj = object_from_map(glyph, x, y, &otmp);

    if (otmp) {
        Strcpy(buf, (otmp->otyp != STRANGE_OBJECT)
                     ? distant_name(otmp, otmp->dknown ? doname_with_price
                                                       : doname_vague_quan)
                     : obj_descr[STRANGE_OBJECT].oc_name);
        if (fakeobj) {
            otmp->where = OBJ_FREE; /* object_from_map set it to OBJ_FLOOR */
            dealloc_obj(otmp), otmp = NULL; /* has no contents */
        }
    } else {
        Strcpy(buf, something); /* sanity precaution */
    }

    if (otmp && otmp->where == OBJ_BURIED)
        Strcat(buf, " (埋在地里)");
    /* check TREE before STONE due to level.flags.arboreal */
    else if (IS_TREE(levl[x][y].typ))
        /* "dangling": "hanging" could imply that it's growing on this tree */
        Snprintf(eos(buf), BUFSZ - strlen(buf), " (%s在树上)",
                 (otmp && is_treefruit(otmp)) ? "挂" : "卡");
    else if (levl[x][y].typ == STONE || levl[x][y].typ == SCORR)
        Strcat(buf, " (嵌在石头里)");
    else if (IS_WALL(levl[x][y].typ) || levl[x][y].typ == SDOOR)
        Strcat(buf, " (嵌在墙壁里)");
    else if (closed_door(x, y))
        Strcat(buf, " (嵌在门里)");
    else if (is_pool(x, y))
        Strcat(buf, " (在水里)");
    else if (is_lava(x, y))
        Strcat(buf, " (在熔岩里)"); /* [can this ever happen?] */
    return;
}

staticfn void
look_at_monster(
    char *buf, char *monbuf, /* buf: output, monbuf: optional output */
    struct monst *mtmp,
    coordxy x, coordxy y)
{
    char *name, monnambuf[BUFSZ], healthbuf[BUFSZ];
    boolean accurate = !Hallucination;

    name = (mtmp->data == &mons[PM_COYOTE] && accurate)
              ? coyotename(mtmp, monnambuf)
              : distant_monnam(mtmp, ARTICLE_NONE, monnambuf);
    Sprintf(buf, "%s%s%s%s",
            accurate ? monhealthdescr(mtmp, TRUE, healthbuf) : "",
            (mtmp->mtame && accurate)
                ? "驯服的"
                : (mtmp->mpeaceful && accurate)
                    ? "和平的"
                    : "",
            name,
            (mtmp->mx != x || mtmp->my != y)
                ? ((mtmp->isshk && accurate) ? "的尾巴" : "的尾巴")
                : ""); /*修改语序:懒得复制*/
    if (u.ustuck == mtmp) {
        if (u.uswallow || iflags.save_uswallow) /* monster detection */
            Strcat(buf, digests(mtmp->data) ? " (正在吞咽你)"
                                            : " (正在吞没你)");
        else
            Strcat(buf, (Upolyd && sticks(gy.youmonst.data))
                          ? " (被抓住)" : " (抓住你)");
    }
    /* if mtmp isn't able to move (other than because it is a type of
       monster that never moves), say so [excerpt from mstatusline() for
       stethoscope or wand of probing] */
    if (mtmp->mfrozen)
        /* unfortunately mfrozen covers temporary sleep and being busy
           (donning armor, for instance) as well as paralysis */
        Strcat(buf, " (因麻痹/睡眠/忙碌无法移动");
    else if (mtmp->msleeping)
        /* sleeping for an indeterminate duration */
        Strcat(buf, " (睡着)");
    else if ((mtmp->mstrategy & STRAT_WAITMASK) != 0)
        /* arbitrary reason why it isn't moving */
        Strcat(buf, " (沉思)");

    if (mtmp->mleashed)
        Strcat(buf, " (被你拴住)");
    if (mtmp->mtrapped && cansee(mtmp->mx, mtmp->my)) {
        struct trap *t = t_at(mtmp->mx, mtmp->my);
        int tt = t ? t->ttyp : NO_TRAP;

        /* newsym lets you know of the trap, so mention it here */
        if (tt == BEAR_TRAP || is_pit(tt) || tt == WEB) {
            Sprintf(eos(buf), " (被困在%s里)", an(trapname(tt, FALSE)));
            t->tseen = 1;
        }
    }

    /* we know the hero sees a monster at this location, but if it's shown
       due to persistent monster detection he might remember something else */
    if (mtmp->mundetected || M_AP_TYPE(mtmp) || visible_region_at(x, y))
        mhidden_description(mtmp, MHID_PREFIX | MHID_ARTICLE | MHID_REGION,
                            eos(buf));

    if (monbuf) {
        unsigned how_seen = howmonseen(mtmp);

        monbuf[0] = '\0';
        if (how_seen != 0 && how_seen != MONSEEN_NORMAL) {
            if (how_seen & MONSEEN_NORMAL) {
                Strcat(monbuf, "正常视力");
                how_seen &= ~MONSEEN_NORMAL;
                /* how_seen can't be 0 yet... */
                if (how_seen)
                    Strcat(monbuf, ", ");
            }
            if (how_seen & MONSEEN_SEEINVIS) {
                Strcat(monbuf, "看见隐形");
                how_seen &= ~MONSEEN_SEEINVIS;
                if (how_seen)
                    Strcat(monbuf, ", ");
            }
            if (how_seen & MONSEEN_INFRAVIS) {
                Strcat(monbuf, "夜视");
                how_seen &= ~MONSEEN_INFRAVIS;
                if (how_seen)
                    Strcat(monbuf, ", ");
            }
            if (how_seen & MONSEEN_TELEPAT) {
                Strcat(monbuf, "心灵感应");
                how_seen &= ~MONSEEN_TELEPAT;
                if (how_seen)
                    Strcat(monbuf, ", ");
            }
            if (how_seen & MONSEEN_XRAYVIS) {
                /* Eyes of the Overworld */
                Strcat(monbuf, "X光视觉");
                how_seen &= ~MONSEEN_XRAYVIS;
                if (how_seen)
                    Strcat(monbuf, ", ");
            }
            if (how_seen & MONSEEN_DETECT) {
                Strcat(monbuf, "怪物探测");
                how_seen &= ~MONSEEN_DETECT;
                if (how_seen)
                    Strcat(monbuf, ", ");
            }
            if (how_seen & MONSEEN_WARNMON) {
                if (Hallucination) {
                    Strcat(monbuf, "偏执性妄想");
                } else {
                    unsigned long mW = (svc.context.warntype.obj
                                        | svc.context.warntype.polyd),
                                  m2 = mtmp->data->mflags2;
                    const char *whom = ((mW & M2_HUMAN & m2) ? "人类"
                                        : (mW & M2_ELF & m2) ? "精灵"
                                          : (mW & M2_ORC & m2) ? "兽人"
                                            : (mW & M2_DEMON & m2) ? "恶魔"
                                              : pmname(mtmp->data,
                                                       Mgender(mtmp)));

                    Sprintf(eos(monbuf), "%s警报", makeplural(whom));
                }
                how_seen &= ~MONSEEN_WARNMON;
                if (how_seen)
                    Strcat(monbuf, ", ");
            }
            /* should have used up all the how_seen bits by now */
            if (how_seen) {
                impossible("lookat: unknown method of seeing monster");
                Sprintf(eos(monbuf), "(%u)", how_seen);
            }
        } /* seen by something other than normal vision */
    } /* monbuf is non-null */
}

/* describe a pool location's contents; might return a static buffer so
   caller should use it or copy it before calling waterbody_name() again
   [5.0: moved here from mkmaze.c] */
const char *
waterbody_name(coordxy x, coordxy y)
{
    static char pooltype[40];
    schar ltyp;
    boolean hallucinate = Hallucination && !program_state.gameover;

    if (!isok(x, y))
        return "饮料"; /* should never happen */
    ltyp = SURFACE_AT(x, y);

    if (ltyp == LAVAPOOL) {
        Snprintf(pooltype, sizeof pooltype, "%s", hliquid("熔岩"));
        return pooltype;
    } else if (ltyp == ICE) {
        if (!hallucinate)
            return "冰";
        Snprintf(pooltype, sizeof pooltype, "冰%s", hliquid("水"));
        return pooltype;
    } else if (ltyp == POOL) {
        Snprintf(pooltype, sizeof pooltype, "%s池", hliquid("水"));
        return pooltype;
    } else if (ltyp == MOAT) {
        /* a bit of extra flavor over general moat */
        if (hallucinate) {
            Snprintf(pooltype, sizeof pooltype, "深%s", hliquid("水"));
            return pooltype;
        } else if (Is_medusa_level(&u.uz)) {
            /* somewhat iffy since ordinary stairs can take you beneath,
               but previous generic "water" was rather anti-climactic */
            return "浅海";
        } else if (Is_juiblex_level(&u.uz)) {
            return "沼泽";
        } else if (Role_if(PM_SAMURAI) && Is_qstart(&u.uz)) {
            /* samurai quest home level has two isolated moat spots;
               they sound silly if farlook describes them as such */
            return "池塘";
        } else {
            return "护城河";
        }
    } else if (IS_WATERWALL(ltyp)) {
        if (Is_waterlevel(&u.uz))
            return "无穷的水"; /* even if hallucinating */
        Snprintf(pooltype, sizeof pooltype, "%s墙", hliquid("水"));
        return pooltype;
    } else if (ltyp == LAVAWALL) {
        Snprintf(pooltype, sizeof pooltype, "%s墙", hliquid("熔岩"));
        return pooltype;
    }
    /* default; should be unreachable */
    return "water"; /* don't hallucinate this as some other liquid */
}

char *
ice_descr(coordxy x, coordxy y, char *outbuf)
{
    static const char *const icetyp[] = {
        "硬",    /* 0: not melting */
        "坚固的",   /* 1: more than 1000 turns left */
        "稳定的",   /* 2: 101..1000 turns left */
        "不稳的", /* 3:  51..100 turns left */
        "薄",     /* 4:  15..50 turns left */
        "松软的",   /* 5:   1..14 turns left; matches Warning on ice */
    };
    /* same formula as is used in distant_name() for objects */
    int r = (u.xray_range > 2) ? u.xray_range : 2,
        neardist = (r * r) * 2 - r; /* same as r*r + r*(r-1) */

    iflags.ice_rating = -1; /* secondary output, for 'mention_decor' */
    if (SURFACE_AT(x, y) != ICE) {
        Sprintf(outbuf, "[冰:%d?]", (int) levl[x][y].typ);
    } else if ((distu(x, y) > neardist
                || (!cansee(x, y) && (!u_at(x, y) || Levitation)))
               && !gd.decor_levitate_override) { /* probe_decor(pickup.c) */
        Strcpy(outbuf, waterbody_name(x, y)); /* "ice" or "frozen <liquid>" */
    } else {
        long time_left = spot_time_left(x, y, MELT_ICE_AWAY);

        /* other, real ice thickness/strength terminology exists but seems
           to be too unfamiliar for nethack's use */
        iflags.ice_rating = !time_left ? 0                /* solid */
                            : (time_left > 1000L) ? 1     /* sturdy */
                              : (time_left > 100L) ? 2    /* steady */
                                : (time_left > 50L) ? 3   /* unsteady */
                                  : (time_left > 14L) ? 4 /* thin */
                                    : 5;                  /* slushy */
        Sprintf(outbuf, "%s%s", icetyp[(int) iflags.ice_rating],
                waterbody_name(x, y));
    }
    return outbuf;
}

/*
 * Return the name of the glyph found at (x,y).
 * If not hallucinating and the glyph is a monster, also monster data.
 */
staticfn struct permonst *
lookat(coordxy x, coordxy y, char *buf, char *monbuf)
{
    struct monst *mtmp = (struct monst *) 0;
    struct permonst *pm = (struct permonst *) 0;
    int glyph;

    buf[0] = monbuf[0] = '\0';
    glyph = glyph_at(x, y);
    if (u_at(x, y) && canspotself()
        && !(iflags.save_uswallow
             && glyph == mon_to_glyph(u.ustuck, rn2_on_display_rng))
        && (!iflags.terrainmode || (iflags.terrainmode & TER_MON) != 0)) {
        /* fill in buf[] */
        (void) self_lookat(buf);

        /* file lookup can't distinguish between "gnomish wizard" monster
           and correspondingly named player character, always picking the
           former; force it to find the general "wizard" entry instead */
        if (Role_if(PM_WIZARD) && Race_if(PM_GNOME) && !Upolyd)
            pm = &mons[PM_WIZARD];

        /* When you see yourself normally, no explanation is appended
           (even if you could also see yourself via other means).
           Sensing self while blind or swallowed is treated as if it
           were by normal vision (cf canseeself()). */
        if ((Invisible || u.uundetected) && !Blind
            && !(u.uswallow || iflags.save_uswallow)) {
            unsigned how = 0;

            if (Infravision)
                how |= 1;
            if (Unblind_telepat)
                how |= 2;
            if (Detect_monsters)
                how |= 4;

            if (how)
                Sprintf(eos(buf), " [看见: %s%s%s%s%s]",
                        (how & 1) ? "夜视" : "",
                        /* add comma if telep and infrav */
                        ((how & 3) > 2) ? ", " : "",
                        (how & 2) ? "心灵感应" : "",
                        /* add comma if detect and (infrav or telep or both) */
                        ((how & 7) > 4) ? "," : "",
                        (how & 4) ? "怪物探测" : "");
        }
    } else if (u.uswallow) {
        /* when swallowed, we're only called for spots adjacent to hero,
           and blindness doesn't prevent hero from feeling what holds him */
        Sprintf(buf, "%s的内部", mon_nam(u.ustuck));
        pm = u.ustuck->data;
    } else if (glyph_is_monster(glyph)) {
        if ((mtmp = m_at(x, y)) != 0) {
            look_at_monster(buf, monbuf, mtmp, x, y);
            pm = mtmp->data;
        } else if (Hallucination) {
            /* 'monster' must actually be a statue */
            Strcpy(buf, rndmonnam((char *) 0));
        }
    } else if (glyph_is_object(glyph)) {
        look_at_object(buf, x, y, glyph); /* fill in buf[] */
    } else if (glyph_is_trap(glyph)) {
        int tnum = glyph_to_trap(glyph);

        trap_description(buf, tnum, x, y);
    } else if (glyph_is_warning(glyph)) {
        int warnindx = glyph_to_warning(glyph);

        Strcpy(buf, def_warnsyms[warnindx].explanation);
    } else if (glyph_is_invisible(glyph)) {
        Strcpy(buf, invisexplain); /* redundant; handled by caller */
    } else if (glyph_is_nothing(glyph)) {
        Strcpy(buf, "房间暗处");
    } else if (glyph_is_unexplored(glyph)) {
        if (Underwater && !Is_waterlevel(&u.uz)) {
            /* "unknown" == previously mapped but not visible when
               submerged; better terminology appreciated... */
            Strcpy(buf, (next2u(x, y)) ? "陆地" : "未知");
        } else {
            Strcpy(buf, "未探索区域");
        }
    } else if (glyph_is_cmap(glyph)) {
        int amsk;
        aligntyp algn;
        short symidx = glyph_to_cmap(glyph);

        switch (symidx) {
        case S_altar:
            amsk = altarmask_at(x, y);
            algn = Amask2align(amsk & AM_MASK);
            Sprintf(buf, "%s%s祭坛",
                    /* like endgame high priests, endgame high altars
                       are only recognizable when immediately adjacent */
                    (Is_astralevel(&u.uz) && !next2u(x, y)
                     && (amsk & AM_SANCTUM))
                        ? "阵营"
                        : align_str(algn),
                    (amsk & AM_SANCTUM) ? "主" : "");
            break;
        case S_ndoor:
            if (is_drawbridge_wall(x, y) >= 0)
                Strcpy(buf, "打开的吊桥闸门");
            else if ((levl[x][y].doormask & ~D_TRAPPED) == D_BROKEN)
                Strcpy(buf, "坏掉的门");
            else
                Strcpy(buf, "门口");
            break;
        case S_cloud:
            Strcpy(buf,
                   Is_airlevel(&u.uz) ? "云区域" : "雾/蒸汽云");
            break;
        case S_pool:
        case S_water: /* was Plane of Water, now that or "wall of water" */
        case S_lava:
        case S_lavawall:
        case S_ice: /* for hallucination; otherwise defsyms[] would be fine */
            Strcpy(buf, waterbody_name(x, y));
            break;
        case S_engroom:
        case S_engrcorr:
            Strcpy(buf, "刻字");
            break;
        case S_stone:
            if (!levl[x][y].seenv) {
                Strcpy(buf, "未探索的");
                break;
            } else if (Underwater && !Is_waterlevel(&u.uz)) {
                /* "unknown" == previously mapped but not visible when
                   submerged; better terminology appreciated... */
                Strcpy(buf, (next2u(x, y)) ? "陆地" : "未知");
                break;
            } else if (levl[x][y].typ == STONE || levl[x][y].typ == SCORR) {
                Strcpy(buf, "石头");
                break;
            }
            FALLTHROUGH;
            /*FALLTHRU*/
        default:
            Strcpy(buf, defsyms[symidx].explanation);
            break;
        }
    } else { /* not mon, obj, trap, or cmap */
        Strcpy(buf, "未探索区域");
    }
    return (pm && !Hallucination) ? pm : (struct permonst *) 0;
}

/* used to decide whether the context-sensitive inventory action menu for
   item 'otmp' should include the "/ - look up this item" choice */
boolean
ia_checkfile(struct obj *otmp)
{
    char itemnam[BUFSZ];

    /* singular() of xname() of otmp is what "/i" looks up */
    Strcpy(itemnam, singular(otmp, xname));
    return checkfile(itemnam, (struct permonst *) 0,
                     chkfilIaCheck | chkfilDontAsk, (char *) 0);
}

/*
 * Look in the "data" file for more info.  Called if the user typed in the
 * whole name (user_typed_name == TRUE), or we've found a possible match
 * with a character/glyph and flags.help is TRUE.
 *
 * NOTE: when (user_typed_name == FALSE), inp is considered read-only and
 *       must not be changed directly, e.g. via lcase(). We want to force
 *       lcase() for data.base lookup so that we can have a clean key.
 *       Therefore, we create a copy of inp _just_ for data.base lookup.
 *
 * Returns True if an entry is found, False otherwise.
 */
staticfn boolean
checkfile(
    char *inp, /* string to look up */
    struct permonst *pm, /* monster type to look up (overrides 'inp') */
    unsigned chkflags,
    char *supplemental_name)
{
    dlb *fp;
    char buf[BUFSZ], newstr[BUFSZ], givenname[BUFSZ];
    char *ep, *dbase_str;
    boolean user_typed_name = (chkflags & chkfilUsrTyped) != 0,
            without_asking = (chkflags & chkfilDontAsk) != 0,
            ia_checking = (chkflags & chkfilIaCheck) != 0;
    unsigned long txt_offset = 0L;
    winid datawin = WIN_ERR;
    boolean res = FALSE;

    fp = dlb_fopen(DATAFILE, "r");
    if (!fp) {
        pline("Cannot open 'data' file!");
        return res;
    }
    /* If someone passed us garbage, prevent fault. */
    if (!inp || strlen(inp) > (BUFSZ - 1)) {
        impossible("bad do_look buffer passed (%s)!",
                   !inp ? "null" : "too long");
        goto checkfile_done;
    }

    /* To prevent the need for entries in data.base like *ngel to account
     * for Angel and angel, make the lookup string the same for both
     * user_typed_name and picked name.
     */
    if (pm != (struct permonst *) 0 && !user_typed_name)
        dbase_str = strcpy(newstr, pm->pmnames[NEUTRAL]);
    else
        dbase_str = strcpy(newstr, inp);
    (void) lcase(dbase_str);

    /*
     * TODO:
     * The switch from xname() to doname_vague_quan() in look_at_obj()
     * had the unintended side-effect of making names picked from
     * pointing at map objects become harder to simplify for lookup.
     * We should split the prefix and suffix handling used by wish
     * parsing and also wizmode monster generation out into separate
     * routines and use those routines here.  This currently lacks
     * erosion handling and probably lots of other bits and pieces
     * that wishing already understands and most of this duplicates
     * stuff already done for wish handling or monster generation.
     */
    if (!strncmp(dbase_str, "interior of ", 12))
        dbase_str += 12;
    if (!strncmp(dbase_str, "a ", 2))
        dbase_str += 2;
    else if (!strncmp(dbase_str, "an ", 3))
        dbase_str += 3;
    else if (!strncmp(dbase_str, "一个", strlen("一个")))
        dbase_str += strlen("一个");
    else if (!strncmp(dbase_str, "the ", 4))
        dbase_str += 4;
    else if (!strncmp(dbase_str, "这个", strlen("这个")))
        dbase_str += strlen("这个");
    else if (!strncmp(dbase_str, "some ", 5))
        dbase_str += 5;
    else if (!strncmp(dbase_str, "那个", strlen("那个")))
        dbase_str += strlen("那个");
    else if (!strncmp(dbase_str, "被称为", strlen("被称为")))
        dbase_str += strlen("被称为");
    else if (!strncmp(dbase_str, "名为", strlen("名为")))
        dbase_str += strlen("被称为");
    else if (!strncmp(dbase_str, "叫做", strlen("叫做")))
        dbase_str += strlen("叫做");
    else if (digit(*dbase_str)) {
        /* remove count prefix ("2 ya") which can come from looking at map */
        while (digit(*dbase_str))
            ++dbase_str;
        if (*dbase_str == ' ')
            ++dbase_str;
    }
    if (!strncmp(dbase_str, "pair of ", 8))
        dbase_str += 8;
    if (!strncmp(dbase_str, "tame ", 5))
        dbase_str += 5;
    if (!strncmp(dbase_str, "驯服的", strlen("驯服的")))
        dbase_str += strlen("驯服的");
    if (!strncmp(dbase_str, "peaceful ", 9))
        dbase_str += 9;
    if (!strncmp(dbase_str, "和平的", strlen("和平的")))
        dbase_str += strlen("和平的");
    if (!strncmp(dbase_str, "invisible ", 10))
        dbase_str += 10;
    if (!strncmp(dbase_str, "隐形的", strlen("隐形的")))
        dbase_str += strlen("隐形的");
    if (!strncmp(dbase_str, "saddled ", 8))
        dbase_str += 8;
    if (!strncmp(dbase_str, "装有鞍的", strlen("装有鞍的")))
        dbase_str += strlen("装有鞍的");
    if (!strncmp(dbase_str, "blessed ", 8))
        dbase_str += 8;
    if (!strncmp(dbase_str, "被祝福的", strlen("被祝福的")))
        dbase_str += strlen("被祝福的");
    if (!strncmp(dbase_str, "受祝福的", strlen("受祝福的")))
        dbase_str += strlen("受祝福的");
    if (!strncmp(dbase_str, "uncursed ", 9))
        dbase_str += 9;
    if (!strncmp(dbase_str, "无祖咒的", strlen("无祖咒的")))
        dbase_str += strlen("无祖咒的");
    if (!strncmp(dbase_str, "cursed ", 7))
        dbase_str += 7;
    if (!strncmp(dbase_str, "被祖咒的", strlen("被祖咒的")))
        dbase_str += strlen("被祖咒的");
    if (!strncmp(dbase_str, "empty ", 6))
        dbase_str += 6;
    if (!strncmp(dbase_str, "空的", strlen("空的")))
        dbase_str += strlen("空的");
    if (!strncmp(dbase_str, "partly used ", 12))
        dbase_str += 12;
    if (!strncmp(dbase_str, "烧掉部分的", strlen("烧掉部分的")))
        dbase_str += strlen("烧掉部分的");
    if (!strncmp(dbase_str, "partly eaten ", 13))
        dbase_str += 13;
    if (!strncmp(dbase_str, "部分吃掉的", strlen("部分吃掉的")))
        dbase_str += strlen("部分吃掉的");
    if (!strncmp(dbase_str, "statue of ", 10))
        dbase_str[6] = '\0';
    if (strstr(dbase_str, "小雕像")) /*危险:你懂吧。。。*/
        Sprintf(dbase_str, "小雕像");
    if (!strncmp(dbase_str, "figurine of ", 12))
        dbase_str[8] = '\0';
    if (strstr(dbase_str, "雕像"))
        Sprintf(dbase_str, "雕像");
    /* remove enchantment ("+0 aklys"); [for 3.6.0 and earlier, this wasn't
       needed because looking at items on the map used xname() rather than
       doname() hence known enchantment was implicitly suppressed] */
    if (*dbase_str && strchr("+-", dbase_str[0]) && digit(dbase_str[1])) {
        ++dbase_str; /* skip sign */
        while (digit(*dbase_str))
            ++dbase_str;
        if (*dbase_str == ' ')
            ++dbase_str;
    }
    /* "towel", "wet towel", and "moist towel" share one data.base entry;
       for "wet towel", we keep prefix so that the prompt will ask about
       "wet towel"; for "moist towel", we also want to ask about "wet towel".
       (note: strncpy() only terminates output string if the specified
       count is bigger than the length of the substring being copied) */
    if (!strncmp(dbase_str, "moist towel", 11))
        memcpy(dbase_str += 2, "wet", 3); /* skip "mo" replace "ist" */
    if (!strncmp(dbase_str, "湿润的毛巾", strlen("湿润的毛巾")))
        memcpy(dbase_str += strlen("湿润的"), "", 0);

    /* Make sure the name is non-empty. */
    if (*dbase_str) {
        long pass1offset = -1L;
        int chk_skip, pass = 1;
        boolean yes_to_moreinfo, found_in_file, pass1found_in_file,
                skipping_entry;
        char *sp, *ap, *alt = 0; /* alternate description */

        /* adjust the input to remove "named " and "called " */
        if ((ep = strstri(dbase_str, " named ")) != 0) {
            alt = ep + 7;
            if ((ap = strstri(dbase_str, " called ")) != 0 && ap < ep)
                ep = ap; /* "named" is alt but truncate at "called" */
        } else if ((ep = strstri(dbase_str, " (被称为")) != 0) {
            alt = ep + strlen(" (被称为");
            if ((ap = strstri(dbase_str, " (被称为")) != 0 && ap < ep)
                ep = ap; /* "named" is alt but truncate at "called" */
        } else if ((ep = strstri(dbase_str, "名为")) != 0) {
            alt = ep + strlen("名为");
            if ((ap = strstri(dbase_str, "叫做")) != 0 && ap < ep)
                ep = ap; /* "named" is alt but truncate at "called" */
        } else if ((ep = strstri(dbase_str, "的")) != 0) {
            alt = ep + strlen("的");
            if ((ap = strstri(dbase_str, "的")) != 0 && ap < ep)
                ep = ap; /* "named" is alt but truncate at "called" */
		} else if ((ep = strstri(dbase_str, "块")) != 0) { //见objnam.c
            alt = ep + strlen("块");
            if ((ap = strstri(dbase_str, "块")) != 0 && ap < ep)
                ep = ap;
        } else if ((ep = strstri(dbase_str, "双")) != 0) {
            alt = ep + strlen("双");
            if ((ap = strstri(dbase_str, "双")) != 0 && ap < ep)
                ep = ap;
        } else if ((ep = strstri(dbase_str, "柄")) != 0) {
            alt = ep + strlen("柄");
            if ((ap = strstri(dbase_str, "柄")) != 0 && ap < ep)
                ep = ap;
        } else if ((ep = strstri(dbase_str, "片")) != 0) {
            alt = ep + strlen("片");
            if ((ap = strstri(dbase_str, "片")) != 0 && ap < ep)
                ep = ap;
        } else if ((ep = strstri(dbase_str, "根")) != 0) {
            alt = ep + strlen("根");
            if ((ap = strstri(dbase_str, "根")) != 0 && ap < ep)
                ep = ap;
        } else if ((ep = strstri(dbase_str, "把")) != 0) {
            alt = ep + strlen("把");
            if ((ap = strstri(dbase_str, "把")) != 0 && ap < ep)
                ep = ap;
        } else if ((ep = strstri(dbase_str, "个")) != 0) {
            alt = ep + strlen("个");
            if ((ap = strstri(dbase_str, "个")) != 0 && ap < ep)
                ep = ap;
        } else if ((ep = strstri(dbase_str, "件")) != 0) {
            alt = ep + strlen("件");
            if ((ap = strstri(dbase_str, "件")) != 0 && ap < ep)
                ep = ap;
        } else if ((ep = strstri(dbase_str, "盏")) != 0) {
            alt = ep + strlen("盏");
            if ((ap = strstri(dbase_str, "盏")) != 0 && ap < ep)
                ep = ap;
        } else if ((ep = strstri(dbase_str, "卷")) != 0) {
            alt = ep + strlen("卷");
            if ((ap = strstri(dbase_str, "卷")) != 0 && ap < ep)
                ep = ap;
        } else if ((ep = strstri(dbase_str, "枝")) != 0) {
            alt = ep + strlen("枝");
            if ((ap = strstri(dbase_str, "枝")) != 0 && ap < ep)
                ep = ap;
        } else if ((ep = strstri(dbase_str, "本")) != 0) {
            alt = ep + strlen("本");
            if ((ap = strstri(dbase_str, "本")) != 0 && ap < ep)
                ep = ap;
        } else if ((ep = strstri(dbase_str, "面")) != 0) {
            alt = ep + strlen("面");
            if ((ap = strstri(dbase_str, "面")) != 0 && ap < ep)
                ep = ap;
        } else if ((ep = strstri(dbase_str, "座")) != 0) {
            alt = ep + strlen("座");
            if ((ap = strstri(dbase_str, "座")) != 0 && ap < ep)
                ep = ap;
        } else if ((ep = strstri(dbase_str, "枚")) != 0) {
            alt = ep + strlen("枚");
            if ((ap = strstri(dbase_str, "枚")) != 0 && ap < ep)
                ep = ap;
        } else if ((ep = strstri(dbase_str, "只")) != 0) {
            alt = ep + strlen("只");
            if ((ap = strstri(dbase_str, "只")) != 0 && ap < ep)
                ep = ap;
        } else if ((ep = strstri(dbase_str, "套")) != 0) {
            alt = ep + strlen("套");
            if ((ap = strstri(dbase_str, "套")) != 0 && ap < ep)
                ep = ap;
        } else if ((ep = strstri(dbase_str, "副")) != 0) {
            alt = ep + strlen("副");
            if ((ap = strstri(dbase_str, "副")) != 0 && ap < ep)
                ep = ap;
        } else if ((ep = strstri(dbase_str, "团")) != 0) {
            alt = ep + strlen("团");
            if ((ap = strstri(dbase_str, "团")) != 0 && ap < ep)
                ep = ap;
        } else if ((ep = strstri(dbase_str, "份")) != 0) {
            alt = ep + strlen("份");
            if ((ap = strstri(dbase_str, "份")) != 0 && ap < ep)
                ep = ap;
        } else if ((ep = strstri(dbase_str, "具")) != 0) {
            alt = ep + strlen("具");
            if ((ap = strstri(dbase_str, "具")) != 0 && ap < ep)
                ep = ap;
        } else if ((ep = strstri(dbase_str, "支")) != 0) {
            alt = ep + strlen("支");
            if ((ap = strstri(dbase_str, "支")) != 0 && ap < ep)
                ep = ap;
        } else if ((ep = strstri(dbase_str, "瓶")) != 0) {
            alt = ep + strlen("瓶");
            if ((ap = strstri(dbase_str, "瓶")) != 0 && ap < ep)
                ep = ap;
        } else if ((ep = strstri(dbase_str, "瓣")) != 0) {
            alt = ep + strlen("瓣");
            if ((ap = strstri(dbase_str, "瓣")) != 0 && ap < ep)
                ep = ap;
        } else if ((ep = strstri(dbase_str, "张")) != 0) {
            alt = ep + strlen("张");
            if ((ap = strstri(dbase_str, "张")) != 0 && ap < ep)
                ep = ap;
        } else if ((ep = strstri(dbase_str, "顶")) != 0) {
            alt = ep + strlen("顶");
            if ((ap = strstri(dbase_str, "顶")) != 0 && ap < ep)
                ep = ap;
        } else if ((ep = strstri(dbase_str, "条")) != 0) {
            alt = ep + strlen("条");
            if ((ap = strstri(dbase_str, "条")) != 0 && ap < ep)
                ep = ap;
        } else if ((ep = strstri(dbase_str, " called ")) != 0) {
            copynchars(givenname, ep + 8, BUFSZ - 1);
            alt = givenname;
            if (supplemental_name && (sp = strstri(inp, " called ")) != 0)
                copynchars(supplemental_name, sp + 8, BUFSZ - 1);
        } else
            ep = strstri(dbase_str, ", ");
        if (ep && ep > dbase_str)
            *ep = '\0';
        /* remove article from 'alt' name ("a pair of lenses named
           The Eyes of the Overworld" simplified above to "lenses named
           The Eyes of the Overworld", now reduced to "The Eyes of the
           Overworld", skip "The" as with base name processing) */
        if (alt && (!strncmpi(alt, "a ", 2)
                    || !strncmpi(alt, "an ", 3)
                    || !strncmpi(alt, "the ", 4)))
            alt = strchr(alt, ' ') + 1;
        /* remove charges or "(lit)" or wizmode "(N aum)" */
        if ((ep = strstri(dbase_str, " (")) != 0 && ep > dbase_str)
            *ep = '\0';
        if (alt && (ap = strstri(alt, " (")) != 0 && ap > alt)
            *ap = '\0';

        /* If the object's name matches the player-specified fruitname,
           then "fruit" is the alternate description. We do this here so that
           if the fruit name is an extant object, looking at the fruit yields
           that object's description. */
        if (!alt && fruit_from_name(dbase_str, TRUE, (int *) 0))
            alt = strcpy(newstr, obj_descr[SLIME_MOLD].oc_name);
        /*
         * If the object is named, then the name is the alternate description;
         * otherwise, the result of makesingular() applied to the name is.
         * This isn't strictly optimal, but named objects of interest to the
         * user will usually be found under their name, rather than under
         * their object type, so looking for a singular form is pointless.
         */
        else if (!alt)
            alt = makesingular(dbase_str);

        pass1found_in_file = FALSE;
        for (pass = !strcmp(alt, dbase_str) ? 0 : 1; pass >= 0; --pass) {
            found_in_file = skipping_entry = FALSE;
            txt_offset = 0L;
            if (dlb_fseek(fp, txt_offset, SEEK_SET) < 0 ) {
                impossible("can't get to start of 'data' file");
                goto checkfile_done;
            }
            /* skip first record; read second */
            if (!dlb_fgets(buf, BUFSZ, fp) || !dlb_fgets(buf, BUFSZ, fp)) {
                impossible("can't read 'data' file");
                goto checkfile_done;
            } else if (sscanf(buf, "%8lx\n", &txt_offset) < 1
                       || txt_offset == 0L){
                panic("baddata1");goto bad_data_file;
                
            }
            /* look for the appropriate entry */
            while (dlb_fgets(buf, BUFSZ, fp)) {
                if (*buf == '.')
                    break; /* we passed last entry without success */

                if (digit(*buf)) {
                    /* a number indicates the end of current entry */
                    skipping_entry = FALSE;
                } else if (!skipping_entry) {
                    if (!(ep = strchr(buf, '\n'))){
                        panic("baddata2");goto bad_data_file;
                        }
                    (void) strip_newline((ep > buf) ? ep - 1 : ep);
                    /* if we match a key that begins with "~", skip
                       this entry */
                    chk_skip = (*buf == '~') ? 1 : 0;
                    if ((pass == 0 && pmatch(&buf[chk_skip], dbase_str))
                        || (pass == 1 && alt && pmatch(&buf[chk_skip], alt))) {
                        if (chk_skip) {
                            skipping_entry = TRUE;
                            continue;
                        } else {
                            found_in_file = TRUE;
                            if (pass == 1)
                                pass1found_in_file = TRUE;
                            break;
                        }
                    }
                }
            }
            if (found_in_file) {
                long entry_offset, fseekoffset;
                int entry_count;
                int i;

                /* skip over other possible matches for the info */
                do {
                    if (!dlb_fgets(buf, BUFSZ, fp)){
                        panic("baddata3");goto bad_data_file;
                        }
                } while (!digit(*buf));
                if (sscanf(buf, "%ld,%d\n", &entry_offset, &entry_count) < 2){
                    panic("baddata4:%s", buf);goto bad_data_file;
                    }
                fseekoffset = (long) txt_offset + entry_offset;
                if (pass == 1)
                    pass1offset = fseekoffset;
                else if (fseekoffset == pass1offset)
                    goto checkfile_done;

                yes_to_moreinfo = FALSE;
                if (!user_typed_name && !without_asking) {
                    char *entrytext = pass ? alt : dbase_str;
                    char question[QBUFSZ];

                    Strcpy(question, "更多关于\"");
                    /* +2 => length of "\"?" */
                    copynchars(eos(question), entrytext,
                               (int) (sizeof question - 1
                                      - (strlen(question) + 2)));
                    Strcat(question, "\"的信息?");
                    if (y_n(question) == 'y')
                        yes_to_moreinfo = TRUE;
                }

                if (user_typed_name || without_asking || yes_to_moreinfo) {
                    if (dlb_fseek(fp, fseekoffset, SEEK_SET) < 0) {
                        pline("? Seek error on 'data' file!");
                        goto checkfile_done;
                    }
                    res = TRUE;
                    if (ia_checking)
                        goto checkfile_done;

                    datawin = create_nhwindow(NHW_MENU);
                    for (i = 0; i < entry_count; i++) {
                        /* room for 1-tab or 8-space prefix + BUFSZ-1 + \0 */
                        char tabbuf[BUFSZ + 8], *tp;

                        if (!dlb_fgets(tabbuf, BUFSZ, fp)){
                            panic("baddata5");goto bad_data_file;
                            }
                        tp = tabbuf;
                        if (!strchr(tp, '\n')){
                            panic("baddata6");goto bad_data_file;
                            }
                        (void) strip_newline(tp);
                        /* text in this file is indented with one tab but
                           someone modifying it might use spaces instead */
                        if (*tp == '\t') {
                            ++tp;
                        } else if (*tp == ' ') {
                            /* remove up to 8 spaces (we expect 8-column
                               tab stops but user might have them set at
                               something else so we don't require it) */
                            do {
                                ++tp;
                            } while (tp < &tabbuf[8] && *tp == ' ');
                        } else if (*tp) { /* empty lines are ok */
                            panic("baddata7");goto bad_data_file;
                            
                        }
                        /* if a tab after the leading one is found,
                           convert tabs into spaces; the attributions
                           at the end of quotes typically have them */
                        if (strchr(tp, '\t') != 0)
                            (void) tabexpand(tp);
                        putstr(datawin, 0, tp);
                    }
                    display_nhwindow(datawin, FALSE);
                    destroy_nhwindow(datawin), datawin = WIN_ERR;
                }
            } else if (user_typed_name && pass == 0 && !pass1found_in_file) {
                pline("你对这些事物一无所知.");
            }
        }
    }
    goto checkfile_done; /* skip error feedback */

 bad_data_file:
    impossible("'data' file in wrong format or corrupted");
 checkfile_done:
    if (datawin != WIN_ERR)
        destroy_nhwindow(datawin);
    (void) dlb_fclose(fp);
    return res;
}

/* extracted from do_screen_description() */
staticfn int
add_cmap_descr(
    int found,          /* number of matching descriptions so far */
    int idx,            /* cmap index into defsyms[] */
    int glyph,          /* map glyph of screen symbol being described;
                         * anything other than NO_GLYPH implies 'looked' */
    int article,        /* 0: (none), 1: a/an, 2: the */
    coord cc,           /* map location */
    const char *x_str,  /* description of defsyms[idx] */
    const char *prefix, /* text to insert in front of first match */
    boolean *hit_trap,  /* input/output: True if a trap has been described */
    const char **firstmatch, /* output: pointer to 1st matching description */
    char *out_str)      /* input/output: current description gets appended */
{
    char *mbuf = NULL;
    const char *p;
    int absidx = abs(idx);

    if (glyph == NO_GLYPH) {
        /* use x_str [almost] as-is */
        if (!strcmp(x_str, "水")) {
            /* duplicate some transformations performed by waterbody_name() */
            if (idx == S_pool)
                x_str = "水池";
            else if (idx == S_water)
                x_str = !Is_waterlevel(&u.uz) ? "水墙"
                                              : "无穷的水";
        }
        if (absidx == S_pool)
            idx = S_pool;
    } else if (absidx == S_pool || idx == S_water
               || idx == S_lava || idx == S_lavawall || idx == S_ice) {
        /* replace some descriptions (x_str) with waterbody_name() */
        schar save_ltyp = levl[cc.x][cc.y].typ;
        long save_prop = EHalluc_resistance;

        /* grab a scratch buffer we can safely return (via *firstmatch
           when applicable) */
        mbuf = mon_nam(&gy.youmonst);

        if (absidx == S_pool) {
            levl[cc.x][cc.y].typ = (idx == S_pool) ? POOL : MOAT;
            idx = S_pool; /* force fake negative moat value to be positive */
        } else {
            /* we might be examining a pool location but trying to match
               water or lava; override the terrain with what we're matching
               because that's what waterbody_name() bases its result on;
               it's not pool so must be one of water/lava/ice to get here */
            levl[cc.x][cc.y].typ = (idx == S_water) ? WATER
                                   : (idx == S_lava) ? LAVAPOOL
                                     : (idx == S_lavawall) ? LAVAWALL
                                       : ICE;
        }
        EHalluc_resistance = 1;
        Strcpy(mbuf, waterbody_name(cc.x, cc.y));
        EHalluc_resistance = save_prop;
        levl[cc.x][cc.y].typ = save_ltyp;

        /* shorten the feedback for farlook/quicklook: "pool or ..." */
        if (!strcmp(mbuf, "pool of water")) /*冗余:水池*/
            mbuf[4] = '\0';
        else if (!strcmp(mbuf, "molten lava")) /*冗余:同上*/
            Strcpy(mbuf, "熔岩");
        x_str = mbuf;
        /* avoid "an ice" and so forth; "a pool", "a moat", and
           "a wall of ..." are grammatically correct but make
           "a pool or a moat or a wall of water" become too verbose */
        article = !(!strncmp(x_str, "water", 5)
                    || !strncmp(x_str, "ice", 3)
                    || !strncmp(x_str, "pool", 4)
                    || !strncmp(x_str, "moat", 4)
                    || !strncmp(x_str, "lava", 4)
                    || !strncmp(x_str, "swamp", 5)
                    || !strncmp(x_str, "molten", 6)
                    || !strncmp(x_str, "shallow", 7)
                    || !strncmp(x_str, "limitless", 9)
                    || !strncmp(x_str, "wall of lava", 12)
                    || !strncmp(x_str, "wall of water", 13)
                    /* ice while hallucinating */
                    || !strncmp(x_str, "frozen", 6)
                    /* thawing ice ("solid ice", "thin ice", &c) */
                    || ((p = strchr(x_str, ' ')) != 0 && !strcmpi(p, " ice"))
                    ); /*危险,冗余:对汉字没什么用*/
    }

    if (!found) {
        /* this is the first match */
        if (is_cmap_trap(idx) && idx != S_vibrating_square) {
            Sprintf(out_str, "%s陷阱", prefix);
            *hit_trap = TRUE;
        } else {
            Sprintf(out_str, "%s%s", prefix, (article == 2) ? x_str /*危险:Sprintf(out_str, "%s%s", prefix, (article == 2) ? the(x_str)*/
                                             : (article == 1) ? x_str /*危险:: (article == 1) ? an(x_str)*/
                                               : x_str);
        }
        *firstmatch = x_str;
        found = 1;
    } else if (!(*hit_trap && is_cmap_trap(idx))
               && !(found >= 3 && is_cmap_drawbridge(idx))
               /* don't mention vibrating square outside of Gehennom
                  unless this happens to be one (hallucination?) */
               && (idx != S_vibrating_square || Inhell
                   || (glyph_is_trap(glyph)
                       && glyph_to_trap(glyph) == VIBRATING_SQUARE))) {
        /* append unless out_str already contains the string to append */
        found += append_str(out_str, (article == 2) ? x_str /*危险:同上*/
                                     : (article == 1) ? x_str /*危险:同上*/
                                       : x_str);
        if (is_cmap_trap(idx) && idx != S_vibrating_square)
            *hit_trap = TRUE;
    }
    return found;
}

int
do_screen_description(
    coord cc, boolean looked,
    int sym, char *out_str,
    const char **firstmatch,
    struct permonst **for_supplement)
{
    static const char mon_interior[] = "一个怪物的内部",
                      unreconnoitered[] = "未探测";
    static char look_buf[BUFSZ];
    char prefix[BUFSZ];
    int i, j, alt_i, glyph = NO_GLYPH,
        skipped_venom = 0, found = 0; /* count of matching syms found */
    boolean hit_trap, need_to_look = FALSE,
            submerged = (Underwater && !Is_waterlevel(&u.uz)),
            hallucinate = (Hallucination && !program_state.gameover);
    const char *x_str;
    nhsym tmpsym;
    glyph_info glyphinfo = nul_glyphinfo;

    if (looked) {
        glyph = glyph_at(cc.x, cc.y);
        /* Convert glyph at selected position to a symbol for use below. */
        map_glyphinfo(cc.x, cc.y, glyph, 0, &glyphinfo);
        sym = glyphinfo.ttychar;
        Sprintf(prefix, "%s        ", encglyph(glyphinfo.glyph));
    } else
        Sprintf(prefix, "%c        ", sym);

    /*
     * Check all the possibilities, saving all explanations in a buffer.
     * When all have been checked then the string is printed.
     */

    /*
     * Handle restricted vision range (limited to adjacent spots when
     * swallowed or underwater) cases first.
     *
     * 3.6.0 listed anywhere on map, other than self, as "interior
     * of a monster" when swallowed, and non-adjacent water or
     * non-water anywhere as "dark part of a room" when underwater.
     * "unreconnoitered" is an attempt to convey "even if you knew
     * what was there earlier, you don't know what is there in the
     * current circumstance".
     *
     * (Note: 'self' will always be visible when swallowed so we don't
     * need special swallow handling for <ux,uy>.
     * Another note: for '#terrain' without monsters, u.uswallow and
     * submerged will always both be False and skip this code.)
     */
    x_str = 0;
    if (!looked) {
        ; /* skip special handling */
    } else if (((u.uswallow || submerged) && !next2u(cc.x, cc.y))
               /* detection showing some category, so mostly background */
               || ((iflags.terrainmode & (TER_DETECT | TER_MAP)) == TER_DETECT
                   && glyph == cmap_to_glyph(S_stone))) {
        x_str = unreconnoitered;
        need_to_look = FALSE;
    } else if (is_swallow_sym(sym)) {
        x_str = mon_interior;
        need_to_look = TRUE; /* for specific monster type */
    }
    if (x_str) {
        /* we know 'found' is zero here, but guard against some other
           special case being inserted ahead of us someday */
        if (!found) {
            Sprintf(out_str, "%s%s", prefix, x_str);
            *firstmatch = x_str;
            found++;
        } else {
            found += append_str(out_str, x_str); /* not 'an(x_str)' */
        }
        /* for is_swallow_sym(), we want to list the current symbol's
           other possibilities (wand for '/', throne for '\\', &c) so
           don't jump to the end for the x_str==mon_interior case */
        if (x_str == unreconnoitered)
            goto didlook;
    }

 check_monsters:
    /* Check for monsters */
    if (!iflags.terrainmode || (iflags.terrainmode & TER_MON) != 0) {
        for (i = 1; i < MAXMCLASSES; i++) {
            if (i == S_invisible)  /* avoid matching on this */
                continue;
            if (sym == (looked ? gs.showsyms[i + SYM_OFF_M]
                               : def_monsyms[i].sym)
                && def_monsyms[i].explain && *def_monsyms[i].explain) {
                need_to_look = TRUE;
                if (!found) {
                    Sprintf(out_str, "%s%s",
                            prefix, def_monsyms[i].explain); //冗余:an(野蛮岛国语言什么东西都得加个冠词不加就难受,,,)
                    *firstmatch = def_monsyms[i].explain;
                    found++;
                } else {
                    found += append_str(out_str, def_monsyms[i].explain); //冗余:an
                }
            }
        }
        /* handle '@' as a special case if it refers to you and you're
           playing a character which isn't normally displayed by that
           symbol; firstmatch is assumed to already be set for '@' */
        if ((looked ? (sym == gs.showsyms[S_HUMAN + SYM_OFF_M]
                       && u_at(cc.x, cc.y))
                    : (sym == def_monsyms[S_HUMAN].sym && !flags.showrace))
            && !(Race_if(PM_HUMAN) || Race_if(PM_ELF)) && !Upolyd)
            found += append_str(out_str, "你"); /* tack on "or you" */
    }

    /* Now check for objects */
    if (!iflags.terrainmode || (iflags.terrainmode & TER_OBJ) != 0) {
        const char *oc_ptr;
        nhsym bouldersym;

        j = SYM_BOULDER + SYM_OFF_X;
        bouldersym = Is_rogue_level(&u.uz) ? go.ov_rogue_syms[j]
                                           : go.ov_primary_syms[j];
        if (!bouldersym)
            bouldersym = def_oc_syms[ROCK_CLASS].sym;

        for (i = 1; i < MAXOCLASSES; i++) {
            if ((i != ROCK_CLASS)
                ? (sym == (looked ? gs.showsyms[i + SYM_OFF_O]
                                  : def_oc_syms[i].sym))
                /* ROCK_CLASS is complicated; statues are displayed as the
                   monster they depict rather than as S_rock; boulders might
                   be displayed as a custom symbol rather than as S_rock */
                : (glyph_is_statue(glyph) || sym == bouldersym)) {
                oc_ptr = def_oc_syms[i].explain;
                /* for added fun, engravings are shown with the same symbol
                   as S_rock which is why we want to shorten this */
                if (i == ROCK_CLASS && !strcmp(oc_ptr, "巨石或雕像")) {
                    if (sym == bouldersym)
                        oc_ptr = "巨石"; /* discard "or statue" */
                    else if (glyph_is_statue(glyph))
                        oc_ptr = "雕像"; /* discard "boulder or" */
                    else if (looked)
                        continue; /* discard both */
                }
                need_to_look = TRUE;
                if (looked && i == VENOM_CLASS) {
                    skipped_venom++;
                    continue;
                }
                if (!found) {
                    Sprintf(out_str, "%s%s", prefix, oc_ptr);  //冗余:an
                    /* note: if the value assigned to *firstmatch ever
                       becomes dynamically constructed, it will need to be
                       copied into a static buffer; as of now, all alternate
                       values are string literals and implicitly static */
                    *firstmatch = oc_ptr;
                    found++;
                } else {
                    found += append_str(out_str, oc_ptr);  //冗余:an
                }
            }
        }
    }

    if (sym == DEF_INVISIBLE) {
        /* for active clairvoyance, use alternate "unseen creature" */
        boolean usealt = (EDetect_monsters & I_SPECIAL) != 0L;
        const char *unseen_explain = (usealt || Blind) ? altinvisexplain
                                                       : invisexplain;

        if (!found) {
            Sprintf(out_str, "%s%s", prefix, unseen_explain); //冗余:an
            *firstmatch = unseen_explain;
            found++;
        } else {
            found += append_str(out_str, unseen_explain); //冗余:an
        }
    }
    if ((glyph && glyph_is_nothing(glyph))
        || (looked && sym == gs.showsyms[SYM_NOTHING + SYM_OFF_X])) {
        x_str = "房间暗处";
        if (!found) {
            Sprintf(out_str, "%s%s", prefix, x_str);
            *firstmatch = x_str;
            found++;
        } else {
            found += append_str(out_str, x_str);
        }
    }
    if ((glyph && glyph_is_unexplored(glyph))
        || (looked && sym == gs.showsyms[SYM_UNEXPLORED + SYM_OFF_X])) {
        x_str = "未探索";
        if (submerged)
            x_str = "陆地"; /* replace "unexplored" */
        if (!found) {
            Sprintf(out_str, "%s%s", prefix, x_str);
            *firstmatch = x_str;
            found++;
        } else {
            found += append_str(out_str, x_str);
        }
    }
    /* Now check for graphics symbols */
    for (hit_trap = FALSE, i = 0; i < MAXPCHARS; i++) {
        /*
         * Index hackery:  we want
         *   "pool or moat or wall of water or lava or wall of lava"
         * rather than
         *   "pool or moat or lava or wall of lava or wall of water"
         * but S_lava comes before S_water so 'i' reaches it sooner.
         * Use 'alt_i' for the rest of the loop to behave as if their
         * places were swapped.
         * This was much simpler when it just exchanged water and lava.
         * Now it rotates water to the first of (lava, lavawall, water)
         * lava to the middle of (lava, lavawall, water), and lavawall
         * to last of (lava, lavawall, water); other values are used
         * as-is.
         * If S_water (and corresponding tile) were renumbered, this
         * hackery could go away.
         */
        alt_i = (i == S_lava) ? S_water /* do water first (of these 3) */
                : (i == S_lavawall) ? S_lava /* process lava second */
                  : (i == S_water) ? S_lavawall /* and wall of lava third */
                    : i; /* other; handle in defsyms[] order */
        x_str = defsyms[alt_i].explanation;
        /* cmap includes beams, shield effects, swallow boundaries, and
           explosions; skip all of those */
        if (!*x_str)
            continue;

        if (sym == (looked ? gs.showsyms[alt_i] : defsyms[alt_i].sym)) {
            int article; /* article==2 => "the", 1 => "an", 0 => (none) */

            /* check if dark part of a room was already included above */
            if (alt_i == S_darkroom && glyph && glyph_is_nothing(glyph))
                continue;

            /* avoid "an unexplored", "an stone", "an air",
               "a floor of a room", "a dark part of a room" */
            article = strstri(x_str, "房间") ? 2
                      : !(alt_i == S_stone
                          || strcmp(x_str, "空气") == 0
                          || strcmp(x_str, "陆地") == 0);

            found = add_cmap_descr(found, alt_i, glyph, article,
                                   cc, x_str, prefix,
                                   &hit_trap, firstmatch, out_str);
            if (alt_i == S_pool) {
                /* "pool of water" and "moat" use the same symbol and glyph
                   but have different descriptions; when handling pool, add
                   it a second time for moat but pass an alternate symbol;
                   skip incrementing 'found' to avoid "can be many things" */
                (void) add_cmap_descr(found, -S_pool, glyph, 1,
                                      cc, "护城河", prefix,
                                      &hit_trap, firstmatch, out_str);
                need_to_look = TRUE;
            }

            if (alt_i == S_altar || is_cmap_trap(alt_i)
                || (hallucinate && (alt_i == S_water /* S_pool already done */
                                    || alt_i == S_lava
                                    || alt_i == S_lavawall
                                    || alt_i == S_ice))
                || alt_i == S_engroom || alt_i == S_engrcorr
                || alt_i == S_grave) /* 'need_to_look' to report engraving */
                need_to_look = TRUE;
        }
    }

    /* Now check for warning symbols */
    for (i = 1; i < WARNCOUNT; i++) {
        x_str = def_warnsyms[i].explanation;
        if (sym == (looked ? gw.warnsyms[i] : def_warnsyms[i].sym)) {
            if (!found) {
                Sprintf(out_str, "%s%s", prefix, x_str);
                *firstmatch = x_str;;
                found++;
            } else {
                found += append_str(out_str, x_str);
            }
            /* Kludge: warning trumps boulders on the display.
               Reveal the boulder too or player can get confused */
            if (looked && sobj_at(BOULDER, cc.x, cc.y))
                Strcat(out_str, " (和巨石在同一个位置)");
            break; /* out of for loop*/
        }
    }

    /* if we ignored venom and list turned out to be short, put it back */
    if (skipped_venom && found < 2) {
        x_str = def_oc_syms[VENOM_CLASS].explain;
        if (!found) {
            Sprintf(out_str, "%s%s", prefix, x_str); //冗余:an
            *firstmatch = x_str;
            found++;
        } else {
            found += append_str(out_str, x_str);  //冗余:an
        }
    }

    /* Finally, handle some optional overriding symbols */
    for (j = SYM_OFF_X; j < SYM_MAX; ++j) {
        if (j == SYM_INVISIBLE + SYM_OFF_X || j == SYM_BOULDER + SYM_OFF_X)
            continue;       /* already handled above */
        tmpsym = Is_rogue_level(&u.uz) ? go.ov_rogue_syms[j]
                                       : go.ov_primary_syms[j];
        if (tmpsym && sym == tmpsym) {
            switch (j) {
#if 0
            case SYM_BOULDER + SYM_OFF_X: {
                static const char boulder[] = "boulder";

                if (!found) {
                    *firstmatch = boulder;
                    Sprintf(out_str, "%s%s", prefix, an(*firstmatch));
                    found++;
                } else {
                    found += append_str(out_str, boulder);
                }
                break;
            }
#endif
            case SYM_PET_OVERRIDE + SYM_OFF_X:
                if (looked) {
                    /* convert to symbol without override in effect */
                    map_glyphinfo(cc.x, cc.y, glyph, MG_FLAG_NOOVERRIDE,
                                  &glyphinfo);
                    sym = glyphinfo.ttychar;
                    goto check_monsters;
                }
                break;
            case SYM_HERO_OVERRIDE + SYM_OFF_X:
                sym = gs.showsyms[S_HUMAN + SYM_OFF_M];
                goto check_monsters;
            }
        }
    }

    /*
     * If we are looking at the screen, follow multiple possibilities or
     * an ambiguous explanation by something more detailed.
     */

    if (found > 4)
        /* 3.6.3: this used to be "That can be many things" (without prefix)
           which turned it into a sentence that lacked its terminating period;
           we could add one below but reinstating the prefix here is better */
        Sprintf(out_str, "%s可能会是很多东西", prefix);

 didlook:
    if (looked) {
        struct permonst *pm = (struct permonst *) 0;

        if (found > 1 || need_to_look) {
            char monbuf[BUFSZ];
            char temp_buf[BUFSZ];

            pm = lookat(cc.x, cc.y, look_buf, monbuf);
            if (pm && for_supplement)
                *for_supplement = pm;
            if (!strcmp(look_buf, "冰"))
                (void) ice_descr(cc.x, cc.y, look_buf);
            if (!strcmp(look_buf, "下行楼梯")
                && on_level(&u.uz, &qstart_level) && !ok_to_quest())
                Strcpy(look_buf, "堵塞的下行楼梯");

            if (look_buf[0] != '\0')
                *firstmatch = look_buf;
            if (*(*firstmatch)) {
                Snprintf(temp_buf, sizeof temp_buf, " (%s", *firstmatch);
                (void) add_quoted_engraving(cc.x, cc.y, temp_buf, FALSE);
                {
                    /* a long engraving can fill temp_buf; leave room for
                       ')' within what out_str can still take */
                    int room = BUFSZ - 2 - (int) strlen(out_str);

                    if ((int) strlen(temp_buf) > room)
                        temp_buf[max(room, 0)] = '\0';
                }
                Strcat(temp_buf, ")");
                (void) strncat(out_str, temp_buf,
                               BUFSZ - strlen(out_str) - 1);
#ifdef __POWERPC__
		out_str[BUFSZ - 1] = '\0';
#endif
		found = 1; /* we have something to look up */
            }
            if (monbuf[0]) {
                Snprintf(temp_buf, sizeof temp_buf, " [seen: %s]", monbuf);
                (void) strncat(out_str, temp_buf,
                               BUFSZ - strlen(out_str) - 1);
            }
        }
    }

    return found;
}

/* when farlook is reporting on an engraving, include its text */
staticfn boolean
add_quoted_engraving(
    coordxy x, coordxy y,
    char *buf,
    boolean force) /* True: '/e' or '/E', False: '//' or ';' */
{
    char temp_buf[BUFSZ];
    struct engr *ep = engr_at(x, y);
    boolean floorengr = !strcmp(buf, " (刻字"),
            headstone = !strcmp(buf, " (墓碑");

    /*
     * If there is no engraving here, there's nothing to do; just return.
     *
     * When buf[] is " (engraving" or " (grave" then we're looking at an
     * engraving and we'll add its text.  Caller supplies the closing paren.
     *
     * If buf[] contains anything else, we're looking at something (monster
     * or object) that happens to be on top of an engraving, so we won't
     * append the engraving text.
     */
    if (!ep)
        return FALSE;

    if (!floorengr && !headstone && !force)
        return FALSE;

    if (ep->eread)
        Snprintf(temp_buf, sizeof temp_buf, ", %s\"%s\"",
                 headstone ? "墓志铭是" : "你记得写的是",
                 ep->engr_txt[remembered_text]);
    else
        Snprintf(temp_buf, sizeof temp_buf, ", 你还没看到%s写了什么",
                 headstone ? "墓志铭" : "");

    (void) strncat(buf, temp_buf, BUFSZ - strlen(buf) - 1);
    return TRUE;
}

/* also used by getpos hack in getpos.c */
const char what_is_a_location[] = "一个怪物, 物品或地点";

int
do_look(int mode, coord *click_cc)
{
    boolean quick = (mode == 1); /* use cursor; don't search for "more info" */
    boolean clicklook = (mode == 2); /* right mouse-click method */
    char out_str[BUFSZ] = DUMMY;
    struct _cmd_queue cq, *cmdq;
    const char *firstmatch = 0;
    struct permonst *pm = 0, *supplemental_pm = 0;
    int i = '\0', ans = 0;
    int sym;              /* typed symbol or converted glyph */
    int found;            /* count of matching syms found */
    coord cc;             /* screen pos of unknown glyph */
    boolean save_verbose; /* saved value of flags.verbose */
    boolean from_screen;  /* question from the screen */
    int clr = NO_COLOR;

    cc.x = 0;
    cc.y = 0;

    if ((cmdq = cmdq_pop()) != 0) {
        cq = *cmdq;
        free((genericptr_t) cmdq);
        if (cq.typ == CMDQ_KEY)
            i = cq.key;
        else
            cmdq_clear(CQ_CANNED);
        goto dowhatiscmd;
    }

    if (!clicklook) {
        if (quick) {
            i = 'y';
        } else {
            menu_item *pick_list = (menu_item *) 0;
            winid win;
            anything any;

            any = cg.zeroany;
            win = create_nhwindow(NHW_MENU);
            start_menu(win, MENU_BEHAVE_STANDARD);

            /*
             * Originally this was just a y|n question about whether to
             * use the cursor or to type a word.  When other choices were
             * added, it was changed to be a menu.  Using 'y' and 'n' as
             * unshown accelerators keeps backwards compatibility with
             * the old y|n behavior.
             *
             * Initially the menu included a third choice and always used
             * 'a', 'b', and 'c'.  Then it was changed to be controlled by
             * the 'lootabc' option instead, defaulting to '/', 'i', '?'
             * when that's false.  Eventually additional entries have been
             * introduced.
             *
             * When lootabc is set, abandon the 'y'|'n' compatibility in
             * favor of newer '/' and '?' compatibility instead.
             */

            any.a_char = '/';
            add_menu(win, &nul_glyphinfo, &any,
                     flags.lootabc ? 0 : any.a_char,
                     flags.lootabc ? '/' : 'y', ATR_NONE,
                     clr, "地图上的某物", MENU_ITEMFLAGS_NONE);
            any.a_char = 'i';
            add_menu(win, &nul_glyphinfo, &any,
                     /* [don't use 'i' as lootabc group accelerator because
                        it will make the regular 'i' choice inaccessible] */
                     flags.lootabc ? 0 : any.a_char, 0, ATR_NONE,
                     clr, "你携带的物品", MENU_ITEMFLAGS_NONE);
            any.a_char = '?';
            add_menu(win, &nul_glyphinfo, &any,
                     flags.lootabc ? 0 : any.a_char,
                     flags.lootabc ? '?' : 'n', ATR_NONE,
                     clr, "其他物品(按符号或名称)",
                     MENU_ITEMFLAGS_NONE);
            if (!u.uswallow && !Hallucination) {
                any = cg.zeroany;
                add_menu_str(win, "");
                /* these options work sensibly for swallowed case, but
                   there's no reason for player to use them then because
                   the swallowed display hides all applicable targets;
                   objects work fine when hallucinating, but screen
                   symbol/monster class letter doesn't match up with
                   bogus monster type, so suppress when hallucinating */
                any.a_char = 'm';
                add_menu(win, &nul_glyphinfo, &any,
                         flags.lootabc ? 0 : any.a_char,
                         flags.lootabc ? any.a_char : 0, ATR_NONE,
                         clr, "附近的怪物", MENU_ITEMFLAGS_NONE);
                any.a_char = 'M';
                add_menu(win, &nul_glyphinfo, &any,
                         flags.lootabc ? 0 : any.a_char,
                         flags.lootabc ? any.a_char : 0, ATR_NONE,
                         clr, "地图上的所有怪物",
                         MENU_ITEMFLAGS_NONE);
                any.a_char = 'o';
                add_menu(win, &nul_glyphinfo, &any,
                         flags.lootabc ? 0 : any.a_char,
                         flags.lootabc ? any.a_char : 0, ATR_NONE,
                         clr, "附近的物品", MENU_ITEMFLAGS_NONE);
                any.a_char = 'O';
                add_menu(win, &nul_glyphinfo, &any,
                         flags.lootabc ? 0 : any.a_char,
                         flags.lootabc ? any.a_char : 0, ATR_NONE,
                         clr, "地图上显示的所有物品",
                         MENU_ITEMFLAGS_NONE);
                any.a_char = 't';
                add_menu(win, &nul_glyphinfo, &any,
                         flags.lootabc ? 0 : any.a_char,
                         flags.lootabc ? any.a_char : '^', ATR_NONE,
                         clr, "附近的陷阱", MENU_ITEMFLAGS_NONE);
                any.a_char = 'T';
                add_menu(win, &nul_glyphinfo, &any,
                         flags.lootabc ? 0 : any.a_char,
                         flags.lootabc ? any.a_char : '\"', ATR_NONE,
                         clr, "所有看见或记住的陷阱",
                         MENU_ITEMFLAGS_NONE);
                any.a_char = 'e';
                add_menu(win, &nul_glyphinfo, &any,
                         flags.lootabc ? 0 : any.a_char,
                         /* [don't use 'e' as lootabc group accelerator] */
                         flags.lootabc ? 0 : '`', ATR_NONE,
                         clr, "附近的刻字", MENU_ITEMFLAGS_NONE);
                any.a_char = 'E';
                add_menu(win, &nul_glyphinfo, &any,
                         flags.lootabc ? 0 : any.a_char,
                         flags.lootabc ? any.a_char : '|', ATR_NONE,
                         clr, "所有已看见或记住的刻字",
                         MENU_ITEMFLAGS_NONE);
            }
            end_menu(win, "你想查看什么:");
            if (select_menu(win, PICK_ONE, &pick_list) > 0) {
                i = pick_list->item.a_char;
                free((genericptr_t) pick_list);
            }
            destroy_nhwindow(win);
        }

 dowhatiscmd:
        switch (i) {
        default:
        case 'q':
            return ECMD_OK;
        case 'y':
        case '/':
            from_screen = TRUE;
            sym = 0;
            cc.x = u.ux;
            cc.y = u.uy;
            break;
        case 'i':
          {
            char invlet;
            struct obj *invobj;

            invlet = display_inventory((const char *) 0, TRUE);
            if (!invlet || invlet == '\033')
                return ECMD_OK;
            *out_str = '\0';
            for (invobj = gi.invent; invobj; invobj = invobj->nobj)
                if (invobj->invlet == invlet) {
                    Strcpy(out_str, singular(invobj, xname));
                    break;
                }
            if (*out_str)
                (void) checkfile(out_str, pm, chkfilUsrTyped | chkfilDontAsk,
                                 (char *) 0);
            return ECMD_OK;
          }
        case '?':
            from_screen = FALSE;
            getlin("查找什么? (输入单词)", out_str);
            if (strcmp(out_str, " ")) /* keep single space as-is */
                /* remove leading and trailing whitespace and
                   condense consecutive internal whitespace */
                mungspaces(out_str);
            if (out_str[0] == '\0' || out_str[0] == '\033')
                return ECMD_OK;

            if (out_str[1]) { /* user typed in a complete string */
                (void) checkfile(out_str, pm,  chkfilUsrTyped | chkfilDontAsk,
                                 (char *) 0);
                return ECMD_OK;
            }
            sym = out_str[0];
            break;
        case 'm':
            look_all(TRUE, TRUE); /* list nearby monsters */
            return ECMD_OK;
        case 'M':
            look_all(FALSE, TRUE); /* list all monsters */
            return ECMD_OK;
        case 'o':
            look_all(TRUE, FALSE); /* list nearby objects */
            return ECMD_OK;
        case 'O':
            look_all(FALSE, FALSE); /* list all objects */
            return ECMD_OK;
        case 't':
            look_traps(TRUE); /* list nearby traps */
            return ECMD_OK;
        case 'T':
            look_traps(FALSE); /* list all traps (visible or remembered) */
            return ECMD_OK;
        case 'e':
            look_engrs(TRUE); /* list nearby engravings */
            return ECMD_OK;
        case 'E':
            look_engrs(FALSE); /* list all engravings (visible|remembered) */
            return ECMD_OK;
        }
    } else { /* clicklook */
        cc.x = click_cc->x;
        cc.y = click_cc->y;
        sym = 0;
        from_screen = FALSE;
    }

    /* Save the verbose flag, we change it later. */
    save_verbose = flags.verbose;
    flags.verbose = flags.verbose && !quick;
    /*
     * The user typed one letter, or we're identifying from the screen.
     */
    do {
        /* Reset some variables. */
        pm = (struct permonst *) 0;
        out_str[0] = '\0';

        if (from_screen || clicklook) {
            if (from_screen) {
                if (flags.verbose)
                    pline("请将光标移动到%s.",
                          what_is_a_location);
                else
                    pline("请选择%s.", what_is_a_location);

                ans = getpos(&cc, quick, what_is_a_location);
                if (ans < 0 || cc.x < 0)
                    break; /* done */
                flags.verbose = FALSE; /* only print long question once */
            }
        }

        found = do_screen_description(cc, (from_screen || clicklook), sym,
                                      out_str, &firstmatch, &supplemental_pm);

        /* Finally, print out our explanation. */
        if (found) {
            /* use putmixed() because there may be an encoded glyph present */
            putmixed(WIN_MESSAGE, 0, out_str);
#ifdef DUMPLOG_CORE
            {
                char dmpbuf[BUFSZ];

                /* putmixed() bypasses pline() so doesn't write to DUMPLOG;
                   tty puts it into ^P recall, so it ought to be there;
                   DUMPLOG is plain text, so override graphics character;
                   at present, force space, but we ought to use defsyms[]
                   value for the glyph the graphics character came from */
                (void) decode_mixed(dmpbuf, out_str);
                if (dmpbuf[0] < ' ' || dmpbuf[0] >= 127) /* ASCII isprint() */
                    dmpbuf[0] = ' ';
                dumplogmsg(dmpbuf);
            }
#endif

            /* check the data file for information about this thing */
            if (found == 1 && ans != LOOK_QUICK && ans != LOOK_ONCE
                && (ans == LOOK_VERBOSE || (flags.help && !quick))
                && !clicklook) {
                char temp_buf[BUFSZ], supplemental_name[BUFSZ];

                supplemental_name[0] = '\0';
                Strcpy(temp_buf, firstmatch);
                (void) checkfile(temp_buf, pm,
                                 (ans == LOOK_VERBOSE) ? chkfilDontAsk
                                                       : chkfilNone,
                                 supplemental_name);
                if (supplemental_pm)
                    do_supplemental_info(supplemental_name, supplemental_pm,
                                         (boolean) (ans == LOOK_VERBOSE));
            }
        } else {
            pline("我从来没听说过这种东西.");
        }
    } while (from_screen && !quick && ans != LOOK_ONCE && !clicklook);

    flags.verbose = save_verbose;
    return ECMD_OK;
}

staticfn void
look_region_nearby(
    coordxy *lo_x, coordxy *lo_y,
    coordxy *hi_x, coordxy *hi_y, boolean nearby)
{
    *lo_y = nearby ? max(u.uy - BOLT_LIM, 0) : 0;
    *lo_x = nearby ? max(u.ux - BOLT_LIM, 1) : 1;
    *hi_y = nearby ? min(u.uy + BOLT_LIM, ROWNO - 1) : ROWNO - 1;
    *hi_x = nearby ? min(u.ux + BOLT_LIM, COLNO - 1) : COLNO - 1;
}

DISABLE_WARNING_FORMAT_NONLITERAL /* RESTORE is after do_supplemental_info() */

staticfn void
look_all(
    boolean nearby,  /* True => within BOLTLIM, False => entire map */
    boolean do_mons) /* True => monsters, False => objects */
{
    winid win;
    int glyph, count = 0;
    coordxy x, y, lo_x, lo_y, hi_x, hi_y;
    char lookbuf[BUFSZ], outbuf[BUFSZ];

    win = create_nhwindow(NHW_TEXT);
    look_region_nearby(&lo_x, &lo_y, &hi_x, &hi_y, nearby);
    for (y = lo_y; y <= hi_y; y++) {
        for (x = lo_x; x <= hi_x; x++) {
            lookbuf[0] = '\0';
            glyph = glyph_at(x, y);
            if (do_mons) {
                if (glyph_is_monster(glyph)) {
                    struct monst *mtmp;

                    if (u_at(x, y) && canspotself()) {
                        (void) self_lookat(lookbuf);
                        ++count;
                    } else if ((mtmp = m_at(x, y)) != 0) {
                        look_at_monster(lookbuf, (char *) 0, mtmp, x, y);
                        ++count;
                    }
                } else if (glyph_is_invisible(glyph)) {
                    /* remembered, unseen, creature */
                    Strcpy(lookbuf, invisexplain);
                    ++count;
                } else if (glyph_is_warning(glyph)) {
                    int warnindx = glyph_to_warning(glyph);

                    Strcpy(lookbuf, def_warnsyms[warnindx].explanation);
                    ++count;
                }
            } else { /* !do_mons */
                if (glyph_is_object(glyph)) {
                    look_at_object(lookbuf, x, y, glyph);
                    ++count;
                }
            }
            if (*lookbuf) {
                char coordbuf[20], which[12], cmode;

                cmode = (iflags.getpos_coords != GPCOORDS_NONE)
                           ? iflags.getpos_coords : GPCOORDS_MAP;
                if (count == 1) {
                    Strcpy(which, do_mons ? "怪物" : "物品");
                    if (nearby)
                        Sprintf(outbuf, "当前在%s附近显示的%s:",
                                (cmode != GPCOORDS_COMPASS)
                                  ? coord_desc(u.ux, u.uy, coordbuf, cmode)
                                  : !canspotself() ? "你的位置" : "你",
                                upstart(which)); /*修改语序:调换*/
                    else
                        Sprintf(outbuf, "当前在地图上显示的所有%s:",
                                which);
                    putstr(win, 0, outbuf);
                    /* hack alert! Qt watches a text window for any line
                       with 4 consecutive spaces and renders the window
                       in a fixed-width font it if finds at least one */
                    putstr(win, 0, "    "); /* separator */
                }
                (void) coord_desc(x, y, coordbuf, cmode);
                /* this format wrinkle makes the commas of <x,y> line up;
                   it isn't needed when all the y values have same number
                   of digits but looks better when there is a mixture of 1
                   and 2 digit values; done unconditionally because we
                   would need two passes over the map to determine whether
                   y width is uniform or a mixture; x width is not a factor
                   because the result gets right-justified by %8s; adding
                   a trailing space effectively pushes non-space text left */
                if (cmode == GPCOORDS_MAP && y < 10)
                    (void) strkitten(coordbuf, ' ');
                /* prefix: "coords  C  " where 'C' is mon or obj symbol */
                Sprintf(outbuf, (cmode == GPCOORDS_SCREEN) ? "%s  "
                                  : (cmode == GPCOORDS_MAP) ? "%8s  "
                                      : "%12s  ",
                        coordbuf);
                Sprintf(eos(outbuf), "%s  ", encglyph(glyph));
                /* guard against potential overflow */
                lookbuf[sizeof lookbuf - 1 - strlen(outbuf)] = '\0';
                Strcat(outbuf, lookbuf);
                putmixed(win, 0, outbuf);
            }
        }
    }
    if (count)
        display_nhwindow(win, TRUE);
    else
        pline("当前没有%s显示%s.",
              do_mons ? "怪物" : "物体",
              nearby ? "在附近" : "在地图上");
    destroy_nhwindow(win);
}

/* give a /M style display of discovered traps, even when they're covered */
staticfn void
look_traps(boolean nearby)
{
    winid win;
    struct trap *t;
    int glyph, tnum, count = 0;
    coordxy x, y, lo_x, lo_y, hi_x, hi_y;
    char lookbuf[BUFSZ], outbuf[BUFSZ];

    win = create_nhwindow(NHW_TEXT);
    look_region_nearby(&lo_x, &lo_y, &hi_x, &hi_y, nearby);
    for (y = lo_y; y <= hi_y; y++) {
        for (x = lo_x; x <= hi_x; x++) {
            lookbuf[0] = '\0';
            glyph = glyph_at(x, y);
            if (glyph_is_trap(glyph)) {
                tnum = glyph_to_trap(glyph);
                trap_description(lookbuf, tnum, x, y);
                ++count;
            } else if ((t = t_at(x, y)) != 0 && t->tseen
                       /* can't use /" to track traps moved by bubbles or
                          clouds except when hero has direct line of sight */
                       && ((!Is_waterlevel(&u.uz) && !Is_airlevel(&u.uz))
                           || couldsee(x, y))) {
                Strcpy(lookbuf, trapname(t->ttyp, FALSE));
                Sprintf(eos(lookbuf), ", 被%s遮挡", encglyph(glyph));
                glyph = trap_to_glyph(t);
                ++count;
            }
            if (*lookbuf) {
                char coordbuf[20], cmode;

                cmode = (iflags.getpos_coords != GPCOORDS_NONE)
                           ? iflags.getpos_coords : GPCOORDS_MAP;
                if (count == 1) {
                    Sprintf(outbuf, "%s看到或记得的陷阱:",
                            nearby ? "附近" : "该层"
                            /*冗余:nearby ? "" : ""*/);
                    putstr(win, 0, upstart(outbuf));
                    /* hack alert! Qt watches a text window for any line
                       with 4 consecutive spaces and renders the window
                       in a fixed-width font it if finds at least one */
                    putstr(win, 0, "    "); /* separator */
                }
                /* prefix: "coords  C  " where 'C' is trap symbol */
                Sprintf(outbuf, (cmode == GPCOORDS_SCREEN) ? "%s  "
                                  : (cmode == GPCOORDS_MAP) ? "%8s  "
                                      : "%12s  ",
                        coord_desc(x, y, coordbuf, cmode));
                Sprintf(eos(outbuf), "%s  ", encglyph(glyph));
                /* guard against potential overflow */
                lookbuf[sizeof lookbuf - 1 - strlen(outbuf)] = '\0';
                Strcat(outbuf, lookbuf);
                putmixed(win, 0, outbuf);
            }
        }
    }
    if (count)
        display_nhwindow(win, TRUE);
    else
        pline("%s没有看到或记住的陷阱.", nearby ? "附近" : "");
    destroy_nhwindow(win);
}

/* display of discovered engravings including headstones, even when they're
   covered provided they've been read */
staticfn void
look_engrs(boolean nearby)
{
    winid win;
    struct engr *e;
    char lookbuf[BUFSZ], outbuf[BUFSZ];
    coordxy x, y, lo_x, lo_y, hi_x, hi_y;
    boolean is_headstone;
    nhsym sym;
    int glyph, count = 0;

    win = create_nhwindow(NHW_TEXT);
    look_region_nearby(&lo_x, &lo_y, &hi_x, &hi_y, nearby);
    /*assert(lo_x >= 1 && lo_y >= 0 && hi_x < MAXCO && hi_y < MAXLI);*/
    for (y = lo_y; y <= hi_y; y++) {
        for (x = lo_x; x <= hi_x; x++) {
            lookbuf[0] = '\0';
            if (!levl[x][y].seenv)
                continue;
            /* this won't find remembered engravings which aren't there
               anymore (in case the hero is unaware that they're gone;
               scuffed away by monster movement or deleted during shop
               or vault wall repair); not sure what to do about that */
            e = engr_at(x, y);
            if (!e)
                continue;
            is_headstone = IS_GRAVE(svl.lastseentyp[x][y]);
            Sprintf(lookbuf, " (%s", is_headstone ? "墓碑" : "刻字");
            (void) add_quoted_engraving(x, y, lookbuf, TRUE);
            /* the paren is used by farlook and add_quoted_engraving()
               expected to see it; we don't want it here */
            if (is_headstone) {
                (void) strsubst(lookbuf, " (墓碑,", "");
                (void) strsubst(lookbuf, " (墓碑", "");
            } else {
                (void) strsubst(lookbuf, " (刻字,", "");
                (void) strsubst(lookbuf, " (刻字", "刻字");
            }

            glyph = glyph_at(x, y);
            sym = glyph_is_cmap(glyph) ? glyph_to_cmap(glyph) : SYM_NOTHING;
            if (is_cmap_engraving(sym) || sym == S_grave) {
                /* engraving or grave+headstone shown on the map */
                ++count;
            } else {
                /* engraving or grave covered by object(s) */
                Snprintf(eos(lookbuf), sizeof lookbuf - strlen(lookbuf),
                         ", 被%s遮挡", encglyph(glyph));
                glyph = is_headstone ? cmap_to_glyph(S_grave)
                                     : engraving_to_glyph(e);
                ++count;
            }
            if (*lookbuf) { /* (redundant) */
                char coordbuf[20], cmode;

                cmode = (iflags.getpos_coords != GPCOORDS_NONE)
                           ? iflags.getpos_coords : GPCOORDS_MAP;
                if (count == 1) {
                    Sprintf(outbuf, "%s看到或记住的刻字%s:",
                            nearby ? "附近" : "",
                            nearby ? "" : "该层");
                    putstr(win, 0, upstart(outbuf));
                    /* hack alert! Qt watches a text window for any line
                       with 4 consecutive spaces and renders the window
                       in a fixed-width font it if finds at least one */
                    putstr(win, 0, "    "); /* separator */
                }
                /* prefix: "coords  C  " where 'C' is engrvng|grave symbol */
                Sprintf(outbuf, (cmode == GPCOORDS_SCREEN) ? "%s  "
                                  : (cmode == GPCOORDS_MAP) ? "%8s  "
                                      : "%12s  ",
                        coord_desc(x, y, coordbuf, cmode));
                Sprintf(eos(outbuf), "%s ", encglyph(glyph));
                /* guard against potential overflow */
                lookbuf[sizeof lookbuf - 1 - strlen(outbuf)] = '\0';
                Strcat(outbuf, lookbuf);
                putmixed(win, 0, outbuf);
            }
        }
    }
    if (count)
        display_nhwindow(win, TRUE);
    else
        pline("%s没有看到或记住的刻痕.", nearby ? "附近" : "");
    destroy_nhwindow(win);
}

static const char *suptext1[] = {
    "%s是某支劫掠的兽人部落的成员, ",
    "据传该部落曾残暴地袭击并洗劫",
    "了那个通常安居乐业的城镇, 该",
    "镇位于侏儒矿脉的深处.",
    "",
    "这支凶残部族的成员们自豪且倔",
    "强地在他们的名字中宣示对首领",
    "%s的效忠.",
    (char *) 0,
};

static const char *suptext2[] = {
    "\"%s\"是地下城某位臭名昭著的兽",
    "人的惯用名, 此人以\"从盗贼手中",
    "收购财物并转手牟利\"而闻名.",
    "",
    "该嫌犯最后一次被目击时, 正徘徊",
    "在通往地精矿坑的楼梯附近.",
    (char *) 0,
};

staticfn void
do_supplemental_info(
    char *name,
    struct permonst *pm,
    boolean without_asking)
{
    const char **textp;
    winid datawin = WIN_ERR;
    char *entrytext = name, *bp = (char *) 0, *bp2 = (char *) 0;
    char question[QBUFSZ];
    boolean yes_to_moreinfo = FALSE;
    boolean is_marauder = is_orc(pm);

    /*
     * Provide some info on some specific things
     * meant to support in-game mythology, and not
     * available from data.base or other sources.
     */
    if (is_marauder && (strlen(name) < (BUFSZ - 1))) {
        char fullname[BUFSZ];

        bp = strstri(name, " of ");
        bp2 = strstri(name, " the Fence");

        if (bp || bp2) {
            Strcpy(fullname, name);
            if (!without_asking) {
                Strcpy(question, "更多关于\"");
                /* +2 => length of "\"?" */
                copynchars(eos(question), entrytext,
                        (int) (sizeof question - 1 - (strlen(question) + 2)));
                Strcat(question, "\"的信息?");
                if (y_n(question) == 'y')
                yes_to_moreinfo = TRUE;
            }
            if (yes_to_moreinfo) {
                int i, subs = 0;
                const char *gang = (char *) 0;

                if (bp) {
                    textp = suptext1;
                    gang = bp + 4;
                    *bp = '\0';
                } else {
                    textp = suptext2;
                    gang = "";
                }
                datawin = create_nhwindow(NHW_MENU);
                for (i = 0; textp[i]; i++) {
                    char buf[BUFSZ];
                    const char *txt;

                    if (strstri(textp[i], "%s") != 0) {
                        Sprintf(buf, textp[i], subs++ ? gang : fullname);
                        txt = buf;
                    } else
                        txt = textp[i];
                    putstr(datawin, 0, txt);
                }
                display_nhwindow(datawin, FALSE);
                destroy_nhwindow(datawin), datawin = WIN_ERR;
            }
        }
    }
}

RESTORE_WARNING_FORMAT_NONLITERAL

/* the #whatis command */
int
dowhatis(void)
{
    return do_look(0, (coord *) 0);
}

/* the #glance command */
int
doquickwhatis(void)
{
    return do_look(1, (coord *) 0);
}

/* the #showtrap command */
int
doidtrap(void)
{
    struct trap *trap;
    int tt, glyph;
    coordxy x, y;

    if (!getdir("^"))
        return ECMD_CANCEL;
    x = u.ux + u.dx;
    y = u.uy + u.dy;

    /* trapped doors and chests used to be shown as fake bear traps;
       they have their own trap types now but aren't part of the ftrap
       chain; usually they revert to normal door or chest when the hero
       sees them but player might be using '^' while the hero is blind */
    glyph = glyph_at(x, y);
    if (glyph_is_trap(glyph)
        && ((tt = glyph_to_trap(glyph)) == BEAR_TRAP
            || tt == TRAPPED_DOOR || tt == TRAPPED_CHEST)) {
        boolean chesttrap = trapped_chest_at(tt, x, y);

        if (chesttrap || trapped_door_at(tt, x, y)) {
            pline("那是个有陷阱的%s.", chesttrap ? "箱子" : "门");
            return ECMD_OK; /* trap ID'd, but no time elapses */
        }
    }

    for (trap = gf.ftrap; trap; trap = trap->ntrap)
        if (trap->tx == x && trap->ty == y) {
            if (!trap->tseen)
                break;
            tt = trap->ttyp;
            if (u.dz) {
                if (u.dz < 0 ? is_hole(tt) : tt == ROCKTRAP)
                    break;
            }
            pline("那是个%s%s%s.",
                  !trap->madeby_u ? "" : "由你", /*修改语序:an(trapname(tt, FALSE)),*/
                  !trap->madeby_u
                     ? ""
                     : (tt == WEB)
                        ? "编织的"
                        /* trap doors & spiked pits can't be made by
                           player, and should be considered at least
                           as much "set" as "dug" anyway */
                        : (tt == HOLE || tt == PIT)
                           ? "挖出的"
                           : "设置的",
                  trapname(tt, FALSE)); /*修改语序:!trap->madeby_u ? "" : "由你");*/
            return ECMD_OK;
        }
    pline("那里看不到陷阱.");
    return ECMD_OK;
}

/*
    Implements a rudimentary if/elif/else/endif interpreter and use
    conditionals in dat/cmdhelp to describe what command each keystroke
    currently invokes, so that there isn't a lot of "(debug mode only)"
    and "(if number_pad is off)" cluttering the feedback that the user
    sees.  (The conditionals add quite a bit of clutter to the raw data
    but users don't see that.  number_pad produces a lot of conditional
    commands:  basic letters vs digits, 'g' vs 'G' for '5', phone
    keypad vs normal layout of digits, and QWERTZ keyboard swap between
    y/Y/^Y/M-y/M-Y/M-^Y and z/Z/^Z/M-z/M-Z/M-^Z.)

    The interpreter understands
     '&#' for comment,
     '&? option' for 'if' (also '&? !option'
                           or '&? option=value[,value2,...]'
                           or '&? !option=value[,value2,...]'),
     '&: option' for 'elif' (with argument variations same as 'if';
                             any number of instances for each 'if'),
     '&:' for 'else' (also '&: #comment';
                      0 or 1 instance for a given 'if'), and
     '&.' for 'endif' (also '&. #comment'; required for each 'if').

    The option handling is a bit of a mess, with no generality for
    which options to deal with and only a comma separated list of
    integer values for the '=value' part.  number_pad is the only
    supported option that has a value; the few others (wizard/debug,
    rest_on_space, #if SHELL, #if SUSPEND) are booleans.
*/

staticfn void
whatdoes_help(void)
{
    dlb *fp;
    char *p, buf[BUFSZ];
    winid tmpwin;

    fp = dlb_fopen(KEYHELP, "r");
    if (!fp) {
        pline("Cannot open \"%s\" data file!", KEYHELP);
        display_nhwindow(WIN_MESSAGE, TRUE);
        return;
    }
    tmpwin = create_nhwindow(NHW_TEXT);
    while (dlb_fgets(buf, (int) sizeof buf, fp)) {
        if (*buf == '#')
            continue;
        for (p = buf; *p; p++)
            if (*p != ' ' && *p != '\t')
                break;
        putstr(tmpwin, 0, p);
    }
    (void) dlb_fclose(fp);
    display_nhwindow(tmpwin, TRUE);
    destroy_nhwindow(tmpwin);
}

#if 0
#define WD_STACKLIMIT 5
struct wd_stack_frame {
    Bitfield(active, 1);
    Bitfield(been_true, 1);
    Bitfield(else_seen, 1);
};

staticfn boolean whatdoes_cond(char *, struct wd_stack_frame *, int *, int);

staticfn boolean
whatdoes_cond(char *buf, struct wd_stack_frame *stack, int *depth, int lnum)
{
    const char badstackfmt[] = "cmdhlp: too many &%c directives at line %d.";
    boolean newcond, neg, gotopt;
    char *p, *q, act = buf[1];
    int np = 0;

    newcond = (act == '?' || !stack[*depth].been_true);
    buf += 2;
    mungspaces(buf);
    if (act == '#' || *buf == '#' || !*buf || !newcond) {
        gotopt = (*buf && *buf != '#');
        *buf = '\0';
        neg = FALSE; /* lint suppression */
        p = q = (char *) 0;
    } else {
        gotopt = TRUE;
        if ((neg = (*buf == '!')) != 0)
            if (*++buf == ' ')
                ++buf;
        p = strchr(buf, '='), q = strchr(buf, ':');
        if (!p || (q && q < p))
            p = q;
        if (p) { /* we have a value specified */
            /* handle a space before or after (or both) '=' (or ':') */
            if (p > buf && p[-1] == ' ')
                p[-1] = '\0'; /* end of keyword in buf[] */
            *p++ = '\0'; /* terminate keyword, advance to start of value */
            if (*p == ' ')
                p++;
        }
    }
    if (*buf && (act == '?' || act == ':')) {
        if (!strcmpi(buf, "number_pad")) {
            if (!p) {
                newcond = iflags.num_pad;
            } else {
                /* convert internal encoding (separate yes/no and 0..3)
                   back to user-visible one (-1..4) */
                np = iflags.num_pad ? (1 + iflags.num_pad_mode) /* 1..4 */
                                    : (-1 * iflags.num_pad_mode); /* -1..0 */
                newcond = FALSE;
                for (; p; p = q) {
                    q = strchr(p, ',');
                    if (q)
                        *q++ = '\0';
                    if (atoi(p) == np) {
                        newcond = TRUE;
                        break;
                    }
                }
            }
        } else if (!strcmpi(buf, "rest_on_space")) {
            newcond = flags.rest_on_space;
        } else if (!strcmpi(buf, "debug") || !strcmpi(buf, "wizard")) {
            newcond = flags.debug; /* == wizard */
        } else if (!strcmpi(buf, "shell")) {
#ifdef SHELL
            /* should we also check sysopt.shellers? */
            newcond = TRUE;
#else
            newcond = FALSE;
#endif
        } else if (!strcmpi(buf, "suspend")) {
#ifdef SUSPEND
            /* sysopt.shellers is also used for dosuspend()... */
            newcond = TRUE;
#else
            newcond = FALSE;
#endif
        } else {
            impossible(
                "cmdhelp: unrecognized &%c conditional at line %d: \"%.20s\"",
                       act, lnum, buf);
            neg = FALSE;
        }
        /* this works for number_pad too: &? !number_pad:-1,0
           would be true for 1..4 after negation */
        if (neg)
            newcond = !newcond;
    }
    switch (act) {
    default:
    case '#': /* comment */
        break;
    case '.': /* endif */
        if (--*depth < 0) {
            impossible(badstackfmt, '.', lnum);
            *depth = 0;
        }
        break;
    case ':': /* else or elif */
        if (*depth == 0 || stack[*depth].else_seen) {
            impossible(badstackfmt, ':', lnum);
            *depth = 1; /* so that stack[*depth - 1] is a valid access */
        }
        if (stack[*depth].active || stack[*depth].been_true
            || !stack[*depth - 1].active)
            stack[*depth].active = 0;
        else if (newcond)
            stack[*depth].active = stack[*depth].been_true = 1;
        if (!gotopt)
            stack[*depth].else_seen = 1;
        break;
    case '?': /* if */
        if (++*depth >= WD_STACKLIMIT) {
            impossible(badstackfmt, '?', lnum);
            *depth = WD_STACKLIMIT - 1;
        }
        stack[*depth].active = (newcond && stack[*depth - 1].active) ? 1 : 0;
        stack[*depth].been_true = stack[*depth].active;
        stack[*depth].else_seen = 0;
        break;
    }
    return stack[*depth].active ? TRUE : FALSE;
}
#endif /* 0 */

char *
dowhatdoes_core(char q, char *cbuf)
{
    char buf[BUFSZ];
#if 0
    dlb *fp;
    struct wd_stack_frame stack[WD_STACKLIMIT];
    boolean cond;
    int ctrl, meta, depth = 0, lnum = 0;
#endif /* 0 */
    const char *ec_desc;

    if ((ec_desc = key2extcmddesc(q)) != NULL) {
        char keybuf[QBUFSZ];

        /* note: if "%-8s" gets changed, the "%8.8s" in dowhatdoes() will
           need a comparable change */
        Sprintf(buf, "%-8s%s.", key2txt(q, keybuf), ec_desc);
        Strcpy(cbuf, buf);
        return cbuf;
    }
    return 0;
#if 0
    fp = dlb_fopen(CMDHELPFILE, "r");
    if (!fp) {
        pline("Cannot open \"%s\" data file!", CMDHELPFILE);
        return 0;
    }

    meta = (0x80 & (uchar) q) != 0;
    if (meta)
        q &= 0x7f;
    ctrl = (0x1f & (uchar) q) == (uchar) q;
    if (ctrl)
        q |= 0x40; /* NUL -> '@', ^A -> 'A', ... ^Z -> 'Z', ^[ -> '[', ... */
    else if (q == 0x7f)
        ctrl = 1, q = '?';

    (void) memset((genericptr_t) stack, 0, sizeof stack);
    cond = stack[0].active = 1;
    while (dlb_fgets(buf, sizeof buf, fp)) {
        ++lnum;
        if (buf[0] == '&' && buf[1] && strchr("?:.#", buf[1])) {
            cond = whatdoes_cond(buf, stack, &depth, lnum);
            continue;
        }
        if (!cond)
            continue;
        if (meta ? (buf[0] == 'M' && buf[1] == '-'
                    && (ctrl ? buf[2] == '^' && highc(buf[3]) == q
                             : buf[2] == q))
                 : (ctrl ? buf[0] == '^' && highc(buf[1]) == q
                         : buf[0] == q)) {
            (void) strip_newline(buf);
            if (strchr(buf, '\t'))
                (void) tabexpand(buf);
            if (meta && ctrl && buf[4] == ' ') {
                (void) strncpy(buf, "M-^?    ", 8);
                buf[3] = q;
            } else if (meta && buf[3] == ' ') {
                (void) strncpy(buf, "M-?     ", 8);
                buf[2] = q;
            } else if (ctrl && buf[2] == ' ') {
                (void) strncpy(buf, "^?      ", 8);
                buf[1] = q;
            } else if (buf[1] == ' ') {
                (void) strncpy(buf, "?       ", 8);
                buf[0] = q;
            }
            (void) dlb_fclose(fp);
            Strcpy(cbuf, buf);
            return cbuf;
        }
    }
    (void) dlb_fclose(fp);
    if (depth != 0)
        impossible("cmdhelp: mismatched &? &: &. conditionals.");
    return (char *) 0;
#endif /* 0 */
}

/* the whatdoes command */
int
dowhatdoes(void)
{
    static boolean once = FALSE;
    char bufr[BUFSZ];
    char q, *reslt;

    if (!once) {
        pline("用'&'或者'?'来获取更多信息. %s",
#ifdef ALTMETA
              iflags.altmeta ? "(按下两次ESC以退出. )" :
#endif
              "");
        once = TRUE;
    }
#if defined(UNIX) || defined(VMS)
    introff(); /* disables ^C but not ^\ */
#endif
    q = yn_function("什么命令?", (char *) 0, '\0', TRUE);
#ifdef ALTMETA
    if (q == '\033' && iflags.altmeta) {
        /* in an ideal world, we would know whether another keystroke
           was already pending, but this is not an ideal world...
           if user typed ESC, we'll essentially hang until another
           character is typed */
        q = yn_function("]", (char *) 0, '\0', TRUE);
        if (q != '\033')
            q = (char) ((uchar) q | 0200);
    }
#endif /*ALTMETA*/
#if defined(UNIX) || defined(VMS)
    intron(); /* reenables ^C */
#endif
    reslt = dowhatdoes_core(q, bufr);
    if (reslt) {
        char *p = strchr(reslt, '\n'); /* 'm' prefix has two lines of output */

        if (q == '&' || q == '?')
            whatdoes_help();
        if (!p) {
            /* normal usage; 'reslt' starts with key, some indentation, and
               then explanation followed by '.' for sentence punctuation */
            pline("%s", reslt);
        } else {
            /* for 'm' prefix, where 'reslt' has an embedded newline to
               indicate and separate two lines of output; we add a comma to
               first line so that the combination is a complete sentence */
            *p = '\0'; /* replace embedded newline with end of first line */
            pline("%s,", reslt);
            /* cheat by knowing how dowhatdoes_core() handles key portion */
            pline("%8.8s%s", reslt, p + 1);
        }
    } else {
        pline("没有'%s'这种命令, char code %d (0%03o or 0x%02x).",
              visctrl(q), (uchar) q, (uchar) q, (uchar) q);
    }
    return ECMD_OK;
}

staticfn void
docontact(void)
{
    winid cwin = create_nhwindow(NHW_TEXT);
    char buf[BUFSZ];

    if (sysopt.support) {
        /*XXX overflow possibilities*/
        Sprintf(buf, "要联系本地支持, %s", sysopt.support);
        putstr(cwin, 0, buf);
        putstr(cwin, 0, "");
    } else if (sysopt.fmtd_wizard_list) { /* formatted SYSCF WIZARDS */
        Sprintf(buf, "要联系本地支持, 请联系%s.",
                sysopt.fmtd_wizard_list);
        putstr(cwin, 0, buf);
        putstr(cwin, 0, "");
    }
    putstr(cwin, 0, "如需直接联系NetHack开发团队, ");
    /*XXX overflow possibilities*/
    Sprintf(buf, "请填写我们网站上的'Contact'表单或发送邮件至<%s>.",
            DEVTEAM_EMAIL);
    putstr(cwin, 0, buf);
    putstr(cwin, 0, "");
    putstr(cwin, 0, "如需了解有关NetHack的更多信息, 或报告错误,");
    Sprintf(buf, "请访问我们的网站\"%s\".", DEVTEAM_URL);
    putstr(cwin, 0, buf);
    putstr(cwin, 0, "");
    putstr(cwin, 0, "(译者注: 中文版请访问");
    Sprintf(buf, "\"https://nethack-cn.github.io/\". )");
    putstr(cwin, 0, buf);
    Sprintf(buf, "仓库: https://github.com/StackC00ki3/Nethack-cn. )");
    putstr(cwin, 0, buf);
    display_nhwindow(cwin, FALSE);
    destroy_nhwindow(cwin);
}

staticfn void
dispfile_help(void)
{
    display_file(HELP, TRUE);
}

staticfn void
dispfile_shelp(void)
{
    display_file(SHELP, TRUE);
}

staticfn void
dispfile_optionfile(void)
{
    display_file(OPTIONFILE, TRUE);
}

staticfn void
dispfile_optmenu(void)
{
    display_file(OPTMENUHELP, TRUE);
}

staticfn void
dispfile_license(void)
{
    display_file(LICENSE, TRUE);
}

staticfn void
dispfile_debughelp(void)
{
    display_file(DEBUGHELP, TRUE);
}

staticfn void
dispfile_usagehelp(void)
{
    display_file(USAGEHELP, TRUE);
}

staticfn void
hmenu_doextversion(void)
{
    (void) doextversion();
}

staticfn void
hmenu_dohistory(void)
{
    (void) dohistory();
}

staticfn void
hmenu_dowhatis(void)
{
    (void) dowhatis();
}

staticfn void
hmenu_dowhatdoes(void)
{
    (void) dowhatdoes();
}

staticfn void
hmenu_doextlist(void)
{
    (void) doextlist();
}

staticfn void
domenucontrols(void)
{
    winid cwin = create_nhwindow(NHW_TEXT);

    show_menu_controls(cwin, FALSE);
    display_nhwindow(cwin, FALSE);
    destroy_nhwindow(cwin);
}

/* data for dohelp() */
static const struct {
    void (*f)(void);
    const char *text;
} help_menu_items[] = {
    { hmenu_doextversion, "关于NetHack(版本信息)." },
    { dispfile_help, "游戏及命令的详细说明." },
    { dispfile_shelp, "游戏命令列表." },
    { hmenu_dohistory, "NetHack的简要历史." },
    { hmenu_dowhatis, "游戏中显示的某个特定符号的信息." },
    { hmenu_dowhatdoes, "某个特定按键的功能说明." },
    { option_help, "游戏选项列表." },
    { dispfile_optionfile, "游戏选项的详细说明." },
    { dispfile_optmenu, "使用%s命令设置选项." },
    { dokeylist, "键盘命令完整列表." },
    { hmenu_doextlist, "扩展命令列表." },
    { domenucontrols, "菜单控制键列表." },
    { dispfile_usagehelp, "NetHack命令行介绍." },
    { dispfile_license, "NetHack许可协议." },
    { docontact, "支持信息." },
#ifdef PORT_HELP
    { port_help, "%s特定的帮助和命令." },
#endif
    { dispfile_debughelp, "巫师模式命令列表." },
    { (void (*)(void)) 0, (char *) 0 }
};

DISABLE_WARNING_FORMAT_NONLITERAL

/* the #help command */
int
dohelp(void)
{
    winid tmpwin = create_nhwindow(NHW_MENU);
    char helpbuf[QBUFSZ], tmpbuf[QBUFSZ];
    int i, n;
    menu_item *selected;
    anything any;
    int sel;
    int clr = NO_COLOR;

    any = cg.zeroany; /* zero all bits */
    start_menu(tmpwin, MENU_BEHAVE_STANDARD);

    for (i = 0; help_menu_items[i].text; i++) {
        if (!wizard && help_menu_items[i].f == dispfile_debughelp)
            continue;
        if (sysopt.hideusage && help_menu_items[i].f == dispfile_usagehelp)
            continue;

        if (help_menu_items[i].text[0] == '%') {
            Sprintf(helpbuf, help_menu_items[i].text, PORT_ID);
        } else if (help_menu_items[i].f == dispfile_optmenu) {
            Sprintf(helpbuf, help_menu_items[i].text, setopt_cmd(tmpbuf));
        } else {
            Strcpy(helpbuf, help_menu_items[i].text);
        }
        any.a_int = i + 1;
        add_menu(tmpwin, &nul_glyphinfo, &any, 0, 0, ATR_NONE, clr,
                 helpbuf, MENU_ITEMFLAGS_NONE);
    }
    end_menu(tmpwin, "选择一项:");
    n = select_menu(tmpwin, PICK_ONE, &selected);
    destroy_nhwindow(tmpwin);
    if (n > 0) {
        sel = selected[0].item.a_int - 1;
        free((genericptr_t) selected);
        (void) (*help_menu_items[sel].f)();
    }
    return ECMD_OK;
}

RESTORE_WARNING_FORMAT_NONLITERAL

/* format the key or extended command name of command used to set options;
   normally 'O' but could be bound to something else, or not bound at all;
   with the implementation of a simple options subset, now need 'mO' to get
   the full options command; format it as 'm O' */
staticfn char *
setopt_cmd(char *outbuf)
{
    char cmdbuf[QBUFSZ];
    const char *cmdnm;
    char key;

    Strcpy(outbuf, "\'");
    /* #optionsfull */
    key = cmd_from_func(doset);
    if (key) {
        Strcat(outbuf, visctrl(key));
    } else {
        /* extended command name, with leading "#" */
        cmdnm = cmdname_from_func(doset, cmdbuf, TRUE);
        if (!cmdnm) /* paranoia */
            cmdnm = "optionsfull";
        Sprintf(eos(outbuf), "%s%.31s", (*cmdnm != '#') ? "#" : "", cmdnm);

        /* since there's no key bound to #optionsfull, include 'm O' */
        Strcat(outbuf, "\'或\'");
        /* m prefix plus #options */
        key = cmd_from_func(do_reqmenu);
        if (key) {
            /* key for 'm' prefix */
            Strcat(outbuf, visctrl(key));
        } else {
            /* extended command name for 'm' prefix */
            cmdnm = cmdname_from_func(do_reqmenu, cmdbuf, TRUE);
            if (!cmdnm)
                cmdnm = "reqmenu";
            Sprintf(eos(outbuf), "%s%.31s", (*cmdnm != '#') ? "#" : "", cmdnm);
        }
        /* this is slightly iffy because the user shouldn't type <space> to
           get the command we're describing, but it improves readability */
        Strcat(outbuf, " ");
        /* now #options, normally 'O' */
        key = cmd_from_func(doset_simple);
        if (key) {
            Strcat(outbuf, visctrl(key));
        } else {
            /* extended command name */
            cmdnm = cmdname_from_func(doset_simple, cmdbuf, TRUE);
            if (!cmdnm) /* paranoia */
                cmdnm = "options";
            Sprintf(eos(outbuf), "%s%.31s", (*cmdnm != '#') ? "#" : "", cmdnm);
        }
    }
    Strcat(outbuf, "\'");
    return outbuf;
}

/* the 'V' command; also a choice for '?' */
int
dohistory(void)
{
    display_file(HISTORY, TRUE);
    return ECMD_OK;
}

/*pager.c*/
