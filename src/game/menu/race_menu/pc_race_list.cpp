/* pc_race_list.cpp - PC (ROADMAP 35, no original): the pre-race menu's list
 * of every car of a race of more than 6 (pc_race_list.h).
 *
 * PC (2026-12-03, ROADMAP 116, user: "Get rid of the old opaque overlay
 * approach. It should just look the the normal 6 car design but able to
 * scroll the additional UI items"): the page's own 6 rows scroll.  Before,
 * an opaque box of our own (an Item drawing stamps of the rows' layout
 * items, with a scroll bar) covered them.
 *
 * PcRaceList is an Object of the page's tree that draws nothing, made by
 * the first row hook of a pre-race page whose session has
 * ShortMenuArgs::allCount > 6.  Each row hook gives it its hooked layout item
 * (the name, or the time / points); the first one of a row also finds the
 * row's number box among the page's plain items (a text of digits in that
 * row's band: "1".."6").  A scroll sets the texts of the page's Items of
 * those layout items - the number, the name and the time / points of car
 * offset + row, the player's line in SHORT_MENU_HIGHLIGHT as the hooks do -
 * so every row keeps GT3's look (strip, number box, fonts, fades).  The
 * Items are found again under the page's parent for each scroll (an Item
 * whose res is the row's layout item, alive), so no pointer to one is kept:
 * the page's items die on their own (their fade-out), this object at once
 * (Object::virtual_4: kill). The hook's own Item is not under the parent yet
 * (createObject attaches it after the hook): the hook passes it, and it gets
 * its car's texts at once (no frame of the first 6).  The input (control
 * thread) only moves `offset'; the texts are set by this object's update
 * (the render thread, which draws them). */
#include "game/menu/framework/T213_menu_item.h"            /* gt2k_menu::Item (res, text, textColor, setText) */
#include "game/menu/framework/T214_menu_control.h"         /* gt2k_menu::MenuControl (up / down) */
#include "game/menu/framework/T220_object.h"               /* gt2k_menu::Object (operator new: the menu heap) */
#include "game/menu/framework/T229_page_layout.h"          /* PageLayout, MenuLayer, MenuLayoutItem, ITEM_* */
#include "game/menu/framework/T233_menu_sound.h"           /* menu_play_se, MENU_SE_CURSOR */
#include "game/data/messages/T114_msg_shortmenu.h"        /* g_002B1B30, the SHORTMENU texts ("pt" / "pts") */
#include "game/data/T489_car_database.h"         /* db_car_name */
#include "game/common/T494_text_utils.h"           /* format_time */
#include "engine/pdistd/T534_sprintf.h"              /* sprintf */
#include "libc.h"                           /* strcmp */
#include "game/menu/race_menu/T102_race_menu_helpers.h"    /* ShortMenuArgs (all, allCount) */
#include "game/menu/race_menu/pc_race_list.h"
#include "game/menu/race_menu/shortmenu_internal.h"                           /* g_003514F0, SHORT_MENU_HIGHLIGHT */

namespace gt2k_menu {

enum {
    PC_LIST_ROWS    = 6,                    /* the page's rows (list[6]) */
    PC_LIST_NUMBERS = 2                     /* a row's number boxes at most */
};

/* The parts of a row: its layout items. */
enum {
    PC_PART_NAME   = 0,                     /* qm_list_car_name */
    PC_PART_RIGHT  = 1,                     /* qm_list_time / qm_pt */
    PC_PART_NUMBER = 2                      /* the number boxes (PC_LIST_NUMBERS) */
};

class PcRaceList;
/* The list of the page being shown (NULL: none); cleared by its
 * destructor. */
static PcRaceList *s_list = NULL;

class PcRaceList : public Object {
public:
    PcRaceList();
    virtual ~PcRaceList();
    virtual void virtual_1();               /* the texts after a scroll */

    void addRow(PageLayout *layout, MenuLayoutItem *item, Item *made, int column, int row);
    void scanRow(PageLayout *layout, MenuLayoutItem *item, int row);
    void apply();                           /* every row's Items under the parent, for `offset' */
    void setItem(Item *it, int row, int part);
    int  rowOf(const MenuLayoutItem *res, int *part) const;

    MenuLayoutItem *name[PC_LIST_ROWS];     /* the rows' layout items (NULL: none seen) */
    MenuLayoutItem *right[PC_LIST_ROWS];
    MenuLayoutItem *number[PC_LIST_ROWS][PC_LIST_NUMBERS];
    int  numberCount[PC_LIST_ROWS];
    int  scanned[PC_LIST_ROWS];
    int  rightKind[PC_LIST_ROWS];           /* PC_RACE_LIST_TIME / _POINTS */
    int  offset;                            /* the first car shown (the input moves it) */
    int  shown;                             /* the offset the Items show */
};

/* No rows yet; the offset that shows the player's line (the player starts
 * last: the last 6 then). */
PcRaceList::PcRaceList()
{
    for (int r = 0; r < PC_LIST_ROWS; r++) {
        name[r] = NULL;
        right[r] = NULL;
        numberCount[r] = 0;
        scanned[r] = 0;
        rightKind[r] = PC_RACE_LIST_TIME;
    }
    ShortMenuArgs *args = g_003514F0;
    int count = args->allCount;
    int player = -1;
    for (int i = 0; i < count; i++) {
        if (args->all[i].highlight != 0) {
            player = i;
            break;
        }
    }
    offset = player - (PC_LIST_ROWS - 1);
    if (offset > count - PC_LIST_ROWS)
        offset = count - PC_LIST_ROWS;
    if (offset < 0)
        offset = 0;
    shown = offset;                         /* (the rows get it as they are made) */
}

PcRaceList::~PcRaceList()
{
    if (s_list == this)
        s_list = NULL;
}

/* The page's plain items in the band of row `row' (its hooked item's
 * vertical centre, no taller than half again its height) whose text is
 * digits: its number boxes. */
void PcRaceList::scanRow(PageLayout *layout, MenuLayoutItem *item, int row)
{
    MenuLayer *l = layout->layer;
    f32 cy = item->y + item->h * 0.5f;

    scanned[row] = 1;
    numberCount[row] = 0;
    if (l == NULL)
        return;
    for (int i = 0; i < l->itemCount && numberCount[row] < PC_LIST_NUMBERS; i++) {
        MenuLayoutItem *it = l->items[i];
        f32 d = it->y + it->h * 0.5f - cy;
        if (d < -3.0f || d > 3.0f || it->h > item->h * 1.5f)
            continue;
        if ((it->flags & ITEM_HAS_TEXT) == 0 || it->text == NULL || it->text->text == NULL ||
            it->text->text[0] == '\0')
            continue;
        int digits = 1;
        for (const char *s = it->text->text; *s != '\0'; s++) {
            if (*s < '0' || *s > '9')
                digits = 0;
        }
        if (digits)
            number[row][numberCount[row]++] = it;
    }
}

/* Row `row''s hooked item (column: PC_RACE_LIST_*) and the Item its hook
 * made of it: the row's parts, the Item's texts for the car shown there
 * (the row's number boxes too, the first time: they are built). */
void PcRaceList::addRow(PageLayout *layout, MenuLayoutItem *item, Item *made, int column, int row)
{
    if (column == PC_RACE_LIST_NAME) {
        name[row] = item;
    } else {
        right[row] = item;
        rightKind[row] = column;
    }
    if (made != NULL)
        setItem(made, row, column == PC_RACE_LIST_NAME ? PC_PART_NAME : PC_PART_RIGHT);
    if (scanned[row] == 0) {
        scanRow(layout, item, row);
        apply();                            /* (the number boxes: already under the parent) */
    }
}

/* The row and part of layout item `res' (-1: none of the list's). */
int PcRaceList::rowOf(const MenuLayoutItem *res, int *part) const
{
    if (res == NULL)
        return -1;
    for (int r = 0; r < PC_LIST_ROWS; r++) {
        if (res == name[r]) {
            *part = PC_PART_NAME;
            return r;
        }
        if (res == right[r]) {
            *part = PC_PART_RIGHT;
            return r;
        }
        for (int k = 0; k < numberCount[r]; k++) {
            if (res == number[r][k]) {
                *part = PC_PART_NUMBER;
                return r;
            }
        }
    }
    return -1;
}

/* Item `it' of row `row''s part: the texts of car offset + row (the hooks'
 * formats; the player's line highlighted). */
void PcRaceList::setItem(Item *it, int row, int part)
{
    ShortMenuArgs *args = g_003514F0;
    char buf[0x80];

    if (args == NULL || it == NULL)
        return;
    int e = offset + row;
    if (e < 0 || e >= args->allCount)
        return;
    ShortMenuResultEntry *line = &args->all[e];

    if (part == PC_PART_NUMBER) {
        sprintf(buf, "%d", e + 1);
        it->setText(buf);
    } else if (part == PC_PART_NAME) {
        const char *car = line->car != 0 ? db_car_name(line->car) : NULL;
        if (car == NULL || car[0] == 0) {   /* (PC 2026-12-02: "" - a car the database lacks) */
            it->setText("---");
            it->textColor = 0;
        } else {
            sprintf(buf, "%s", car);
            it->setText(buf);
            it->textColor = line->highlight != 0 ? SHORT_MENU_HIGHLIGHT : 0;
        }
    } else {
        if (rightKind[row] == PC_RACE_LIST_POINTS) {
            if (line->car == 0)
                buf[0] = '\0';
            else if (line->points >= 2)
                sprintf(buf, "%d %s", line->points, g_002B1B30[SHORTMENU_TEXT_POINT_PLURAL]);
            else
                sprintf(buf, "%d %s", line->points, g_002B1B30[SHORTMENU_TEXT_POINT_SINGLE]);
        } else {
            format_time(buf, line->time);
        }
        it->setText(buf);
        it->textColor = line->highlight != 0 ? SHORT_MENU_HIGHLIGHT : 0;
    }
}

/* Every alive Item under the parent that is one of the rows' parts. */
void PcRaceList::apply()
{
    if (parent == NULL)
        return;
    for (Object *o = parent->child; o != NULL; o = o->sibling) {
        if (o->isAlive() == 0)
            continue;
        Item *it = dynamic_cast<Item *>(o);
        if (it == NULL)
            continue;
        int part = 0;
        int row = rowOf(it->res, &part);
        if (row >= 0)
            setItem(it, row, part);
    }
}

void PcRaceList::virtual_1()
{
    if (shown != offset) {
        shown = offset;
        apply();
    }
}

/* The page shows the laps (an object of hook `qm_laps'): a pre-race page
 * (the results pages have none). */
static int page_is_pre_race(PageLayout *layout)
{
    MenuLayer *l = layout->layer;

    if (l == NULL)
        return 0;
    for (int i = 0; i < l->objectCount; i++) {
        MenuLayoutItem *o = l->objects[i];
        if ((o->flags & ITEM_TYPE_MASK) == ITEM_HAS_TYPE && o->type != NULL && o->type->name != NULL &&
            strcmp(o->type->name, "qm_laps") == 0)
            return 1;
    }
    return 0;
}

/* An Item's text (its own, else its layout item's). */
static const char *item_text(const Item *it)
{
    if (it->text != NULL)
        return it->text;
    if (it->res != NULL && it->res->text != NULL && it->res->text->text != NULL)
        return it->res->text->text;
    return "";
}

} /* namespace gt2k_menu */

using namespace gt2k_menu;

void pc_race_list_row(PageLayout *layout, Object *parent, MenuLayoutItem *item, Item *made, int column, int row)
{
    ShortMenuArgs *args = g_003514F0;

    if (args == NULL || args->allCount <= PC_LIST_ROWS || row < 0 || row >= PC_LIST_ROWS ||
        layout == NULL || parent == NULL || item == NULL)
        return;
    if (page_is_pre_race(layout) == 0)
        return;
    PcRaceList *list = s_list;
    if (list == NULL || list->parent != parent || list->isAlive() == 0) {
        list = new PcRaceList;              /* Object::operator new: the menu heap */
        list->attachTo(parent);
        s_list = list;
    }
    list->addRow(layout, item, made, column, row);
}

void *pc_race_list_state(size_t *size)
{
    *size = sizeof(s_list);
    return &s_list;
}

void pc_race_list_input(const MenuControl *pad, int popupLevel)
{
    PcRaceList *list = s_list;
    ShortMenuArgs *args = g_003514F0;

    if (list == NULL || args == NULL || popupLevel != 0 || list->isAlive() == 0)
        return;
    int last = args->allCount - PC_LIST_ROWS;
    int at = list->offset;
    if (pad->up != 0 && at > 0)
        at--;
    else if (pad->down != 0 && at < last)
        at++;
    if (at != list->offset) {
        list->offset = at;                  /* the list's update sets the texts */
        menu_play_se(MENU_SE_CURSOR);
    }
}

void pc_race_list_debug_text(char *out, size_t size)
{
    PcRaceList *list = s_list;
    ShortMenuArgs *args = g_003514F0;
    size_t at = 0;

    if (size == 0)
        return;
    out[0] = '\0';
    if (list == NULL || args == NULL || list->isAlive() == 0 || list->parent == NULL) {
        snprintf(out, size, "no list (allCount %d)\n", args != NULL ? args->allCount : -1);
        return;
    }
    at += snprintf(out + at, size - at, "offset %d (shown %d) of %d cars\n", list->offset, list->shown,
                   args->allCount);
    for (int r = 0; r < PC_LIST_ROWS && at < size; r++) {
        const char *num = "?", *nm = "?", *rt = "?";
        u32 nmColor = 0, rtColor = 0;
        int numbers = 0;
        for (Object *o = list->parent->child; o != NULL; o = o->sibling) {
            Item *it = dynamic_cast<Item *>(o);
            if (it == NULL || o->isAlive() == 0)
                continue;
            int part = 0;
            if (list->rowOf(it->res, &part) != r)
                continue;
            if (part == PC_PART_NUMBER) {
                num = item_text(it);
                numbers++;
            } else if (part == PC_PART_NAME) {
                nm = item_text(it);
                nmColor = it->textColor;
            } else {
                rt = item_text(it);
                rtColor = it->textColor;
            }
        }
        at += snprintf(out + at, size - at, "row %d: [%s]x%d %s%s | %s%s\n", r, num, numbers, nm,
                       nmColor == SHORT_MENU_HIGHLIGHT ? " (hl)" : "", rt,
                       rtColor == SHORT_MENU_HIGHLIGHT ? " (hl)" : "");
    }
}
