/* dealer_presets.cpp - the dealer pictures' settings (dealer_presets.h).  No
 * original: new PC code (2026-12-08, ROADMAP 131). */
#include "modtools/dealer_presets.h"

#include "launcher/util.h"
#include "platform/ui_text.h"               /* N_ */

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace dealer_presets {

constexpr int kL = picture_maker::kWheelsLeft, kS = picture_maker::kWheelsStraight, kR = picture_maker::kWheelsRight;

/* PC (2026-12-08, ROADMAP 131): style 3, the front view with a small rear
 * view, two - its small car in the second colour, as on the discs (the game
 * draws it so since this day: game/app/pc_car_pictures.cpp).  PC
 * (2026-12-08, ROADMAP 137): its sameColor - the second colour the first's
 * unless picked (the game draws what it is asked). */
const Style kStyles[picture_maker::kDealerStyles] = {
    {N_(L"Two side views"), true, 2, {{0, N_(L"Car 1 wheels:" ), kS}, {1, N_(L"Car 2 wheels:"), kS}}, false},
    {N_(L"Close-up, front"), false, 1, {{0, N_(L"Wheels:"), kS}, {}}, false},
    {N_(L"Close-up, rear"), false, 1, {{0, N_(L"Wheels:"), kS}, {}}, false},
    {N_(L"Front view with a small rear view"), true, 2,
     {{1, N_(L"Front view's wheels:"), kL}, {0, N_(L"Small rear view's wheels:"), kR}}, true},
    {N_(L"Two cars: front and rear"), true, 2,
     {{0, N_(L"Front view's wheels:"), kS}, {1, N_(L"Rear view's wheels:"), kS}}, false},
    {N_(L"Side view"), false, 1, {{0, N_(L"Wheels:"), kS}, {}}, false},
    {N_(L"Front view"), false, 1, {{0, N_(L"Wheels:"), kS}, {}}, false},
    {N_(L"Front view with a rear view beside it"), true, 2,
     {{0, N_(L"Front view's wheels:"), kS}, {1, N_(L"Rear view's wheels:"), kL}}, false}};

const WheelRow kWheelRows[kWheelRowCount] = {{N_(L"Left"), kL}, {N_(L"Straight"), kS}, {N_(L"Right"), kR}};

/* PC (2026-12-06; the user: "The car logo position needs to be
 * configurable. Currently it can only show at the top middle which overlaps
 * on most picture styles. In the tool window, add the logo to the dealer
 * view, and let the user select from the various positions seen in original
 * data."): the places of the car logos on the discs' dealers' pages - the US,
 * Japanese and PAL dealers' 143, 140 and 338 logos, drawn 256 x 80 (the few
 * at another size, or a pixel or a few from one of these, are left out) -
 * as addon.txt's LogoPlace has them: the left and the top on the 640 x 448
 * screen (game/app/pc_car_addons.cpp draws an add-on's logo there, 256 x
 * 80).  (addon_cars.cpp's until PC 2026-12-08.) */
const NamedPlace kLogoPlaces[kLogoPlaceCount] = {
    {N_(L"Top left"), 20, 28},     {N_(L"Top center"), 197, 28}, {N_(L"Top right"), 364, 28},
    {N_(L"Middle left"), 36, 158}, {N_(L"Lower left"), 20, 224}, {N_(L"Lower center"), 197, 212},
    {N_(L"Lower right"), 340, 212}};

namespace {

constexpr const wchar_t *kSection = L"DealerPictures";

/* A disc's dealer picture: the model (the name of its model files, as the
 * game of a data set gives it), the car of the dealer's page (its label),
 * its style, its cars' colours (from 0), its logo's left, top, width and
 * height on the 640 x 448 screen, its background (-1: none of one colour - a
 * photograph: the rule's). */
struct Preset {
    const char *model;
    const char *label;
    int style, color1, color2;
    int x, y, w, h;
    int background;
};

/* Read off the discs' pictures (2026-12-08): the pages' logos and the
 * pictures' backgrounds as they are; the style of each picture by eye; the
 * colours its cars have measured against pictures drawn in each of the
 * model's colours, then checked by eye (some by the colours' names: the
 * background is colour 1's swatch at half its brightness on most).  A row a
 * model name of the US, PAL, Japanese and GT3 Concept data (the comment: in
 * which) - the game's own names for the cars of the dealers' pages, which
 * differ between them (GT3 Concept names most models otherwise, "daih0002"
 * for the retail discs' "da0032"); where GT3 Concept lists a model's colours
 * otherwise, the colours of the same swatch (else name, else the nearest:
 * the comment says which).  One model name is two cars (ho1093: the US and
 * PAL discs' s2000_typev_00, the Japanese s2000_e_99): a row each, the
 * version's own dealers' car picks it (known()). */
const Preset kPresets[] = {
    {"acra0001", "acura_cl_types_00", 7, 0, 1, 197, 28, 256, 80, 0x310909}, /* GT3 Concept */
    {"acra0002", "acura_integra_typer_00", 4, 1, 0, 197, 28, 256, 80, 0x4D490B}, /* GT3 Concept */
    {"acra0004", "acura_nsx_32l_97", 2, 0, 0, 36, 158, 256, 80, 0x3B040E}, /* GT3 Concept */
    {"acra0005", "acura_nsx_93", 1, 0, 0, 20, 224, 256, 80, 0x070707}, /* GT3 Concept */
    {"acra0016", "rsx_detroitver_01", 3, 0, 1, 197, 28, 256, 80, 0x0E122D}, /* GT3 Concept */
    {"alfa0003", "_156_25v6_00", 3, 9, 0, 364, 28, 256, 80, 0x000000}, /* GT3 Concept; colours: Black -> Blu Cosmo Metallizato */
    {"am0006", "v8_vantage_00", 4, 0, 1, 197, 28, 256, 80, 0x06120C}, /* US, PAL, JP */
    {"am0007", "db7_vantage_coupe_00", 6, 0, 0, 340, 212, 256, 80, 0x06120C}, /* US, PAL, JP */
    {"am0008", "vanquish_00", 1, 1, 1, 20, 224, 256, 80, 0x06120C}, /* US, PAL, JP */
    {"ar0006", "_156_25v6_00", 3, 3, 0, 364, 28, 256, 80, 0x000000}, /* US, PAL, JP */
    {"asmt0001", "vanquish_00", 1, 1, 1, 20, 224, 256, 80, 0x06120C}, /* GT3 Concept */
    {"asmt0002", "v8_vantage_00", 4, 0, 1, 197, 28, 256, 80, 0x06120C}, /* GT3 Concept */
    {"asmt0003", "db7_vantage_coupe_00", 6, 0, 0, 340, 212, 256, 80, 0x06120C}, /* GT3 Concept */
    {"au0005", "s4_00", 1, 0, 0, 20, 212, 256, 80, 0x131221}, /* US, PAL, JP */
    {"au0007", "tt_00", 0, 3, 0, 197, 28, 256, 80, 0x0C0C0C}, /* US, PAL, JP */
    {"audi0002", "tt_00", 0, 5, 0, 197, 28, 256, 80, 0x0C0C0C}, /* GT3 Concept; colours: Brilliant Black -> Olive Green Pearl Effect */
    {"audi0010", "s4_00", 1, 0, 0, 20, 212, 256, 80, 0x131221}, /* GT3 Concept */
    {"bm0006", "_328ci_00", 4, 2, 6, 197, 28, 256, 80, 0x383838}, /* US, PAL, JP */
    {"bmw_0015", "_328ci_00", 4, 2, 6, 197, 28, 256, 80, 0x383838}, /* GT3 Concept */
    {"chev0005", "camaro_z28_coupe_97", 3, 0, 3, 364, 28, 256, 80, 0x071C19}, /* GT3 Concept */
    {"chev0006", "corvette_gs_96", 1, 0, 0, 20, 224, 256, 80, 0x060E30}, /* GT3 Concept */
    {"chev0008", "corvette_cr5_00", 5, 0, 0, 197, 212, 256, 80, 0x000000}, /* GT3 Concept */
    {"chev0009", "camaro_ss_00", 4, 7, 0, 197, 28, 256, 80, 0x0A1019}, /* GT3 Concept */
    {"chev0010", "corvette_z06_00", 6, 0, 0, 340, 212, 256, 80, 0x53470A}, /* GT3 Concept */
    {"chry0003", "viper_gtsr_oreca_00", 1, 0, 0, 20, 224, 256, 80, 0x000000}, /* GT3 Concept */
    {"chry0004", "pt_cruiser_00", 0, 2, 5, 197, 28, 256, 80, 0x3C3C3C}, /* GT3 Concept */
    {"ci0008", "xsara_wrc_99", 0, 0, 0, 197, 28, 256, 80, 0x000000}, /* US, PAL, JP */
    {"citr0006", "xsara_wrc_99", 0, 0, 0, 197, 28, 256, 80, 0x000000}, /* GT3 Concept */
    {"cs0003", "pt_cruiser_00", 0, 8, 1, 197, 28, 256, 80, 0x3C3C3C}, /* US, PAL, JP */
    {"cs0004", "viper_gtsr_oreca_00", 1, 0, 0, 20, 224, 256, 80, 0x000000}, /* US, PAL, JP */
    {"cv0004", "camaro_z28_coupe_97", 3, 0, 1, 364, 28, 256, 80, 0x071C19}, /* US, PAL, JP */
    {"cv0013", "corvette_gs_96", 1, 0, 0, 20, 224, 256, 80, 0x060E30}, /* US, PAL, JP */
    {"cv0022", "corvette_z06_00", 6, 0, 0, 340, 212, 256, 80, 0x53470A}, /* US, PAL, JP */
    {"cv0023", "camaro_ss_00", 4, 1, 0, 197, 28, 256, 80, 0x0A1019}, /* US, PAL, JP */
    {"cv0024", "corvette_cr5_00", 5, 0, 0, 197, 212, 256, 80, 0x000000}, /* US, PAL, JP */
    {"da0025", "storia_x4_98", 1, 0, 0, 20, 224, 256, 80, 0x555454}, /* US, JP */
    {"da0032", "mira_tr_xx_avar_97", 0, 0, 1, 197, 28, 256, 80, 0x303030}, /* US, JP */
    {"da1025", "storia_x4_98", 1, 0, 0, 20, 224, 256, 80, 0x555454}, /* PAL */
    {"da1032", "mira_tr_xx_avar_97", 0, 0, 1, 197, 28, 256, 80, 0x303030}, /* PAL */
    {"daih0001", "copen_tmv_01", 6, 0, 0, 197, 28, 256, 80, -1}, /* GT3 Concept */
    {"daih0002", "mira_tr_xx_avar_97", 0, 0, 1, 197, 28, 256, 80, 0x303030}, /* GT3 Concept */
    {"daih0003", "storia_x4_98", 1, 0, 0, 20, 224, 256, 80, 0x555454}, /* GT3 Concept */
    {"do0014", "viper_gts_00", 7, 0, 1, 197, 28, 256, 80, 0x3C3C3C}, /* US, PAL, JP */
    {"do0020", "viper_gtsr_00", 3, 0, 0, 364, 28, 256, 80, 0x000000}, /* US, PAL, JP */
    {"do0021", "dodge_viper_gtsr_oreca_00", 1, 0, 0, 24, 137, 256, 80, 0x000000}, /* US, PAL, JP */
    {"dodg0002", "viper_gts_00", 7, 0, 1, 197, 28, 256, 80, 0x3C3C3C}, /* GT3 Concept */
    {"dodg0004", "dodge_viper_gtsr_oreca_00", 1, 0, 0, 24, 137, 256, 80, 0x000000}, /* GT3 Concept */
    {"dodg0005", "viper_gtsr_00", 3, 0, 0, 364, 28, 256, 80, 0x000000}, /* GT3 Concept */
    {"fdeu0001", "focus_wrc_99", 0, 0, 0, 197, 28, 256, 80, 0x000000}, /* GT3 Concept */
    {"fdeu0002", "escort_wrc_00", 5, 0, 0, 197, 212, 256, 80, 0x000000}, /* GT3 Concept */
    {"fi0008", "coupe_turboplus_00", 0, 0, 1, 197, 28, 256, 80, 0x3C3C3C}, /* US, PAL, JP */
    {"fiat0004", "coupe_turboplus_00", 0, 0, 1, 197, 28, 256, 80, 0x3C3C3C}, /* GT3 Concept */
    {"fo0002", "escort_wrc_00", 5, 0, 0, 197, 212, 256, 80, 0x000000}, /* US, PAL, JP */
    {"fo0007", "gt40_race_69", 1, 0, 0, 20, 224, 256, 80, 0x000000}, /* US, PAL, JP */
    {"fo0025", "focus_wrc_99", 0, 0, 0, 197, 28, 256, 80, 0x000000}, /* US, PAL, JP */
    {"fo0026", "mustang_svt_cobrar_00", 6, 0, 0, 340, 212, 256, 80, 0x2F0907}, /* US, PAL, JP */
    {"ford0007", "gt40_race_69", 1, 0, 0, 20, 224, 256, 80, 0x000000}, /* GT3 Concept */
    {"ford0008", "mustang_svt_cobrar_00", 6, 0, 0, 340, 212, 256, 80, 0x2F0907}, /* GT3 Concept; colours: Rio Red -> Performance Red, Rio Red -> Performance Red */
    {"gl0001", "vertigo_97", 7, 0, 0, 197, 28, 256, 80, 0x000000}, /* US, PAL, JP */
    {"glet0002", "vertigo_97", 7, 0, 0, 197, 28, 256, 80, 0x000000}, /* GT3 Concept */
    {"ha0010", "acura_nsx_32l_97", 2, 0, 0, 36, 158, 256, 80, 0x3B040E}, /* US, PAL, JP */
    {"ha0011", "acura_nsx_93", 1, 0, 0, 20, 224, 256, 80, 0x070707}, /* US, PAL, JP */
    {"ha0019", "acura_cl_types_00", 7, 0, 1, 197, 28, 256, 80, 0x310909}, /* US, PAL, JP */
    {"ha0020", "acura_integra_typer_00", 4, 1, 0, 197, 28, 256, 80, 0x4D490B}, /* US, PAL, JP */
    {"ho0022", "civic_sir2_93", 0, 1, 0, 197, 28, 256, 80, 0x5E5D5C}, /* US, PAL, JP */
    {"ho0030", "civic_r_98", 4, 1, 0, 197, 28, 256, 80, 0x4F4E4B}, /* US, PAL, JP */
    {"ho0040", "delsol_sir_95", 1, 0, 0, 20, 224, 256, 80, 0x2E0002}, /* US, PAL, JP */
    {"ho0050", "integra_r_98", 7, 0, 1, 197, 28, 256, 80, 0x4F4E4B}, /* US, PAL, JP */
    {"ho0062", "nsx_r_92", 5, 0, 0, 197, 212, 256, 80, 0x4F4E4B}, /* US, PAL, JP */
    {"ho0064", "nsx_s_zero_97", 6, 0, 0, 340, 212, 256, 80, 0x000000}, /* US, PAL, JP */
    {"ho0068", "castrol_nsx_00", 2, 0, 0, 36, 158, 256, 80, 0x000000}, /* US, PAL, JP */
    {"ho0086", "s2000_99", 5, 0, 0, 180, 207, 288, 90, 0x262626}, /* US, PAL, JP */
    {"ho0091", "accord_euror_00", 6, 0, 0, 340, 212, 256, 80, 0x2E0002}, /* US, PAL, JP */
    {"ho0093", "s2000_typev_00", 3, 4, 2, 364, 28, 256, 80, 0x646464}, /* JP */
    {"ho1086", "s2000_e_99", 5, 0, 0, 36, 158, 256, 80, 0x262626}, /* US, PAL */
    {"ho1093", "s2000_typev_00", 3, 4, 2, 364, 28, 256, 80, 0x646464}, /* US, PAL */
    {"ho1093", "s2000_e_99", 5, 0, 0, 36, 158, 256, 80, 0x262626}, /* JP */
    {"ho2086", "s2000_a_99", 5, 0, 0, 193, 196, 256, 80, 0x360600}, /* US, PAL */
    {"ho2093", "s2000_a_99", 5, 0, 0, 193, 196, 256, 80, 0x360600}, /* JP */
    {"hond0003", "delsol_sir_95", 1, 0, 0, 20, 224, 256, 80, 0x2E0002}, /* GT3 Concept */
    {"hond0004", "nsx_s_zero_97", 6, 0, 0, 340, 212, 256, 80, 0x000000}, /* GT3 Concept */
    {"hond0005", "nsx_r_proto_lm_01", 6, 0, 0, 340, 212, 256, 80, 0x430001}, /* GT3 Concept */
    {"hond0011", "beat_91", 2, 0, 0, 364, 28, 256, 80, 0x594300}, /* GT3 Concept */
    {"hond0017", "fit_w_ff_01", 1, 1, 1, 20, 224, 256, 80, 0x7D4D61}, /* GT3 Concept */
    {"hond0018", "civic_r_98", 4, 1, 0, 197, 28, 256, 80, 0x4F4E4B}, /* GT3 Concept */
    {"hond0019", "integra_r_98", 7, 0, 1, 197, 28, 256, 80, 0x4F4E4B}, /* GT3 Concept */
    {"hond0021", "odyssey_l_4wd_03", 2, 0, 0, 20, 28, 256, 80, 0x5F6375}, /* GT3 Concept */
    {"hond0024", "castrol_nsx_00", 2, 0, 0, 36, 158, 256, 80, 0x000000}, /* GT3 Concept */
    {"hond0025", "raybrig_nsx_00", 3, 0, 0, 364, 28, 256, 80, 0x150041}, /* GT3 Concept */
    {"hond0026", "arta_nsx_00", 1, 0, 0, 20, 224, 256, 80, 0x710300}, /* GT3 Concept */
    {"hond0027", "loctite_nsx_01", 0, 0, 0, 197, 28, 256, 80, 0x590000}, /* GT3 Concept */
    {"hond0028", "mobil_nsx_01", 5, 0, 0, 180, 207, 288, 90, 0x5D5959}, /* GT3 Concept */
    {"hond0029", "jazz_14_dsi_se_sp_01", 1, 2, 2, 340, 212, 256, 80, 0x3B4937}, /* GT3 Concept */
    {"hond0033", "civic_r_01", 5, 0, 0, 180, 207, 288, 90, 0x535151}, /* GT3 Concept */
    {"hond0034", "super_sports_tmv_01", 7, 0, 1, 197, 28, 256, 80, 0x4D4B49}, /* GT3 Concept */
    {"hond0035", "integra_r_lm_01", 5, 2, 2, 180, 207, 288, 90, 0x4F1F00}, /* GT3 Concept */
    {"hond0037", "nsx_r_92", 5, 0, 0, 197, 212, 256, 80, 0x4F4E4B}, /* GT3 Concept */
    {"hond0040", "accord_coupe_exv6_6_us_03", 1, 7, 7, 20, 224, 256, 80, 0x001300}, /* GT3 Concept */
    {"hond0046", "s2000_lm_race_00", 2, 2, 2, 20, 28, 256, 80, 0x191D45}, /* GT3 Concept */
    {"hond0047", "s2000_99", 5, 0, 0, 180, 207, 288, 90, 0x262626}, /* GT3 Concept */
    {"hond0048", "s2000_a_99", 5, 0, 0, 193, 196, 256, 80, 0x360600}, /* GT3 Concept */
    {"hond0049", "s2000_e_99", 5, 0, 0, 36, 158, 256, 80, 0x262626}, /* GT3 Concept */
    {"hond0050", "s2000_typev_00", 3, 4, 2, 364, 28, 256, 80, 0x646464}, /* GT3 Concept */
    {"hond0053", "s2000_01", 1, 9, 9, 20, 224, 256, 80, 0x2F3F00}, /* GT3 Concept */
    {"hond0056", "s2000_typev_01", 3, 3, 5, 364, 28, 256, 80, 0x2D1500}, /* GT3 Concept */
    {"hond0057", "s2000_eu_01", 1, 4, 4, 340, 212, 256, 80, 0x95811B}, /* GT3 Concept */
    {"hond0058", "s2000_us_01", 1, 5, 5, 20, 224, 256, 80, 0x313341}, /* GT3 Concept */
    {"hond0059", "accord_euro_r_02", 5, 0, 0, 180, 207, 288, 90, 0x0D1539}, /* GT3 Concept */
    {"hond0060", "nsx_r_01", 1, 0, 0, 20, 224, 256, 80, 0x4D4B49}, /* GT3 Concept */
    {"hond0061", "nsx_r_proto_lm_road_01", 3, 1, 2, 364, 28, 256, 80, 0x2B2B2B}, /* GT3 Concept */
    {"hond0064", "civic_r_eu_02", 5, 1, 1, 180, 207, 288, 90, 0x0F0F0F}, /* GT3 Concept */
    {"hond0072", "civic_sir2_93", 0, 1, 0, 197, 28, 256, 80, 0x5E5D5C}, /* GT3 Concept */
    {"hond0083", "accord_euror_00", 6, 0, 0, 340, 212, 256, 80, 0x2E0002}, /* GT3 Concept */
    {"hond0090", "integra_r_01", 3, 0, 3, 364, 28, 256, 80, 0x535151}, /* GT3 Concept */
    {"hond0091", "nsx_r_proto_lm_road_kh_01", 5, 0, 0, 180, 207, 288, 90, 0x23211F}, /* GT3 Concept */
    {"ja0003", "xj220_gt_road_00", 2, 0, 0, -24, 173, 288, 90, 0x2F2F2F}, /* US, PAL, JP */
    {"ja0007", "xkr_coupe_00", 1, 0, 0, 20, 224, 256, 80, 0x370706}, /* US, PAL, JP */
    {"jagu0004", "xj220_gt_road_00", 2, 0, 0, -24, 173, 288, 90, 0x2F2F2F}, /* GT3 Concept */
    {"jagu0005", "xkr_coupe_00", 1, 0, 0, 20, 224, 256, 80, 0x370706}, /* GT3 Concept */
    {"la0011", "delta_hf_integrale_wrc_00", 4, 0, 0, 197, 28, 256, 80, 0x000000}, /* US, PAL, JP */
    {"li0002", "storm_v12_race_00", 4, 0, 0, 197, 28, 256, 80, 0x000000}, /* US, PAL, JP */
    {"list0001", "storm_v12_race_00", 4, 0, 0, 197, 28, 256, 80, 0x000000}, /* GT3 Concept */
    {"lnca0002", "delta_hf_integrale_wrc_00", 4, 0, 0, 197, 28, 256, 80, 0x000000}, /* GT3 Concept */
    {"lo0009", "elise_190_00", 1, 0, 0, 20, 224, 256, 80, 0x420807}, /* US, PAL, JP */
    {"lo0011", "motersport_elise_00", 2, 0, 0, 36, 158, 256, 80, 0x0D1229}, /* US, PAL, JP */
    {"lo0017", "esprit_sport350_00", 7, 0, 0, 197, 28, 256, 80, 0x404040}, /* US, PAL, JP */
    {"lotu0003", "elise_190_00", 1, 0, 0, 20, 224, 256, 80, 0x420807}, /* GT3 Concept */
    {"lotu0005", "motersport_elise_00", 2, 0, 0, 36, 158, 256, 80, 0x0D1229}, /* GT3 Concept */
    {"lotu0006", "esprit_sport350_00", 7, 0, 0, 197, 28, 256, 80, 0x404040}, /* GT3 Concept; colours: - -> New Aluminium Metallic, - -> New Aluminium Metallic */
    {"lotu0012", "esprit_v8_se_00", 5, 0, 0, 197, 212, 256, 80, 0x101010}, /* GT3 Concept */
    {"lotu0016", "motersport_elise_99", 3, 0, 0, 197, 28, 256, 80, 0x000000}, /* GT3 Concept */
    {"lxus0002", "lexus_is_us_98", 4, 1, 0, 197, 28, 256, 80, 0x3F0000}, /* GT3 Concept */
    {"ma0030", "roadster_89", 5, 0, 0, 197, 212, 256, 80, 0x360004}, /* JP */
    {"ma0031", "roadster_93", 7, 0, 1, 197, 28, 256, 80, 0x5A5958}, /* JP */
    {"ma0043", "roadster_18rs_98", 3, 0, 1, 364, 28, 256, 80, 0x000000}, /* JP */
    {"ma0056", "rx7_a3_90", 5, 0, 0, 172, 205, 304, 95, 0x71706F}, /* US, PAL, JP */
    {"ma0066", "rx7_rs_98", 5, 0, 0, 197, 212, 256, 80, 0x151C4A}, /* US, PAL, JP */
    {"ma0093", "rx7_rz_00", 2, 0, 0, 36, 158, 256, 80, 0x4F4C4B}, /* US, PAL, JP */
    {"ma0094", "demio_glx_00", 0, 4, 1, 197, 28, 256, 80, 0x323238}, /* US, PAL, JP */
    {"ma0095", "_787b_91", 3, 0, 0, 364, 28, 256, 80, 0x000000}, /* US, PAL, JP */
    {"ma0096", "roadster_rs_00", 0, 0, 1, 197, 28, 256, 80, 0x244053}, /* JP */
    {"ma0100", "rx8_01", 0, 0, 1, 197, 28, 256, 80, 0x310A00}, /* US, PAL, JP */
    {"ma1030", "roadster_89", 5, 0, 0, 197, 212, 256, 80, 0x360004}, /* PAL */
    {"ma1031", "roadster_93", 7, 0, 1, 197, 28, 256, 80, 0x5A5958}, /* PAL */
    {"ma1043", "roadster_18rs_98", 3, 0, 1, 364, 28, 256, 80, 0x000000}, /* PAL */
    {"ma1096", "roadster_rs_00", 0, 0, 1, 197, 28, 256, 80, 0x244053}, /* PAL */
    {"ma2030", "roadster_89", 5, 0, 0, 197, 212, 256, 80, 0x360004}, /* US */
    {"ma2031", "roadster_93", 7, 0, 1, 197, 28, 256, 80, 0x5A5958}, /* US */
    {"ma2043", "roadster_18rs_98", 3, 0, 1, 364, 28, 256, 80, 0x000000}, /* US */
    {"ma2096", "roadster_rs_00", 0, 0, 1, 197, 28, 256, 80, 0x244053}, /* US */
    {"mazd0010", "roadster_89", 5, 0, 0, 197, 212, 256, 80, 0x360004}, /* GT3 Concept */
    {"mazd0013", "_787b_91", 3, 0, 0, 364, 28, 256, 80, 0x000000}, /* GT3 Concept */
    {"mazd0016", "roadster_rs_00", 0, 0, 1, 197, 28, 256, 80, 0x244053}, /* GT3 Concept */
    {"mazd0017", "rx7_a3_90", 5, 0, 0, 172, 205, 304, 95, 0x71706F}, /* GT3 Concept */
    {"mazd0022", "roadster_18rs_98", 3, 0, 1, 364, 28, 256, 80, 0x000000}, /* GT3 Concept */
    {"mazd0024", "rx7_rz_00", 2, 0, 0, 36, 158, 256, 80, 0x4F4C4B}, /* GT3 Concept */
    {"mazd0025", "rx7_rs_98", 5, 0, 0, 197, 212, 256, 80, 0x151C4A}, /* GT3 Concept */
    {"mazd0038", "rx8_01", 0, 0, 1, 197, 28, 256, 80, 0x310A00}, /* GT3 Concept */
    {"mazd0057", "demio_glx_00", 0, 4, 1, 197, 28, 256, 80, 0x323238}, /* GT3 Concept */
    {"mazd0094", "roadster_93", 7, 0, 1, 197, 28, 256, 80, 0x5A5958}, /* GT3 Concept */
    {"mb0007", "slk230_komp_00", 5, 0, 0, 197, 212, 256, 80, 0x484848}, /* US, PAL, JP */
    {"mb0010", "clk_race_00", 4, 0, 0, 197, 28, 256, 80, 0x000000}, /* US, PAL, JP */
    {"mb0011", "clk55_00", 7, 0, 3, 197, 28, 256, 80, 0x606060}, /* US, PAL, JP */
    {"mbnz0006", "clk_race_00", 4, 0, 0, 197, 28, 256, 80, 0x000000}, /* GT3 Concept */
    {"mbnz0008", "clk55_00", 7, 0, 3, 197, 28, 256, 80, 0x606060}, /* GT3 Concept */
    {"mbnz0011", "slk230_komp_00", 5, 0, 0, 197, 212, 256, 80, 0x484848}, /* GT3 Concept */
    {"mi0008", "fto_gpr_97", 7, 0, 1, 197, 28, 256, 80, 0x555555}, /* US, PAL, JP */
    {"mi0032", "gto_tt_95", 6, 0, 0, 340, 212, 256, 80, 0x3D0A0F}, /* JP */
    {"mi0033", "gto_tt_99", 1, 0, 0, 20, 224, 256, 80, 0x3D0A0F}, /* JP */
    {"mi0049", "lancer_evo4_96", 1, 0, 0, 20, 224, 256, 80, 0x555555}, /* US, PAL, JP */
    {"mi0050", "lancer_evo5_gsr_98", 3, 0, 1, 364, 28, 256, 80, 0x000000}, /* US, PAL, JP */
    {"mi0052", "lancer_evo6_gsr_99", 6, 0, 0, 340, 212, 256, 80, 0x141334}, /* US, PAL, JP */
    {"mi0053", "lancer_evo6_rs_99", 6, 0, 0, 340, 212, 256, 80, 0x555555}, /* US, PAL, JP */
    {"mi0063", "evo6_wrc_99", 4, 0, 0, 197, 28, 256, 80, 0x000000}, /* US, PAL, JP */
    {"mi0089", "lancer_evo6_tommi_gsr_00", 7, 0, 1, 197, 28, 256, 80, 0x3D0A0F}, /* US, PAL, JP */
    {"mi0092", "lancer_evo6_tommi_gsr_opt_00", 5, 0, 0, 197, 212, 256, 80, 0x3D0A0F}, /* US, PAL, JP */
    {"mi0093", "lancer_evo7_gsr_01", 1, 0, 0, 20, 224, 256, 80, 0x04081D}, /* US, PAL, JP */
    {"mi0094", "lancer_wrc_proto_01", 3, 0, 0, 364, 28, 256, 80, 0x000000}, /* US, PAL, JP */
    {"mi0095", "lancer_evo7_rs_01", 2, 0, 0, 36, 158, 256, 80, 0x555555}, /* US, PAL, JP */
    {"mi1032", "gto_tt_95", 6, 0, 0, 340, 212, 256, 80, 0x3D0A0F}, /* US, PAL */
    {"mi1033", "gto_tt_99", 1, 0, 0, 20, 224, 256, 80, 0x3D0A0F}, /* US, PAL */
    {"mits0002", "lancer_evo7_gsr_01", 1, 0, 0, 20, 224, 256, 80, 0x04081D}, /* GT3 Concept */
    {"mits0003", "gto_tt_95", 6, 0, 0, 340, 212, 256, 80, 0x3D0A0F}, /* GT3 Concept */
    {"mits0004", "fto_gpr_97", 7, 0, 1, 197, 28, 256, 80, 0x555555}, /* GT3 Concept */
    {"mits0009", "lancer_evo5_gsr_98", 3, 0, 1, 364, 28, 256, 80, 0x000000}, /* GT3 Concept */
    {"mits0017", "lancer_evo4_96", 1, 0, 0, 20, 224, 256, 80, 0x555555}, /* GT3 Concept */
    {"mits0019", "lancer_evo6_gsr_99", 6, 0, 0, 340, 212, 256, 80, 0x141334}, /* GT3 Concept */
    {"mits0024", "lancer_evo7_rs_01", 2, 0, 0, 36, 158, 256, 80, 0x555555}, /* GT3 Concept */
    {"mits0025", "lancer_evo6_rs_99", 6, 0, 0, 340, 212, 256, 80, 0x555555}, /* GT3 Concept */
    {"mits0026", "evo6_wrc_99", 4, 0, 0, 197, 28, 256, 80, 0x000000}, /* GT3 Concept */
    {"mits0027", "lancer_evo6_tommi_gsr_00", 7, 0, 1, 197, 28, 256, 80, 0x3D0A0F}, /* GT3 Concept */
    {"mits0052", "gto_tt_99", 1, 0, 0, 20, 224, 256, 80, 0x3D0A0F}, /* GT3 Concept */
    {"mits0059", "lancer_evo6_tommi_gsr_opt_00", 5, 0, 0, 197, 212, 256, 80, 0x3D0A0F}, /* GT3 Concept */
    {"mits0072", "lancer_wrc_proto_01", 3, 0, 0, 364, 28, 256, 80, 0x000000}, /* GT3 Concept */
    {"ni0026", "z_s_2seat_tt_98", 1, 0, 0, 20, 224, 256, 80, 0x3D3D3D}, /* JP */
    {"ni0027", "z_r_2by2_tt_98", 3, 0, 1, 364, 28, 256, 80, 0x3D3D3D}, /* JP */
    {"ni0062", "r390_race_98", 3, 0, 0, 364, 28, 256, 80, 0x000000}, /* US, PAL, JP */
    {"ni0065", "s13_ks_88", 1, 0, 0, 20, 224, 256, 80, 0x27322A}, /* US, PAL, JP */
    {"ni0066", "s13_ks_91", 5, 0, 0, 197, 212, 256, 80, 0x36372A}, /* US, PAL, JP */
    {"ni0074", "s14_ks_aero_96", 3, 0, 1, 364, 28, 256, 80, 0x5C5C5C}, /* JP */
    {"ni0087", "s15_specr_aero_99", 6, 0, 0, 340, 212, 256, 80, 0x090725}, /* US, PAL, JP */
    {"ni0105", "r32_gtr_v2_00", 3, 0, 0, 364, 28, 256, 80, 0x191818}, /* US, PAL, JP */
    {"ni0108", "r32_gtst_m_91", 4, 1, 0, 197, 28, 256, 80, 0x310000}, /* US, PAL, JP */
    {"ni0122", "r33_gtr_v_97", 5, 0, 0, 197, 212, 256, 80, 0x6B6B6B}, /* US, PAL, JP */
    {"ni0137", "r34_gtr_v_99", 3, 0, 0, 364, 28, 256, 80, 0x040426}, /* US, PAL, JP */
    {"ni0141", "penzoil_gtr_99", 7, 0, 0, 197, 28, 256, 80, 0x000000}, /* US, PAL, JP */
    {"ni0158", "silvia_varietta_00", 2, 0, 0, 36, 158, 256, 80, 0x090725}, /* US, PAL, JP */
    {"ni0159", "_180sx_x_96", 5, 0, 0, 197, 212, 256, 80, 0x6B6B6B}, /* JP */
    {"ni0160", "r34_gtr_v2_00", 1, 3, 3, 20, 224, 256, 80, 0x5C5B5A}, /* US, PAL, JP */
    {"ni0163", "z_detroitver_01", 4, 0, 0, 176, 23, 288, 90, 0x000000}, /* US, PAL, JP */
    {"ni1026", "z_s_2seat_tt_98", 1, 0, 0, 20, 224, 256, 80, 0x3D3D3D}, /* US, PAL */
    {"ni1027", "z_r_2by2_tt_98", 3, 0, 1, 364, 28, 256, 80, 0x3D3D3D}, /* US, PAL */
    {"ni1074", "s14_ks_aero_96", 3, 0, 1, 364, 28, 256, 80, 0x5C5C5C}, /* PAL */
    {"ni1159", "_180sx_x_96", 5, 0, 0, 197, 212, 256, 80, 0x6B6B6B}, /* PAL */
    {"ni2074", "s14_ks_aero_96", 3, 0, 1, 364, 28, 256, 80, 0x5C5C5C}, /* US */
    {"ni2159", "_180sx_x_96", 5, 0, 0, 197, 212, 256, 80, 0x6B6B6B}, /* US */
    {"nism0006", "nismo_gtr_lm_00", 2, 0, 0, 36, 158, 256, 80, 0x000000}, /* GT3 Concept */
    {"niss0002", "_180sx_x_96", 5, 0, 0, 197, 212, 256, 80, 0x6B6B6B}, /* GT3 Concept */
    {"niss0005", "s13_ks_88", 1, 0, 0, 20, 224, 256, 80, 0x27322A}, /* GT3 Concept */
    {"niss0006", "s14_ks_aero_96", 3, 0, 1, 364, 28, 256, 80, 0x5C5C5C}, /* GT3 Concept */
    {"niss0007", "r32_gtr_v2_00", 3, 0, 0, 364, 28, 256, 80, 0x191818}, /* GT3 Concept */
    {"niss0017", "r390_race_98", 3, 0, 0, 364, 28, 256, 80, 0x000000}, /* GT3 Concept */
    {"niss0030", "_200sx_silvia_eu_96", 3, 0, 1, 197, 28, 256, 80, 0x5C5C5C}, /* GT3 Concept */
    {"niss0037", "s13_ks_91", 5, 0, 0, 197, 212, 256, 80, 0x36372A}, /* GT3 Concept */
    {"niss0038", "r32_gtst_m_91", 4, 1, 0, 197, 28, 256, 80, 0x310000}, /* GT3 Concept; colours: Red Pearl Metallic -> Red Pearl */
    {"niss0046", "r34_gtr_v_99", 3, 0, 0, 364, 28, 256, 80, 0x040426}, /* GT3 Concept */
    {"niss0051", "r34_gtr_v2_00", 1, 3, 3, 20, 224, 256, 80, 0x5C5B5A}, /* GT3 Concept */
    {"niss0056", "s15_specr_aero_99", 6, 0, 0, 340, 212, 256, 80, 0x090725}, /* GT3 Concept */
    {"niss0058", "silvia_varietta_00", 2, 0, 0, 36, 158, 256, 80, 0x090725}, /* GT3 Concept */
    {"niss0076", "r33_gtr_v_97", 5, 0, 0, 197, 212, 256, 80, 0x6B6B6B}, /* GT3 Concept */
    {"niss0096", "z_s_2seat_tt_98", 1, 0, 0, 20, 224, 256, 80, 0x3D3D3D}, /* GT3 Concept */
    {"niss0097", "z_r_2by2_tt_98", 3, 0, 1, 364, 28, 256, 80, 0x3D3D3D}, /* GT3 Concept */
    {"niss0110", "penzoil_gtr_99", 7, 0, 0, 197, 28, 256, 80, 0x000000}, /* GT3 Concept */
    {"niss0115", "z_detroitver_01", 4, 0, 0, 176, 23, 288, 90, 0x000000}, /* GT3 Concept */
    {"nm0007", "nismo_gtr_lm_00", 2, 0, 0, 36, 158, 256, 80, 0x000000}, /* US, PAL, JP */
    {"op0003", "opel_calibra_race_95", 3, 0, 0, 364, 28, 256, 80, 0x000000}, /* US, PAL, JP */
    {"op0010", "opel_speedster_00", 1, 6, 6, 20, 224, 256, 80, 0x3F1D02}, /* US, PAL, JP */
    {"op0011", "opel_astra_race_00", 2, 0, 0, 36, 158, 256, 80, 0x000000}, /* US, PAL, JP */
    {"opel0002", "opel_astra_race_00", 2, 0, 0, 36, 158, 256, 80, 0x000000}, /* GT3 Concept */
    {"opel0003", "opel_calibra_race_95", 3, 0, 0, 364, 28, 256, 80, 0x000000}, /* GT3 Concept */
    {"opel0006", "opel_speedster_00", 1, 6, 6, 20, 224, 256, 80, 0x3F1D02}, /* GT3 Concept */
    {"pa0001", "panoz_esperante_race_98", 4, 0, 0, 176, 23, 288, 90, 0x000000}, /* US, PAL, JP */
    {"pe0005", "_206_s16_00", 1, 0, 0, 20, 224, 256, 80, 0x2C160D}, /* US, PAL, JP */
    {"pe0007", "_206_wrc_99", 3, 0, 0, 364, 28, 256, 80, 0x000000}, /* PAL, JP */
    {"pe2007", "_206_wrc_99", 3, 0, 0, 364, 28, 256, 80, 0x000000}, /* US */
    {"peug0002", "_206_wrc_99", 3, 0, 0, 364, 28, 256, 80, 0x000000}, /* GT3 Concept */
    {"peug0010", "_206_s16_00", 1, 0, 0, 20, 224, 256, 80, 0x2C160D}, /* GT3 Concept */
    {"pg0001", "zonda_c12_00", 3, 0, 0, 364, 28, 256, 80, 0x404040}, /* US, PAL, JP */
    {"pg0002", "zonda_c12s_00", 2, 0, 0, 36, 158, 256, 80, 0x404040}, /* US, PAL, JP */
    {"pgni0003", "zonda_c12_00", 3, 0, 0, 364, 28, 256, 80, 0x404040}, /* GT3 Concept */
    {"pgni0004", "zonda_c12s_00", 2, 0, 0, 36, 158, 256, 80, 0x404040}, /* GT3 Concept */
    {"pnoz0001", "panoz_esperante_race_98", 4, 0, 0, 176, 23, 288, 90, 0x000000}, /* GT3 Concept */
    {"re0011", "clio_sport_v6_00", 0, 0, 1, 197, 28, 256, 80, 0x343434}, /* US, PAL, JP */
    {"re0012", "clio_sport_race_00", 3, 0, 1, 364, 28, 256, 80, 0x000000}, /* US, PAL, JP */
    {"re__0005", "clio_sport_race_00", 3, 0, 1, 364, 28, 256, 80, 0x000000}, /* GT3 Concept */
    {"re__0006", "clio_sport_v6_00", 0, 0, 0, 197, 28, 256, 80, 0x343434}, /* GT3 Concept; colours: Iceberg Silver -> Gris Iceberg, Illiad Blue -> Gris Iceberg */
    {"ru0003", "ctr2_00", 4, 2, 0, 197, 28, 256, 80, 0x5C532B}, /* US, PAL, JP */
    {"ru0008", "_3400s_00", 6, 0, 0, 340, 212, 256, 80, 0x2B0513}, /* US, PAL, JP */
    {"ru0010", "r_gt_00", 2, 0, 0, 36, 158, 256, 80, 0x242424}, /* US, PAL, JP */
    {"ruf_0002", "ctr2_00", 4, 2, 0, 197, 28, 256, 80, 0x5C532B}, /* GT3 Concept */
    {"ruf_0003", "r_gt_00", 2, 0, 0, 36, 158, 256, 80, 0x242424}, /* GT3 Concept */
    {"ruf_0004", "_3400s_00", 6, 0, 0, 340, 212, 256, 80, 0x2B0513}, /* GT3 Concept */
    {"sb0007", "impreza_22b_98", 6, 0, 0, 340, 212, 256, 80, 0x000000}, /* US, PAL, JP */
    {"sb0021", "impreza_wrx_99", 3, 0, 1, 364, 28, 256, 80, 0x000000}, /* US, PAL, JP */
    {"sb0030", "impreza_wg_wrx_99", 0, 1, 0, 197, 28, 256, 80, 0x646464}, /* US, PAL, JP */
    {"sb0039", "impreza_wrc_99", 5, 0, 0, 197, 212, 256, 80, 0x000000}, /* US, PAL, JP */
    {"sb0074", "legacy_gtb_96", 4, 1, 1, 197, 28, 256, 80, 0x646464}, /* US, PAL, JP */
    {"sb0081", "legacy_b4_rsk_98", 1, 0, 0, 20, 224, 256, 80, 0x070518}, /* US, PAL, JP */
    {"sb0094", "legacy_b4_blitzen_00", 7, 0, 1, 176, 23, 288, 90, 0x460601}, /* US, PAL, JP */
    {"sb0095", "impreza_wrx_00", 1, 0, 0, 21, 224, 256, 80, 0x3C3C3C}, /* US, PAL, JP */
    {"sb0096", "impreza_wg_wrx_00", 2, 0, 0, 36, 158, 256, 80, 0x3C3C3C}, /* US, PAL, JP */
    {"sb0097", "impreza_wrc_prot_01", 4, 0, 0, 197, 28, 256, 80, 0x000000}, /* US, PAL, JP */
    {"sh0001", "cobra_67", 5, 0, 0, 197, 212, 256, 80, 0x0C0F1E}, /* US, PAL, JP */
    {"slby0004", "cobra_67", 5, 0, 0, 197, 212, 256, 80, 0x0C0F1E}, /* GT3 Concept */
    {"subr0005", "impreza_wrx_99", 3, 0, 1, 364, 28, 256, 80, 0x000000}, /* GT3 Concept */
    {"subr0006", "impreza_wrc_99", 5, 0, 0, 197, 212, 256, 80, 0x000000}, /* GT3 Concept */
    {"subr0012", "legacy_gtb_96", 4, 1, 1, 197, 28, 256, 80, 0x646464}, /* GT3 Concept */
    {"subr0013", "legacy_b4_blitzen_00", 7, 0, 1, 176, 23, 288, 90, 0x460601}, /* GT3 Concept */
    {"subr0014", "legacy_b4_rsk_98", 1, 0, 0, 20, 224, 256, 80, 0x070518}, /* GT3 Concept */
    {"subr0017", "impreza_wg_wrx_99", 0, 1, 0, 197, 28, 256, 80, 0x646464}, /* GT3 Concept */
    {"subr0019", "impreza_22b_98", 6, 0, 0, 340, 212, 256, 80, 0x000000}, /* GT3 Concept */
    {"subr0020", "impreza_wrx_00", 1, 0, 0, 21, 224, 256, 80, 0x3C3C3C}, /* GT3 Concept */
    {"subr0021", "impreza_wg_wrx_00", 2, 0, 0, 36, 158, 256, 80, 0x3C3C3C}, /* GT3 Concept */
    {"subr0028", "impreza_wrc_prot_01", 4, 0, 0, 197, 28, 256, 80, 0x000000}, /* GT3 Concept */
    {"suzk0002", "altoworks_sport_ltd_97", 0, 0, 1, 197, 28, 256, 80, 0x606060}, /* GT3 Concept */
    {"suzk0005", "escudo_pikespeak_00", 2, 0, 0, 36, 158, 256, 80, 0x000000}, /* GT3 Concept */
    {"sz0004", "altoworks_sport_ltd_97", 0, 0, 1, 197, 28, 256, 80, 0x606060}, /* US, PAL, JP */
    {"sz0013", "escudo_pikespeak_00", 2, 0, 0, 36, 158, 256, 80, 0x000000}, /* US, PAL, JP */
    {"tf0001", "falcon_xr8_race_00", 3, 0, 0, 364, 28, 256, 80, 0x000000}, /* US, PAL, JP */
    {"tk0006", "zz2_00", 4, 1, 0, 197, 28, 256, 80, 0x34070D}, /* US, PAL, JP */
    {"tk0008", "zzs_00", 1, 0, 0, 20, 224, 256, 80, 0x3C3C3C}, /* US, PAL, JP */
    {"tkfd0001", "falcon_xr8_race_00", 3, 0, 0, 364, 28, 256, 80, 0x000000}, /* GT3 Concept */
    {"tkir0001", "zzs_00", 1, 0, 0, 20, 224, 256, 80, 0x3C3C3C}, /* GT3 Concept */
    {"tkir0002", "zz2_00", 4, 1, 0, 197, 28, 256, 80, 0x34070D}, /* GT3 Concept */
    {"tl0003", "altezza_as200_98", 4, 1, 0, 197, 28, 256, 80, 0x3F0000}, /* US */
    {"toyt0003", "celica_gt_four_95", 6, 0, 0, 340, 212, 256, 80, 0x5C5B5A}, /* GT3 Concept */
    {"toyt0004", "celica_ss2_97", 6, 3, 3, 340, 212, 256, 80, 0x34040C}, /* GT3 Concept */
    {"toyt0005", "trueno_gt_apex_85", 4, 1, 0, 176, 23, 288, 90, 0x4A4948}, /* GT3 Concept */
    {"toyt0006", "supra_rz_97", 3, 0, 2, 364, 28, 256, 80, 0x373737}, /* GT3 Concept */
    {"toyt0018", "gt_one_race_99", 3, 0, 0, 364, 28, 256, 80, 0x000000}, /* GT3 Concept */
    {"toyt0023", "celica_wrc_00", 4, 0, 0, 197, 28, 256, 80, 0x000000}, /* GT3 Concept */
    {"toyt0025", "vitz_rs15_00", 3, 0, 1, 364, 28, 256, 80, 0x181A2B}, /* GT3 Concept */
    {"toyt0026", "mr2_gts_98", 7, 0, 1, 197, 28, 256, 80, 0x3E0209}, /* GT3 Concept */
    {"toyt0031", "mrs_sedition_99", 2, 0, 0, 36, 158, 256, 80, 0x01003E}, /* GT3 Concept */
    {"toyt0032", "castrol_supra_00", 5, 0, 0, 197, 212, 256, 80, 0x000000}, /* GT3 Concept */
    {"toyt0036", "corolla_wrc_99", 0, 0, 0, 197, 28, 256, 80, 0x000000}, /* GT3 Concept */
    {"toyt0039", "vitz_euro_00", 0, 0, 1, 197, 28, 256, 80, 0x080808}, /* GT3 Concept */
    {"toyt0055", "supra_szr_97", 2, 6, 6, 36, 158, 256, 80, 0x5C5701}, /* GT3 Concept */
    {"toyt0059", "altezza_as200_98", 4, 1, 0, 197, 28, 256, 80, 0x3F0000}, /* GT3 Concept */
    {"toyt0061", "altezza_rs200_98", 1, 1, 1, 20, 224, 256, 80, 0x5C5B5A}, /* GT3 Concept */
    {"toyt0065", "celica_ss2_99", 2, 0, 0, 36, 158, 256, 80, 0x2B0404}, /* GT3 Concept */
    {"toyt0069", "mr2_glimited_98", 0, 0, 1, 197, 28, 256, 80, 0x3E0209}, /* GT3 Concept */
    {"tv0011", "griffith_500_00", 4, 0, 3, 197, 28, 256, 80, 0x433704}, /* US, PAL, JP */
    {"tv0015", "cerbera_speed12_00", 6, 0, 0, 340, 212, 256, 80, 0x000000}, /* US, PAL, JP */
    {"tv0017", "tuscan_speed6_00", 1, 0, 0, 20, 224, 256, 80, 0x1C0820}, /* US, PAL, JP */
    {"tvr_0002", "tuscan_speed6_00", 1, 0, 0, 20, 224, 256, 80, 0x1C0820}, /* GT3 Concept */
    {"tvr_0003", "griffith_500_00", 4, 0, 3, 197, 28, 256, 80, 0x433704}, /* GT3 Concept */
    {"tvr_0005", "cerbera_speed12_00", 6, 5, 5, 340, 212, 256, 80, 0x000000}, /* GT3 Concept */
    {"ty0004", "altezza_as200_98", 4, 1, 0, 197, 28, 256, 80, 0x3F0000}, /* PAL, JP */
    {"ty0005", "altezza_rs200_98", 1, 1, 1, 20, 224, 256, 80, 0x5C5B5A}, /* US, PAL, JP */
    {"ty0028", "celica_gt_four_95", 6, 0, 0, 340, 212, 256, 80, 0x5C5B5A}, /* US, PAL, JP */
    {"ty0032", "celica_wrc_00", 4, 0, 0, 197, 28, 256, 80, 0x000000}, /* US, PAL, JP */
    {"ty0037", "celica_ss2_99", 2, 0, 0, 36, 158, 256, 80, 0x2B0404}, /* US, PAL, JP */
    {"ty0056", "gt_one_race_99", 3, 0, 0, 364, 28, 256, 80, 0x000000}, /* PAL, JP */
    {"ty0076", "mr2_glimited_98", 0, 0, 1, 197, 28, 256, 80, 0x3E0209}, /* US, PAL, JP */
    {"ty0078", "mr2_gts_98", 7, 0, 1, 197, 28, 256, 80, 0x3E0209}, /* US, PAL, JP */
    {"ty0084", "mrs_sedition_99", 2, 0, 0, 36, 158, 256, 80, 0x01003E}, /* US, JP */
    {"ty0110", "supra_rz_97", 3, 0, 2, 364, 28, 256, 80, 0x373737}, /* US, PAL, JP */
    {"ty0113", "supra_szr_97", 2, 6, 6, 36, 158, 256, 80, 0x5C5701}, /* US, PAL, JP */
    {"ty0114", "castrol_supra_00", 5, 0, 0, 197, 212, 256, 80, 0x000000}, /* US, PAL, JP */
    {"ty0125", "trueno_gt_apex_85", 4, 1, 0, 176, 23, 288, 90, 0x4A4948}, /* US, PAL, JP */
    {"ty0136", "corolla_wrc_99", 0, 0, 0, 197, 28, 256, 80, 0x000000}, /* US, PAL, JP */
    {"ty0137", "vitz_rs15_00", 3, 0, 1, 364, 28, 256, 80, 0x181A2B}, /* US, JP */
    {"ty0138", "vitz_euro_00", 0, 0, 1, 197, 28, 256, 80, 0x080808}, /* US, JP */
    {"ty0142", "celica_ss2_97", 6, 3, 3, 340, 212, 256, 80, 0x34040C}, /* US, PAL, JP */
    {"ty1084", "mrs_sedition_99", 2, 0, 0, 36, 158, 256, 80, 0x01003E}, /* PAL */
    {"ty1137", "vitz_rs15_00", 3, 0, 1, 364, 28, 256, 80, 0x181A2B}, /* PAL */
    {"ty1138", "vitz_euro_00", 0, 0, 1, 197, 28, 256, 80, 0x080808}, /* PAL */
    {"ty2056", "gt_one_race_99", 3, 0, 0, 364, 28, 256, 80, 0x000000}, /* US */
    {"va0003", "vauxhall_calibra_race_95", 3, 0, 0, 307, 12, 320, 100, 0x000000}, /* US, PAL, JP */
    {"va0011", "vauxhall_astra_race_00", 2, 0, 0, 307, 12, 320, 100, 0x000000}, /* US, PAL, JP */
    {"va0012", "vauxhall_vx220_00", 1, 0, 0, 307, 12, 320, 100, 0x26000F}, /* US, PAL, JP */
    {"vw0020", "beetle_20_00", 0, 0, 1, 197, 28, 256, 80, 0x3A492B}, /* US, PAL, JP */
    {"vw0024", "beetle_cup_00", 0, 0, 1, 197, 28, 256, 80, 0x150930}, /* US, PAL, JP */
    {"vw0025", "beetle_rsi_00", 0, 0, 0, 197, 28, 256, 80, 0x000000}, /* US, PAL, JP */
    {"vw0026", "lupo_cup_00", 0, 0, 1, 197, 28, 256, 80, 0x000000}, /* US, PAL, JP */
    {"vw__0005", "beetle_cup_00", 0, 0, 1, 197, 28, 256, 80, 0x150930}, /* GT3 Concept */
    {"vw__0006", "lupo_cup_00", 0, 0, 1, 197, 28, 256, 80, 0x000000}, /* GT3 Concept */
    {"vw__0011", "beetle_20_00", 0, 0, 1, 197, 28, 256, 80, 0x3A492B}, /* GT3 Concept */
    {"vw__0012", "beetle_rsi_00", 0, 0, 0, 197, 28, 256, 80, 0x000000}, /* GT3 Concept; colours: - -> Silver Arrow Metallic, - -> Silver Arrow Metallic */
    {"vxhl0001", "vauxhall_astra_race_00", 2, 0, 0, 307, 12, 320, 100, 0x000000}, /* GT3 Concept */
    {"vxhl0002", "vauxhall_calibra_race_95", 3, 0, 0, 307, 12, 320, 100, 0x000000}, /* GT3 Concept */
    {"vxhl0005", "vauxhall_vx220_00", 1, 0, 0, 307, 12, 320, 100, 0x26000F}, /* GT3 Concept */
};
constexpr int kPresetCount = (int)(sizeof(kPresets) / sizeof(kPresets[0]));

/* The styles with the logo places the discs have them with (each pair as
 * often as the discs have it). */
struct Pair {
    int style;
    Place place;
    int count;
};

bool same_place(const Place &a, const Place &b) { return a.x == b.x && a.y == b.y && a.w == b.w && a.h == b.h; }

/* (a disc's picture once: the rows of its label after the first are the
 * same picture under another data set's model name) */
bool first_of_label(const Preset &p)
{
    for (const Preset &q : kPresets) {
        if (&q == &p)
            return true;
        if (strcmp(q.label, p.label) == 0)
            return false;
    }
    return true;
}

const std::vector<Pair> &pairs()
{
    static const std::vector<Pair> list = [] {
        std::vector<Pair> v;
        for (const Preset &p : kPresets) {
            if (!first_of_label(p))
                continue;
            const Place at = {p.x, p.y, p.w, p.h};
            auto it = std::find_if(v.begin(), v.end(),
                                   [&](const Pair &q) { return q.style == p.style && same_place(q.place, at); });
            if (it != v.end())
                it->count++;
            else
                v.push_back({p.style, at, 1});
        }
        return v;
    }();
    return list;
}

/* (FNV-1a: the same model, the same pick) */
uint32_t hash_of(const std::string &s)
{
    uint32_t h = 2166136261u;
    for (unsigned char c : s)
        h = (h ^ c) * 16777619u;
    return h;
}

const char *wheel_word(int w)
{
    return w == -1 ? "right" : w == 0 ? "straight" : w == 1 ? "left" : "style";
}

int wheel_of(const char *word)
{
    if (_stricmp(word, "right") == 0)
        return -1;
    if (_stricmp(word, "straight") == 0)
        return 0;
    if (_stricmp(word, "left") == 0)
        return 1;
    return 2;
}

/* The settings as the ini and the .txt say them: "style 7, colors 1 2,
 * wheels style style, logo 197 28 256 80, background 4F4E4B" (the colours
 * from 1, as the tab shows them; background "rule": by the rule).  (PC
 * 2026-12-09, ROADMAP 146: ", views ..." after them when the picture style
 * window set the cars' figures - Settings::views.) */
std::string settings_text(const Settings &s)
{
    char t[200];
    char bg[16];
    if (s.byRule)
        snprintf(bg, sizeof(bg), "rule");
    else
        snprintf(bg, sizeof(bg), "%02X%02X%02X", (unsigned)GetRValue(s.background), (unsigned)GetGValue(s.background),
                 (unsigned)GetBValue(s.background));
    snprintf(t, sizeof(t), "style %d, colors %d %d, wheels %s %s, logo %d %d %d %d, background %s", s.style,
             s.color1 + 1, s.color2 + 1, wheel_word(s.wheels[0]), wheel_word(s.wheels[1]), s.logo.x, s.logo.y, s.logo.w,
             s.logo.h, bg);
    std::string out = t;
    for (size_t i = 0; i < s.views.size() && i < 2; i++) {
        out += i == 0 ? ", views" : " /";
        for (int k = 0; k < picture_maker::kFigures; k++) {
            snprintf(t, sizeof(t), " %.6g", s.views[i].figure[k] + 0.0);   /* (+ 0.0: no "-0") */
            out += t;
        }
        snprintf(t, sizeof(t), " %d %.6g", s.views[i].second ? 1 : 0, s.views[i].turn + 0.0);
        out += t;
    }
    return out;
}

/* PC (2026-12-09, ROADMAP 146): "views" - a view's figures, its car and its
 * turn, a "/" between two; false: not that. */
bool parse_views(const std::string &text, std::vector<picture_maker::View> *out)
{
    std::vector<picture_maker::View> views;
    size_t at = 0;
    while (at <= text.size() && views.size() < 2) {
        size_t end = text.find('/', at);
        if (end == std::string::npos)
            end = text.size();
        const std::string one = text.substr(at, end - at);
        at = end + 1;
        double n[picture_maker::kFigures + 2] = {};
        int got = 0;
        const char *p = one.c_str();
        while (got < picture_maker::kFigures + 2) {
            char *e = nullptr;
            const double d = strtod(p, &e);
            if (e == p)
                break;
            n[got++] = d;
            p = e;
        }
        while (*p == ' ' || *p == '\t')
            p++;
        if (got < picture_maker::kFigures + 1 || *p != 0)
            return false;                   /* (the figures and the car at least; nothing else) */
        picture_maker::View v;
        for (int k = 0; k < picture_maker::kFigures; k++)
            v.figure[k] = n[k];
        v.second = n[picture_maker::kFigures] != 0.0;
        v.turn = got > picture_maker::kFigures + 1 ? n[picture_maker::kFigures + 1] : 0.0;
        views.push_back(v);
    }
    if (views.empty() || at <= text.size())
        return false;
    *out = views;
    return true;
}

bool parse_settings(const std::string &text, Settings *out)
{
    Settings s;
    bool style = false;
    size_t at = 0;
    while (at <= text.size()) {
        size_t end = text.find(',', at);
        if (end == std::string::npos)
            end = text.size();
        const std::string part = text.substr(at, end - at);
        at = end + 1;
        char key[32] = "", a[32] = "", b[32] = "";
        int v[4] = {0, 0, 0, 0};
        if (sscanf(part.c_str(), " %31s", key) != 1)
            continue;
        if (_stricmp(key, "style") == 0 && sscanf(part.c_str(), " %*s %d", &v[0]) == 1 && v[0] >= 0 && v[0] < 8) {
            s.style = v[0];
            style = true;
        } else if (_stricmp(key, "colors") == 0 && sscanf(part.c_str(), " %*s %d %d", &v[0], &v[1]) == 2 && v[0] >= 1 &&
                   v[1] >= 1) {
            s.color1 = v[0] - 1;
            s.color2 = v[1] - 1;
        } else if (_stricmp(key, "wheels") == 0 && sscanf(part.c_str(), " %*s %31s %31s", a, b) == 2) {
            s.wheels[0] = wheel_of(a);
            s.wheels[1] = wheel_of(b);
        } else if (_stricmp(key, "logo") == 0 &&
                   sscanf(part.c_str(), " %*s %d %d %d %d", &v[0], &v[1], &v[2], &v[3]) == 4 && v[2] > 0 && v[3] > 0 &&
                   v[0] > -640 && v[0] < 640 && v[1] > -448 && v[1] < 448 && v[2] <= 1280 && v[3] <= 896) {
            s.logo = {v[0], v[1], v[2], v[3]};
        } else if (_stricmp(key, "background") == 0 && sscanf(part.c_str(), " %*s %31s", a) == 1) {
            if (_stricmp(a, "rule") == 0) {
                s.byRule = true;
            } else if (strlen(a) == 6 && strspn(a, "0123456789abcdefABCDEF") == 6) {
                const unsigned long rgb = strtoul(a, nullptr, 16);
                s.byRule = false;
                s.background = RGB((rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF);
            }
        } else if (_stricmp(key, "views") == 0) {
            /* PC (2026-12-09, ROADMAP 146): the picture style window's figures (none that can be read: the style's own) */
            const size_t from = part.find_first_not_of(" \t");
            parse_views(part.substr(from + 5), &s.views);
        }
    }
    if (!style)
        return false;
    *out = s;
    return true;
}

} // namespace

COLORREF background_of(COLORREF swatch)
{
    return RGB((GetRValue(swatch) + 1) / 2, (GetGValue(swatch) + 1) / 2, (GetBValue(swatch) + 1) / 2);
}

bool known(const std::string &model, const std::string &label, Settings *out)
{
    const Preset *found = nullptr;
    for (const Preset &p : kPresets)
        if (_stricmp(p.model, model.c_str()) == 0 &&
            (found == nullptr || (!label.empty() && _stricmp(p.label, label.c_str()) == 0)))
            found = &p;                     /* (the first; the label's own when there is one) */
    if (found == nullptr)
        return false;
    const Preset &p = *found;
    Settings s;
    s.style = p.style;
    s.color1 = p.color1;
    s.color2 = p.color2;
    s.logo = {p.x, p.y, p.w, p.h};
    s.byRule = p.background < 0;
    if (!s.byRule)
        s.background = RGB((p.background >> 16) & 0xFF, (p.background >> 8) & 0xFF, p.background & 0xFF);
    *out = s;
    return true;
}

Settings automatic(const std::string &model, const std::string &label, int colors)
{
    Settings s;
    if (known(model, label, &s)) {
        if (colors > 0 && s.color1 >= colors)
            s.color1 = 0;
        if (colors > 0 && s.color2 >= colors)
            s.color2 = 0;
        if (s.style >= 0 && s.style < picture_maker::kDealerStyles && kStyles[s.style].sameColor)
            s.color2 = s.color1;            /* PC (2026-12-08, ROADMAP 137): over the disc's own */
        return s;
    }
    const std::vector<Pair> &v = pairs();
    int total = 0;
    for (const Pair &p : v)
        total += p.count;
    int pick = total > 0 ? (int)(hash_of(model) % (uint32_t)total) : 0;
    for (const Pair &p : v) {
        if (pick < p.count) {
            s.style = p.style;
            s.logo = p.place;
            break;
        }
        pick -= p.count;
    }
    s.color1 = 0;
    s.color2 = colors > 1 ? 1 : 0;          /* (a style of one car does not use it) */
    if (s.style >= 0 && s.style < picture_maker::kDealerStyles && kStyles[s.style].sameColor)
        s.color2 = s.color1;                /* PC (2026-12-08, ROADMAP 137) */
    s.byRule = true;
    return s;
}

bool manual(const std::wstring &ini, const std::string &model, Settings *out)
{
    wchar_t t[2048] = L"";                  /* (PC 2026-12-09, ROADMAP 146: 512 before the views) */
    GetPrivateProfileStringW(kSection, util::widen(model).c_str(), L"", t, 2048, ini.c_str());
    return t[0] != 0 && parse_settings(util::narrow(t), out);
}

bool write_manual(const std::wstring &ini, const std::string &model, const Settings *s)
{
    const std::wstring key = util::widen(model);
    if (s == nullptr)
        return WritePrivateProfileStringW(kSection, key.c_str(), nullptr, ini.c_str()) != FALSE;
    return WritePrivateProfileStringW(kSection, key.c_str(), util::widen(settings_text(*s)).c_str(), ini.c_str()) != FALSE;
}

std::string txt_of(const std::string &model, const Settings &s, bool manual, int width, int height)
{
    /* (PC 2026-12-09, ROADMAP 146: its parts apart - the settings may be long, their views) */
    char t[400];
    snprintf(t, sizeof(t),
             "# car_dealerbg\\%s.png - the dealer picture of the model %s, drawn by the launcher (Tools, Picture packs)\r\n"
             "LogoPlace: %d %d %d %d\r\n",
             model.c_str(), model.c_str(), s.logo.x, s.logo.y, s.logo.w, s.logo.h);
    std::string out = t;
    snprintf(t, sizeof(t), ", size %d x %d, %s\r\n", width, height, manual ? "set by hand" : "automatic");
    return out + "Picture: " + settings_text(s) + t;
}

namespace {

/* PC (2026-12-06): a source's texels under the pixels [first, last) of one
 * axis, when its `len' texels are drawn over [d0, d0 + dlen) of the pixels:
 * each pixel's texels and their weights - its footprint's share of each
 * (an area mean) when a texel is smaller than a pixel, else the two
 * nearest (bilinear); weights summing to the pixel's part over the source
 * (an edge pixel's less than 1).  (addon_cars.cpp's until PC 2026-12-08.) */
struct Tap {
    int i;
    float w;
};
std::vector<std::vector<Tap>> taps_of(int first, int last, double d0, double dlen, int len)
{
    std::vector<std::vector<Tap>> out((size_t)std::max(0, last - first));
    for (int p = first; p < last; p++) {
        std::vector<Tap> &t = out[(size_t)(p - first)];
        const double s0 = (p - d0) / dlen * len, s1 = (p + 1 - d0) / dlen * len;
        const double cover = std::max(0.0, std::min(s1, (double)len) - std::max(s0, 0.0)) / (s1 - s0);
        if (cover <= 0)
            continue;
        if (s1 - s0 >= 1.0) {
            for (int i = (int)std::floor(std::max(s0, 0.0)); i < len && i < s1; i++) {
                const double o = std::min(s1, i + 1.0) - std::max(s0, (double)i);
                if (o > 0)
                    t.push_back({i, (float)(o / (s1 - s0))});
            }
        } else {
            const double c = (s0 + s1) / 2 - 0.5;
            const int i0 = (int)std::floor(c);
            const double f = c - i0;
            t.push_back({std::min(std::max(i0, 0), len - 1), (float)((1 - f) * cover)});
            t.push_back({std::min(std::max(i0 + 1, 0), len - 1), (float)(f * cover)});
        }
    }
    return out;
}

} // namespace

void blend_logo(std::vector<uint8_t> *bgra, int w, int h, const std::vector<uint8_t> &rgba, int lw, int lh,
                const Place &at)
{
    constexpr int kScreenW = 640, kScreenH = 448;
    if (rgba.empty() || lw <= 0 || lh <= 0 || (size_t)lw * lh * 4 > rgba.size() || w <= 0 || h <= 0 ||
        bgra->size() < (size_t)w * h * 4)
        return;
    const double x0 = (double)at.x * w / kScreenW, y0 = (double)at.y * h / kScreenH;
    const double dw = (double)at.w * w / kScreenW, dh = (double)at.h * h / kScreenH;
    const int px0 = std::max(0, (int)std::floor(x0)), px1 = std::min(w, (int)std::ceil(x0 + dw));
    const int py0 = std::max(0, (int)std::floor(y0)), py1 = std::min(h, (int)std::ceil(y0 + dh));
    if (px1 <= px0 || py1 <= py0 || dw <= 0 || dh <= 0)
        return;
    const std::vector<std::vector<Tap>> tx = taps_of(px0, px1, x0, dw, lw), ty = taps_of(py0, py1, y0, dh, lh);
    for (int y = py0; y < py1; y++)
        for (int x = px0; x < px1; x++) {
            float a = 0, c[3] = {0, 0, 0};          /* (the logo's colour premultiplied) */
            for (const Tap &v : ty[(size_t)(y - py0)])
                for (const Tap &u : tx[(size_t)(x - px0)]) {
                    const uint8_t *s = &rgba[((size_t)v.i * lw + u.i) * 4];
                    const float k = u.w * v.w * s[3] / 255.0f;
                    a += k;
                    c[0] += k * s[0];
                    c[1] += k * s[1];
                    c[2] += k * s[2];
                }
            if (a <= 0)
                continue;
            uint8_t *d = &(*bgra)[((size_t)y * w + x) * 4];
            a = std::min(a, 1.0f);
            d[0] = (uint8_t)std::min(255.0f, d[0] * (1 - a) + c[2] + 0.5f);
            d[1] = (uint8_t)std::min(255.0f, d[1] * (1 - a) + c[1] + 0.5f);
            d[2] = (uint8_t)std::min(255.0f, d[2] * (1 - a) + c[0] + 0.5f);
        }
}

std::vector<Place> places()
{
    std::vector<std::pair<Place, int>> v;
    for (const Preset &p : kPresets) {
        if (!first_of_label(p))
            continue;
        const Place at = {p.x, p.y, p.w, p.h};
        auto it = std::find_if(v.begin(), v.end(), [&](const std::pair<Place, int> &q) { return same_place(q.first, at); });
        if (it != v.end())
            it->second++;
        else
            v.push_back({at, 1});
    }
    std::stable_sort(v.begin(), v.end(),
                     [](const std::pair<Place, int> &a, const std::pair<Place, int> &b) { return a.second > b.second; });
    std::vector<Place> out;
    for (const auto &p : v)
        out.push_back(p.first);
    return out;
}

} // namespace dealer_presets
