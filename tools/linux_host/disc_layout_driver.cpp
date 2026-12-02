// Run the game's in-place loaders on trusted files from a GT3 volume.
#include "engine/io/file_loader_internal.h"
#include "engine/gfx/vram_internal.h"
#include "game/car/model/T456_car_model_file.h"
#include "game/course/T179_course_data.h"
#include "game/data/gcf_internal.h"
#include "game/debug/T088_logger_course_map.h"
#include "game/menu/framework/menu_links_internal.h"
#include "game/menu/gtmode/T459_prize_model.h"
#include "game/sound/T463_music_seq.h"
#include "game/sound/T466_bgm_ads.h"
#include "game/sound/T469_sound_effects.h"

static_assert(offsetof(PrizeModel, rootKeys) == 0x24 && offsetof(PrizeModel, focus) == 0x38);
static_assert(offsetof(LoggerCourseMap, tex) == 0x30);
static_assert(sizeof(GcfHeader) == 8 && sizeof(GcfSectionRef) == 8);

bool relocate_disc_fixture(const char *kind, void *p)
{
    if (!strcmp(kind, "prize"))
        prize_model_relocate(static_cast<PrizeModel *>(p));
    else if (!strcmp(kind, "logger"))
        static_cast<LoggerCourseMap *>(p)->relocate();
    else if (!strcmp(kind, "car"))
        carmodelfile_relocate(static_cast<CarModelFile *>(p));
    else if (!strcmp(kind, "course"))
        course_data_relocate(static_cast<CourseData *>(p));
    else if (!strcmp(kind, "imgs")) {
        auto *pack = static_cast<ImagePack *>(p);
        image_pack_relocate(pack);
        for (int i = 0; i < pack->count; ++i) {
            const auto &entry = pack->entries[i];
            if (image_pack_find(pack, entry.name) != entry.image)
                return false;
        }
    } else if (!strcmp(kind, "realtime")) {
        auto *data = static_cast<RealTimeData *>(p);
        realtime_relocate(data);
        auto *previous = g_realtimeData;
        g_realtimeData = data;
        bool found = true;
        for (u32 i = 0; i < data->count; i++) {
            if (realtime_find(data->entries[i].name) != &data->entries[i]) {
                found = false;
                break;
            }
        }
        g_realtimeData = previous;
        return found;
    } else if (!strcmp(kind, "font"))
        fontset_relocate(static_cast<FontSet *>(p));
    else if (!strcmp(kind, "kanji"))
        kanjifile_relocate(static_cast<KanjiFontFile *>(p));
    else if (!strcmp(kind, "pmb"))
        gt2k_menu::relocate_archive(p, static_cast<gt2k_menu::MenuLayoutData *>(p));
    else if (!strcmp(kind, "mbl"))
        gt2k_menu::relocate_link_file(p, static_cast<gt2k_menu::LinkFile *>(p));
    else if (!strcmp(kind, "gcf-header"))
        gcf_relocate_header(static_cast<GcfHeader *>(p));
    else if (!strcmp(kind, "ads-inf"))
        ads_inf_relocate(static_cast<AdsInf *>(p));
    else if (!strcmp(kind, "music-inf"))
        music_inf_relocate(static_cast<MusicInf *>(p));
    else if (!strcmp(kind, "se-inf"))
        se_inf_relocate(static_cast<SeInf *>(p));
    else
        return false;
    return true;
}
